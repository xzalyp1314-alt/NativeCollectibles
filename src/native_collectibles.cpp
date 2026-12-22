// NativeCollectibles.asi v1.7.7
// Native world-map blips for selected GTA VI collectibles, loaded as a Kerosene/VISE addon.
// Rendering/API approach based on HiddenMapBlips (MIT, (c) 2026 wuruoye).
// Data: Open GTA 6 Map (CC BY 4.0) via GTAVIMap native cache, converted to game world coords.
// v1.7.0: 实时读取游戏 CCollectableManager 内存哈希(与 GTAVIMap live.rs 同源), 已收集的点立即隐藏;
//         每行可挂 0..N 个收藏哈希(锁箱绑定对应卡/系列, 全收集后隐藏), 不再依赖 progress.json/F3。
// v1.7.1: 隐藏时用 SET_BLIP_SCALE(0)+REMOVE_BLIP 并在未消失时由线程逐帧补删(修刚捡起时标点仍显示);
//         日志新增 live 新增哈希 new=[...]。
// v1.7.2: cat11 稀有载具改用原作者 HiddenMapBlips 原生核验目录 native_guides.inc 的 214 条 Slot
//         (207 个预设, 中文名, 原生真值 XYZ), 去掉 open_gta6 的 319 个红色 standout-vehicle 点。
// v1.7.3: 214 条稀有载具绑定原作者预设哈希, live 轮询 CDiscoverableManager::IsDiscovered(0,3,key),
//         图鉴已发现即并入 g_liveFound 自动隐藏(与原作者 HiddenMapBlips 同源)。
//         无原生 z 的点改用近似地形高度(不再从 1000m 向下探测命中屋顶导致 3D 地图/小地图飘点)。
// v1.7.4: 修复所有原生(REMOVE_BLIP/SET_BLIP_SCALE/DOES_BLIP_EXIST/IsDiscovered/建标点)只在游戏脚本纤程内调用:
//         后台线程只做内存/文件读取与按键标记, 原生操作改由 ViceHook 脚本纤程(每帧)执行,
//         之前从自建线程调用原生无效 -> F3/已收集标点实际没删掉。日志加时间戳。
// v1.7.5: F3 暂停地图即时隐藏初版(改 CBlip 池 +0xd0)。实测池条目的坐标每帧被游戏从堆里的权威记录回写,
//         改池条目 <80ms 就被还原, 地图图标不会消失。
// v1.7.6: F3 暂停地图即时隐藏改为定位并改写权威记录(堆区 0x20B: +0 [base+0x66E0090], +8 u16 0x0168,
//         +0x10 xyz; 按池条目当前 xyz 在私有可写堆区扫描匹配, 写后 50ms 回读池条目验证),
//         标点立刻从地图/悬停卡片消失; 关图后脚本纤程恢复再用原生 REMOVE_BLIP 正式删除。
// v1.7.7: 独特武器按存档/背包归属隐藏(cat8 绑定武器套件 kitHash): 脚本纤程每 2s 轮询
//         CDiscoverableManager::IsDiscovered(0,5,key)(PROG_WEAPONS_UNIQUE) + 背包物品计数
//         (_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID, 含 Jason/Lucia 背包), 与原作者
//         HiddenMapBlips 的 syncDiscoveryAndBag 同源; 拥有/永久解锁后其所有点位自动隐藏,
//         重登不再出现。
#define NOMINMAX
#include <windows.h>
#include "kerosene_addon.h"
#include "natives.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace {

using MarkerClock = std::chrono::steady_clock;
constexpr int kCatCount = 12;
constexpr int kCreatePerTick = 24;
constexpr double kProgressEverySec = 1.5;
constexpr uint32_t kGameVer1021 = 1794606036u;

// Verified GTA VI 1.0.2.1 blip/memory constants (from HiddenMapBlips, MIT)
constexpr uintptr_t kRvaBlipMgrPtr = 0x0999ABD0ull;
constexpr uintptr_t kOffBlipMgrHovered = 0x650ull;
constexpr uintptr_t kRvaGetBlipByHandle = 0x015446D0ull;
constexpr uintptr_t kRvaBuildBlipTextStr = 0x0375E010ull;
constexpr uintptr_t kRvaBlipSetText = 0x00C1B770ull;
constexpr uintptr_t kRvaBlipDestroyText = 0x00C1B950ull;
// CBlip 对象池: 全局 [game_base+0x07BC6828] -> 描述符 { +0 u64 数组, +8 u32 步长(0x150), +0xc u32 容量 };
// 条目 = 数组 + (handle>>8)*步长; 条目内 +0x88 样式哈希, +0xd0 世界坐标(float x,y,z), +0x140 句柄。
// 取自游戏 GetBlipByHandle(0x140c1a850 → 0x140c1a900) 反汇编, 1.0.2.1 实测可用(见 v1.7.5 注释)。
constexpr uintptr_t kRvaBlipPoolDesc = 0x07BC6828ull;
constexpr uint32_t kBlipEntryStride = 0x150u;
constexpr uintptr_t kOffBlipStyle = 0x88ull;
constexpr uintptr_t kOffBlipPos = 0xd0ull;
constexpr uintptr_t kOffBlipHandle = 0x140ull;
// 暂停地图标点显示用的权威记录(堆区, 8字节对齐, 0x20 字节一条): +0x00 = gameBase+0x66E0090, +0x08 u16=0x0168,
// +0x10 float x,y,z,+0x1c w。CBlip 池条目 +0xd0 每帧由它回写, 改池条目无效, 必须改记录本身(v1.7.6 实测)。
constexpr uintptr_t kRvaBlipRecTagPtr = 0x066E0090ull;
constexpr uintptr_t kOffBlipRecPos = 0x10ull;

constexpr uint64_t kAddForCoords = 0x09692FFDAAB262ACull;
constexpr uint64_t kSetSprite = 0xF812ADA38B08B2CDull;
constexpr uint64_t kRemoveBlip = 0xB8555AB50D3C3625ull;
constexpr uint64_t kBlipExists = 0xBF7F4C4E327D05E8ull;
constexpr uint64_t kBlipSetTextByHash = 0xDDBB343E2839E45Eull;
constexpr uint64_t kIsDiscovered = 0x84F88E65F88D0782ull;  // CDiscoverableManager::IsDiscovered(playerIdx, discType, hash)
constexpr int kDiscTypeUniqueVehicle = 3;                 // PROG_VEHICLES_UNIQUE_* (vehiclepreset_*)
constexpr int kDiscTypeUniqueWeapon = 5;                  // PROG_WEAPONS_UNIQUE (武器套件 kitHash)
constexpr uint64_t kNativePedInventory = 0x5C09919CEC2DCB5Dull;      // INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED
constexpr uint64_t kNativeInvItemCount = 0x0368842118780FA2ull;      // INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID
constexpr int kJasonInvId = static_cast<int>(0xC0000003u);
constexpr int kLuciaInvId = static_cast<int>(0xC0000002u);
constexpr uint64_t kSavegameLoadPending = 0x91C7DC428878E14Full;
constexpr uint64_t kLoadingScreen = 0x6F9A64F38E2B40A7ull;

constexpr uint32_t kCleanBaseStyleHash = 0xFF09764Cu;  // blip_style_store
constexpr uint32_t kModNoMinimapEdgeHash = 0xD93C4636u;
constexpr uint32_t kModWideZoomHash = 0x7B0A0257u;

// Verified palette modifier hashes from HiddenMapBlips.
constexpr uint32_t kColorA = 0x291894ADu;
constexpr uint32_t kColorB = 0x7570A9FBu;
constexpr uint32_t kColorC = 0xCE87D36Du;
constexpr uint32_t kColorD = 0x2262B668u;
constexpr uint32_t kColorE = 0x8C5DDDC9u;

struct CatMeta {
    const char* shortZh;
    const char* blipIcon;
    uint32_t colorModHash;
};

constexpr CatMeta kCats[kCatCount] = {
    {"收藏卡", "blip_ambient_treasure_chest", kColorE},
    {"隐藏包裹", "blip_ambient_treasure_chest", kColorB},
    {"奢华手表", "blip_secret", kColorC},
    {"杂志书漫", "blip_secret", kColorD},
    {"瓶中信", "blip_ambient_treasure_chest", kColorA},
    {"SCOOP集装箱", "blip_ambient_car_sports", kColorB},
    {"水下发现", "blip_ambient_treasure_chest", kColorE},
    {"独特歌单", "blip_secret", kColorC},
    {"独特武器", "blip_weapon_pistol", kColorA},
    {"WAiNK扫描", "blip_secret", kColorD},
    {"锁箱", "blip_ambient_treasure_chest", kColorB},
    {"稀有载具", "blip_ambient_car_sports", kColorB},
};

struct CatDataRow {
    uint8_t cat;
    float x, y, z;
    const char* id;
    const char* name;
    const char* group;  // cat3 同一本书的多个副本共享; 空=不分组
    uint8_t trustZ;     // 1=z 为游戏原生真值(室内/楼层准确), 直接用; 0=数据无 z, 运行时查地面
    uint16_t hashOff;   // kHashPool 偏移
    uint8_t hashCnt;    // 0=无哈希(仅 progress/手动可隐藏); >0=这些收藏哈希全部命中时隐藏
};

#include "collectibles_data.inc"

struct Poi {
    int id = 0;
    int cat = 0;
    float x = 0.f, y = 0.f, z = 20.f;
    std::string extId;
    std::string name;
    std::string group;
    bool trustZ = false;
    uint16_t hashOff = 0;
    uint8_t hashCnt = 0;
};

struct ActiveBlip {
    int poi = -1;
    int handle = 0;
};

const KeroseneApiV1* g_api = nullptr;
bool g_enabled = true;
bool g_loading = false;
bool g_mem1021Ok = false;
bool g_blipsOk = false;
bool g_saveLoadOk = false;
bool g_loadingScreenOk = false;
bool g_blipTextOk = false;
bool g_discoverOk = false;
uintptr_t g_gameBase = 0;

std::vector<Poi> g_pois;
std::vector<ActiveBlip> g_active;
std::vector<uint8_t> g_hasBlip;
std::unordered_set<std::string> g_collected;
std::unordered_set<std::string> g_manualHidden;
std::unordered_set<std::string> g_hidden;
std::unordered_set<std::string> g_hiddenGroups;  // 已隐藏条目所属的组(同书多副本一并隐藏)
std::vector<uint8_t> g_hashHidden;               // 按实时内存哈希判定的隐藏标志(与 g_pois 等长)
// 实时收藏状态: CCollectableManager::atMap (GTA VI 1.0.2.1, 与 GTAVIMap live.rs 同源)
constexpr uintptr_t kRvaCollectableMgr = 0x09DC62B8ull;
std::unordered_set<uint32_t> g_liveFound;        // 当前已收集(find count>0)的收藏哈希
std::unordered_map<uint64_t, uint8_t> g_vtKind;  // vtable -> 1=一次性(bool) 2=计数型
unsigned g_liveNodes = 0;
bool g_liveLogged = false;
std::atomic<bool> g_hiddenDirty{true};
std::recursive_mutex g_blipsMutex; // 保护 g_active/g_hasBlip/g_hidden/g_collected (onTick 与独立线程共享)
double g_nextProgress = 0.0;
int g_preset = 0;
uint32_t g_mask = (1u << kCatCount) - 1u;
std::atomic<bool> g_f2Requested{false};
std::atomic<bool> g_f3Requested{false};
std::mutex g_pumpMutex;
std::unordered_set<uint32_t> g_vehFound;
std::unordered_set<uint32_t> g_wepFound;   // 已拥有的独特武器 kitHash(图鉴发现或背包持有)
bool g_invOk = false;
bool g_scriptRegistered = false;
HMODULE g_selfModule = nullptr;
std::atomic<bool> g_scriptStop{false};
std::chrono::steady_clock::time_point g_pumpLast{};
std::atomic<ULONGLONG> g_lastPumpMs{0};  // 最近一次 pumpBlips 执行时刻(线程判断脚本纤程是否被暂停冻结)
double g_vehPollNext = 0.0;
double g_wepPollNext = 0.0;
double g_now = 0.0;
double g_nextLog = 0.0;
unsigned g_rejected = 0;
double g_nextRejectLog = 0.0;
bool g_activeDirty = false;
double g_writeAfter = 0.0;
// 悬停消除走独立线程(暂停地图时 onTick 停摆, 必须线程化处理)。
std::atomic<int32_t> g_cachedHover{0};   // 线程持续轮询写入, 消除时读取
std::atomic<ULONGLONG> g_cachedHoverTick{0}; // 上次读到非零悬停的 GetTickCount64 (400ms 内才有效)
std::atomic<int32_t> g_f3Target{0};      // 线程按下 F3 时锁定的目标句柄, 交给脚本纤程正式删除
int32_t g_lastLoggedHover = -1;
std::vector<int32_t> g_pendingKill;          // F3 时删不掉的悬停 blip 句柄(线程持续补删)
std::unordered_set<int32_t> g_hiddenHandles; // 已按 F3 消除的句柄(悬停字段残留时静默忽略)
std::atomic<bool> g_hideThreadStop{false};
HANDLE g_hideThread = nullptr;
std::wstring g_dataDir;
FILE* g_logFile = nullptr;

const char* kPresetNames[5] = {
    "全部 12 类", "仅收藏卡", "小收藏（卡/表/杂志/瓶/歌单）", "容器与载具（包裹/SCOOP/水下/武器/WAiNK/锁箱/载具）", "全部隐藏"
};

uint32_t presetMask(int p) {
    switch (p) {
    case 1: return 1u << 0;
    case 2: return (1u << 0) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 7);
    case 3: return (1u << 1) | (1u << 5) | (1u << 6) | (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11);
    case 4: return 0u;
    default: return (1u << kCatCount) - 1u;
    }
}

void logMsg(int level, const char* fmt, ...) {
    char buf[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char ts[24];
    std::snprintf(ts, sizeof(ts), "%02d:%02d:%02d.%03d ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    std::string line = std::string("[NativeCollect] ") + ts + buf;
    if (g_api && g_api->log) g_api->log(g_api->context, level, line.c_str());
    if (g_logFile) {
        std::fprintf(g_logFile, "%s\n", line.c_str());
        std::fflush(g_logFile);
    }
}

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; s && *s; ++s) {
        uint8_t c = static_cast<uint8_t>(*s);
        if (c >= 'A' && c <= 'Z') c += 32;
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

Vector3 mkVec(float x, float y, float z) { return Vector3{x, y, z, 0.f}; }

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
    return w;
}

bool isCanonicalPtr(uintptr_t p) { return p >= 0x10000ull && p < 0x00007FFFFFFFFFFFull; }

static __declspec(noinline) bool safeReadPtr(uintptr_t addr, uintptr_t* out) {
    if (addr < 0x10000ull || addr > 0x00007FFFFFFFFFFFull) return false;
    __try {
        *out = *reinterpret_cast<const volatile uintptr_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static __declspec(noinline) bool safeReadI32(uintptr_t addr, int32_t* out) {
    if (addr < 0x10000ull || addr > 0x00007FFFFFFFFFFFull) return false;
    __try {
        *out = *reinterpret_cast<const volatile int32_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int32_t readHoveredBlipHandle() {
    if (!g_mem1021Ok) return 0;
    uintptr_t mgr = 0;
    if (!safeReadPtr(g_gameBase + kRvaBlipMgrPtr, &mgr) || !isCanonicalPtr(mgr)) return 0;
    int32_t h = 0;
    return safeReadI32(mgr + kOffBlipMgrHovered, &h) ? h : 0;
}

static __declspec(noinline) bool safeReadU32(uintptr_t addr, uint32_t* out) {
    if (addr < 0x10000ull || addr > 0x00007FFFFFFFFFFFull) return false;
    __try {
        *out = *reinterpret_cast<const volatile uint32_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 线程安全: 按句柄找到本模组标点的 CBlip 池条目(只校验读取, 不调用任何游戏原生)。
static bool ourBlipEntryForHandle(int32_t handle, uintptr_t* outEntry) {
    if (!g_mem1021Ok || handle <= 0 || !isCanonicalPtr(g_gameBase)) return false;
    uintptr_t desc = 0, arr = 0;
    uint32_t stride = 0, h32 = 0, style = 0;
    if (!safeReadPtr(g_gameBase + kRvaBlipPoolDesc, &desc) || !isCanonicalPtr(desc)) return false;
    if (!safeReadPtr(desc, &arr) || !isCanonicalPtr(arr)) return false;
    if (!safeReadU32(desc + 8, &stride) || stride < kBlipEntryStride) return false;
    const uintptr_t ent = arr + static_cast<uintptr_t>(static_cast<uint32_t>(handle) >> 8) * stride;
    if (!safeReadU32(ent + kOffBlipHandle, &h32) || h32 != static_cast<uint32_t>(handle)) return false;
    if (!safeReadU32(ent + kOffBlipStyle, &style) || style != kCleanBaseStyleHash) return false;
    *outEntry = ent;
    return true;
}

// 暂停地图期间脚本纤程冻结, 原生 REMOVE_BLIP 要等关图才执行。地图/小地图上标点的坐标来自堆里的权威记录
// (8 字节对齐, 0x20 字节: +0x00 = gameBase+0x66E0090 指针, +0x08 u16=0x0168, +0x10 float x,y,z),
// CBlip 池条目 +0xd0 每帧被它回写(v1.7.6 实测: 只改池条目 80ms 内即被还原)。因此按池条目当前 xyz 在
// 私有可写堆区扫描找出该记录并改其坐标, 标点下一帧就从地图与悬停卡片消失。关图后仍由原生正式删除。
// 返回改写的记录地址(0=失败); cands=坐标相同的候选记录数; scanMs=扫描耗时。
static uintptr_t teleportAuthoritativeRecordFar(int32_t handle, int* outCands, ULONGLONG* outScanMs) {
    if (outCands) *outCands = 0;
    if (outScanMs) *outScanMs = 0;
    uintptr_t ent = 0;
    if (!ourBlipEntryForHandle(handle, &ent)) return 0;
    uint32_t bits[3] = {};
    __try {
        std::memcpy(bits, reinterpret_cast<const void*>(ent + kOffBlipPos), sizeof(bits));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    const uintptr_t tagPtr = g_gameBase + kRvaBlipRecTagPtr;
    const float farPos[3] = {30000.f, 30000.f, 100.f};
    uint32_t farBits[3] = {};
    std::memcpy(farBits, farPos, sizeof(farBits));
    constexpr int kMaxCand = 8;
    uintptr_t cands[kMaxCand] = {};
    int nCand = 0;
    const ULONGLONG t0 = GetTickCount64();
    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    uintptr_t addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    ULONGLONG scanned = 0;
    const ULONGLONG kScanCap = 6ull << 30;
    while (addr < maxAddr && nCand < kMaxCand && scanned < kScanCap) {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) break;
        const uintptr_t a = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t sz = mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && (mbi.Protect & 0xFF) == PAGE_READWRITE &&
            sz >= (8ull << 20)) {
            __try {
                const uint8_t* p = reinterpret_cast<const uint8_t*>(a);
                const uint8_t* end = p + sz;
                for (; p + 0x20 <= end; p += 8) {
                    uint32_t fx = 0;
                    std::memcpy(&fx, p + kOffBlipRecPos, 4);
                    if (fx != bits[0]) continue;
                    uint32_t fy = 0, fz = 0;
                    std::memcpy(&fy, p + kOffBlipRecPos + 4, 4);
                    if (fy != bits[1]) continue;
                    std::memcpy(&fz, p + kOffBlipRecPos + 8, 4);
                    if (fz != bits[2]) continue;
                    uint64_t tp = 0;
                    std::memcpy(&tp, p, 8);
                    if (tp != tagPtr) continue;
                    uint16_t tag = 0;
                    std::memcpy(&tag, p + 8, 2);
                    if (tag != 0x0168) continue;
                    cands[nCand++] = reinterpret_cast<uintptr_t>(p);
                    if (nCand >= kMaxCand) break;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
            scanned += sz;
            if (nCand > 0) break;  // 命中即停: 同一标点的候选记录都在同一堆区
        }
        addr = a + sz;
    }
    if (outScanMs) *outScanMs = GetTickCount64() - t0;
    if (outCands) *outCands = nCand;
    if (nCand == 0) {
        // 找不到权威记录时退回旧办法(改池条目, 至少瞬间闪没一个刷新周期)
        __try {
            std::memcpy(reinterpret_cast<void*>(ent + kOffBlipPos), farPos, sizeof(farPos));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        return 0;
    }
    // 逐个候选写远坐标, 回读池条目 +0xd0 确认哪条才是本句柄的权威记录; 不是的立刻还原。
    for (int i = 0; i < nCand; ++i) {
        uint32_t saved[3] = {};
        __try {
            std::memcpy(saved, reinterpret_cast<const void*>(cands[i] + kOffBlipRecPos), sizeof(saved));
            std::memcpy(reinterpret_cast<void*>(cands[i] + kOffBlipRecPos), farPos, sizeof(farPos));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            continue;
        }
        Sleep(55);
        uint32_t now[3] = {};
        bool ok = false;
        __try {
            std::memcpy(now, reinterpret_cast<const void*>(ent + kOffBlipPos), sizeof(now));
            ok = (now[0] == farBits[0] && now[1] == farBits[1] && now[2] == farBits[2]);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        if (ok) return cands[i];
        __try {
            std::memcpy(reinterpret_cast<void*>(cands[i] + kOffBlipRecPos), saved, sizeof(saved));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return 0;
}

static __declspec(noinline) bool setBlipLiteralName1021(uintptr_t gameBase, int32_t blipHandle, const char* utf8Text) {
    if (!blipHandle || !utf8Text || !*utf8Text) return false;
    using GetBlipFn = void*(__fastcall*)(int32_t);
    using BuildTextFn = void*(__fastcall*)(void*, const char*, uint8_t);
    using SetTextFn = void(__fastcall*)(void*, const void*);
    using DestroyTextFn = void(__fastcall*)(void*);
    auto getBlip = reinterpret_cast<GetBlipFn>(gameBase + kRvaGetBlipByHandle);
    auto buildText = reinterpret_cast<BuildTextFn>(gameBase + kRvaBuildBlipTextStr);
    auto setText = reinterpret_cast<SetTextFn>(gameBase + kRvaBlipSetText);
    auto destroyText = reinterpret_cast<DestroyTextFn>(gameBase + kRvaBlipDestroyText);
    __try {
        void* cblip = getBlip(blipHandle);
        if (!cblip) return false;
        alignas(16) uint8_t tmp[32] = {};
        buildText(tmp, utf8Text, 1);
        setText(cblip, tmp);
        destroyText(tmp);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void removeBlipHandle(int& h) {
    if (!h) return;
    alignas(16) uint64_t cell[2] = {uint64_t(uint32_t(h)), 0};
    HUD::REMOVE_BLIP(Any(reinterpret_cast<uintptr_t>(cell)));
    h = 0;
}

bool visiblePoi(const Poi& p) {
    if (!(g_mask & (1u << p.cat))) return false;
    if (p.id >= 0 && p.id < int(g_hashHidden.size()) && g_hashHidden[p.id]) return false;
    if (g_hidden.find(p.extId) != g_hidden.end()) return false;
    if (!p.group.empty() && g_hiddenGroups.find(p.group) != g_hiddenGroups.end()) return false;
    return true;
}

void clearAllBlips() {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    for (auto& b : g_active) {
        if (b.handle) removeBlipHandle(b.handle);
    }
    g_active.clear();
    std::fill(g_hasBlip.begin(), g_hasBlip.end(), uint8_t(0));
    g_activeDirty = true;
}

void saveActiveFile() {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    if (g_dataDir.empty()) return;
    std::ofstream out(fs::path(g_dataDir) / L"active_blips.txt", std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << static_cast<unsigned long>(GetCurrentProcessId()) << "\n";
    for (const auto& b : g_active) {
        if (b.handle) out << b.handle << "\n";
    }
    g_activeDirty = false;
    g_writeAfter = g_now + 2.0;
}

void cleanupLeftoverBlips() {
    if (g_dataDir.empty()) return;
    fs::path p = fs::path(g_dataDir) / L"active_blips.txt";
    std::ifstream in(p, std::ios::binary);
    if (!in) return;
    std::string line;
    if (!std::getline(in, line)) return;
    unsigned long savedPid = std::strtoul(line.c_str(), nullptr, 10);
    if (savedPid != static_cast<unsigned long>(GetCurrentProcessId())) return;
    int removed = 0;
    while (std::getline(in, line)) {
        int h = std::atoi(line.c_str());
        if (h && HUD::DOES_BLIP_EXIST(h) != FALSE) {
            removeBlipHandle(h);
            ++removed;
        }
    }
    if (removed > 0) logMsg(KEROSENE_LOG_INFO, "cleaned up %d leftover blips", removed);
}

void loadManualHidden() {
    g_manualHidden.clear();
    if (g_dataDir.empty()) return;
    std::ifstream in(fs::path(g_dataDir) / L"manual_hidden.txt");
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) g_manualHidden.insert(line);
    }
}

void saveManualHidden() {
    if (g_dataDir.empty()) return;
    std::ofstream out(fs::path(g_dataDir) / L"manual_hidden.txt", std::ios::binary | std::ios::trunc);
    if (!out) return;
    for (const auto& s : g_manualHidden) out << s << "\n";
}

// Parse the "collected" string array from GTAVIMap progress.json with a small tolerant scanner.
bool loadGtaVimapProgress() {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    static const wchar_t* kPaths[] = {
        L"F:\\_gta6build\\GTAVIMap\\progress.json",
    };
    std::string text;
    for (auto* p : kPaths) {
        std::ifstream in(p, std::ios::binary);
        if (!in) continue;
        in.seekg(0, std::ios::end);
        auto sz = in.tellg();
        if (sz <= 0 || sz > 8 * 1024 * 1024) continue;
        in.seekg(0, std::ios::beg);
        text.resize(static_cast<size_t>(sz));
        in.read(text.data(), sz);
        break;
    }
    if (text.empty()) return false;
    size_t pos = text.find("\"collected\"");
    if (pos == std::string::npos) return false;
    pos = text.find('[', pos);
    if (pos == std::string::npos) return false;
    ++pos;
    std::unordered_set<std::string> next;
    while (pos < text.size()) {
        while (pos < text.size() && text[pos] != '"' && text[pos] != ']') ++pos;
        if (pos >= text.size() || text[pos] == ']') break;
        ++pos;
        std::string val;
        while (pos < text.size() && text[pos] != '"') {
            char c = text[pos++];
            if (c == '\\' && pos < text.size()) c = text[pos++];
            val.push_back(c);
        }
        if (pos < text.size()) ++pos;
        if (!val.empty()) next.insert(val);
        while (pos < text.size() && text[pos] != ',' && text[pos] != ']') ++pos;
        if (pos < text.size() && text[pos] == ']') break;
    }
    if (next != g_collected) {
        logMsg(KEROSENE_LOG_INFO, "progress changed: %zu -> %zu", g_collected.size(), next.size());
        g_collected.swap(next);
        g_hiddenDirty = true;
    }
    return true;
}

// ---- 实时收藏状态读取: CCollectableManager::atMap (只读, 偏移取自 GTAVIMap live.rs) ----
// 节点链表 24B: +0 key(u32), +8 对象指针, +16 next; 对象: +0 vtable, +0x20 bool, +0x28 count。
static __declspec(noinline) bool sReadMem(uintptr_t addr, void* dst, size_t n) {
    if (addr < 0x10000ull || addr > 0x00007FFFFFFFFFFFull) return false;
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(addr), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static int classifyVtableKind(uint64_t vt) {
    if (!isCanonicalPtr(vt)) return -1;
    auto it = g_vtKind.find(vt);
    if (it != g_vtKind.end()) return it->second;
    uint64_t fn = 0;
    if (!sReadMem(static_cast<uintptr_t>(vt) + 0x20, &fn, 8) || !isCanonicalPtr(fn)) return -1;
    uint8_t stub[4] = {};
    if (!sReadMem(static_cast<uintptr_t>(fn), stub, 4)) return -1;
    uint8_t kind = 0;
    if (stub[0] == 0x0F && stub[1] == 0xB6 && stub[2] == 0x41 && stub[3] == 0x20) kind = 1;
    else if (stub[0] == 0x8B && stub[1] == 0x41 && stub[2] == 0x28) kind = 2;
    if (g_vtKind.size() < 2048) g_vtKind.emplace(vt, kind);
    return kind;
}

static bool readLiveCollectibles(std::unordered_set<uint32_t>& out, unsigned* nodesOut) {
    out.clear();
    if (!g_mem1021Ok || !isCanonicalPtr(g_gameBase)) return false;
    uint64_t mgr = 0;
    if (!sReadMem(g_gameBase + kRvaCollectableMgr, &mgr, 8) || !isCanonicalPtr(mgr)) return false;
    uint8_t hdr[0x58] = {};
    if (!sReadMem(static_cast<uintptr_t>(mgr), hdr, sizeof(hdr))) return false;
    uint64_t buckets = 0;
    uint32_t bucketCount = 0;
    std::memcpy(&buckets, hdr + 0x48, 8);
    std::memcpy(&bucketCount, hdr + 0x50, 4);
    if (!isCanonicalPtr(buckets) || bucketCount == 0 || bucketCount > 65536) return false;
    std::vector<uint8_t> btab(static_cast<size_t>(bucketCount) * 8);
    if (!sReadMem(static_cast<uintptr_t>(buckets), btab.data(), btab.size())) return false;
    unsigned total = 0;
    for (uint32_t bi = 0; bi < bucketCount; ++bi) {
        uint64_t node = 0;
        std::memcpy(&node, btab.data() + static_cast<size_t>(bi) * 8, 8);
        int guard = 0;
        while (isCanonicalPtr(node) && guard < 64) {
            if (++total > 8192) return false;
            uint8_t nb[24] = {};
            if (!sReadMem(static_cast<uintptr_t>(node), nb, sizeof(nb))) return false;
            uint32_t key = 0;
            uint64_t val = 0, next = 0;
            std::memcpy(&key, nb, 4);
            std::memcpy(&val, nb + 8, 8);
            std::memcpy(&next, nb + 16, 8);
            if (isCanonicalPtr(val)) {
                uint8_t ob[0x30] = {};
                if (!sReadMem(static_cast<uintptr_t>(val), ob, sizeof(ob))) return false;
                uint64_t vt = 0;
                std::memcpy(&vt, ob, 8);
                int kind = classifyVtableKind(vt);
                if (kind < 0) return false;
                uint32_t cnt = 0;
                if (kind == 1) cnt = (ob[0x20] & 1) ? 1u : 0u;
                else if (kind == 2) std::memcpy(&cnt, ob + 0x28, 4);
                if (cnt > 0) out.insert(key);
            } else if (val != 0) {
                return false;
            }
            node = next;
            ++guard;
        }
        if (node != 0) return false;
    }
    if (nodesOut) *nodesOut = total;
    return true;
}

// 快照成功才替换 (失败保留上一份, 与 live.rs 的 partial snapshot 语义一致)。仅悬停线程调用。
static void refreshLiveCollectibles() {
    if (!g_mem1021Ok) return;
    std::unordered_set<uint32_t> next;
    unsigned nodes = 0;
    if (!readLiveCollectibles(next, &nodes)) return;
    bool changed = false;
    size_t nfound = 0;
    uint32_t added[12] = {};
    int nAdded = 0;
    {
        std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
        g_liveNodes = nodes;
        if (next != g_liveFound) {
            for (uint32_t h : next) {
                if (g_liveFound.find(h) == g_liveFound.end() && nAdded < 12) added[nAdded++] = h;
            }
            g_liveFound.swap(next);
            g_hiddenDirty = true;
            changed = true;
        }
        nfound = g_liveFound.size();
    }
    if (!g_liveLogged) {
        g_liveLogged = true;
        logMsg(KEROSENE_LOG_INFO, "live collectables: OK nodes=%u found=%zu", nodes, nfound);
    } else if (changed) {
        char buf[160] = {};
        size_t pos = 0;
        for (int i = 0; i < nAdded && pos + 12 < sizeof(buf); ++i)
            pos += std::snprintf(buf + pos, sizeof(buf) - pos, "%s%08x", i ? "," : "", added[i]);
        logMsg(KEROSENE_LOG_INFO, "live collectables changed: found=%zu nodes=%u new=[%s]", nfound, nodes, buf);
    }
}

void rebuildHidden() {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    g_hidden = g_collected;
    for (const auto& s : g_manualHidden) g_hidden.insert(s);
    g_hiddenGroups.clear();
    g_hashHidden.assign(g_pois.size(), 0);
    for (const auto& p : g_pois) {
        if (!p.group.empty() && g_hidden.find(p.extId) != g_hidden.end())
            g_hiddenGroups.insert(p.group);
        // 实时哈希: 该点绑定的哈希全部命中(锁箱为卡组全员)才隐藏
        if (p.hashCnt > 0 && p.id >= 0 && p.id < int(g_hashHidden.size())) {
            bool all = true;
            for (uint8_t i = 0; i < p.hashCnt; ++i) {
                uint32_t h = kHashPool[p.hashOff + i];
                if (g_liveFound.find(h) == g_liveFound.end() && g_vehFound.find(h) == g_vehFound.end() &&
                    g_wepFound.find(h) == g_wepFound.end()) { all = false; break; }
            }
            if (all) {
                g_hashHidden[p.id] = 1;
                g_hidden.insert(p.extId);
                if (!p.group.empty()) g_hiddenGroups.insert(p.group);
            }
        }
    }
    g_hiddenDirty = false;
}

// 稀有载具: 原作者 HiddenMapBlips 同款 CDiscoverableManager::IsDiscovered(0, 3, 预设哈希)。
// 仅可在脚本纤程(pumpBlips)调用。
void pollVehicleDiscovery() {
    if (!g_discoverOk) return;
    std::unordered_set<uint32_t> found;
    std::unordered_set<uint32_t> tried;
    for (const auto& p : g_pois) {
        if (p.cat != 11 || p.hashCnt == 0) continue;
        const uint32_t key = kHashPool[p.hashOff];
        if (!tried.insert(key).second) continue;
        if (vh::invoke<BOOL>(kIsDiscovered, 0, kDiscTypeUniqueVehicle, key) != FALSE)
            found.insert(key);
    }
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    if (found != g_vehFound) {
        logMsg(KEROSENE_LOG_INFO, "vehicle discovery changed: %zu -> %zu presets", g_vehFound.size(), found.size());
        g_vehFound.swap(found);
        g_hiddenDirty = true;
    }
}

// 独特武器归属: 与原作者 HiddenMapBlips syncDiscoveryAndBag 同源。
// 1) CDiscoverableManager::IsDiscovered(0, 5, kitHash): 永久已解锁(PROG_WEAPONS_UNIQUE);
// 2) 背包物品计数 > 0 (当前角色/Jason/Lucia 背包, includeDisabled=FALSE): 已捡起在手。
// 任一命中即视为已获得 -> 隐藏该 kitHash 对应的所有武器点位。仅可在脚本纤程(pumpBlips)调用。
void pollWeaponOwnership() {
    if (!g_discoverOk) return;
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return;
    int invIds[3] = {};
    int invCount = 0;
    auto pushInv = [&](int id) {
        if (id == 0 || id == -1) return;
        for (int i = 0; i < invCount; ++i) if (invIds[i] == id) return;
        if (invCount < 3) invIds[invCount++] = id;
    };
    if (g_invOk) {
        pushInv(INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me));
        pushInv(kJasonInvId);
        pushInv(kLuciaInvId);
    }
    std::unordered_set<uint32_t> found;
    std::unordered_set<uint32_t> tried;
    for (const auto& p : g_pois) {
        if (p.cat != 8 || p.hashCnt == 0) continue;
        const uint32_t key = kHashPool[p.hashOff];
        if (!tried.insert(key).second) continue;
        bool owned = vh::invoke<BOOL>(kIsDiscovered, 0, kDiscTypeUniqueWeapon, key) != FALSE;
        if (!owned) {
            for (int i = 0; i < invCount; ++i) {
                if (vh::invoke<int>(kNativeInvItemCount, invIds[i], static_cast<Hash>(key), FALSE) > 0) {
                    owned = true;
                    break;
                }
            }
        }
        if (owned) found.insert(key);
    }
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    if (found != g_wepFound) {
        logMsg(KEROSENE_LOG_INFO, "weapon ownership changed: %zu -> %zu kits (inv=%d)",
               g_wepFound.size(), found.size(), invCount);
        g_wepFound.swap(found);
        g_hiddenDirty = true;
    }
}

int createBlipForPoi(const Poi& p) {
    const CatMeta& cm = kCats[p.cat];
    // 原生真值点(trustZ=1): 数据表 z 就是游戏里 marker 的真实高度(楼层/室内准确), 直接使用。
    // 早期版本无条件用 GET_GROUND_Z 覆盖, 导致室内多层建筑的收藏卡被投到屋顶/地面高度("飘在房顶")。
    // 只有无真值 z 的点(软件/游民坐标、锁箱、出众载具)才按 XY 查地面高度。
    float z = p.z;
    if (!p.trustZ) {
        // 无原生 z 的点(锁箱/武器/瓶中信/歌单/水下等): 先用近似地形高度(高度图, 不含楼房顶),
        // 避免从 z=1000 向下探测时命中屋顶 -> 标点在 3D 地图/小地图里悬在房顶/空中(2D 视图只按 XY 投所以正常)。
        // 近似高度不可用时才退回 1000m 地面探测。
        float approx = vh::invoke<float>(0x12754704D63DB404ull, p.x, p.y);
        if (std::isfinite(approx) && approx > -500.f && approx < 5000.f) {
            z = approx + 0.5f;
        } else {
            float groundZ = 0.f;
            Vector3 probe = mkVec(p.x, p.y, 1000.f);
            if (MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(probe, reinterpret_cast<Any>(&groundZ), 0) != FALSE &&
                std::isfinite(groundZ) && groundZ > -500.f && groundZ < 5000.f) {
                z = groundZ + 0.5f;
            }
        }
    }
    int h = MAP::BLIP_ADD_FOR_COORDS(kCleanBaseStyleHash, mkVec(p.x, p.y, z));
    if (h <= 0 || !HUD::DOES_BLIP_EXIST(h)) return 0;
    HUD::SET_BLIP_SPRITE(h, joaat(cm.blipIcon), FALSE);
    MAP::BLIP_ADD_MODIFIER(h, kModNoMinimapEdgeHash);
    MAP::BLIP_ADD_MODIFIER(h, kModWideZoomHash);
    MAP::BLIP_ADD_MODIFIER(h, cm.colorModHash);
    if (g_mem1021Ok) {
        char label[512];
        std::snprintf(label, sizeof(label), "[%s] %s", cm.shortZh, p.name.c_str());
        setBlipLiteralName1021(g_gameBase, h, label);
    }
    HUD::SET_BLIP_SCALE(h, 1.0f);
    return h;
}

// 立刻让一个 blip 从地图上消失: 先缩放到 0 (即使 REMOVE_BLIP 被悬停占用也能马上不可见), 再删除。
// 返回 true 表示 REMOVE_BLIP 后句柄已不存在。
static bool forceRemoveBlipNow(int h) {
    if (h <= 0) return true;
    if (!HUD::DOES_BLIP_EXIST(h)) return true;
    HUD::SET_BLIP_SCALE(h, 0.0f);
    int tmp = h;
    removeBlipHandle(tmp);
    return HUD::DOES_BLIP_EXIST(h) == FALSE;
}

// 暂停地图里按 F3 的即时处理(后台线程调用, 不碰任何原生):
// 1) 立即写入手动隐藏并重建隐藏集(关游戏也不会丢); 2) 直接改 CBlip 内存坐标把标点挪出地图 → 立刻消失。
// 之后 g_f3Target 交给恢复运行的脚本纤程 hideHovered() 做正式 REMOVE_BLIP。
void hideHoveredNowFromThread(int32_t hov) {
    if (hov <= 0) return;
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    if (g_hiddenHandles.count(hov)) return;
    for (const auto& b : g_active) {
        if (b.handle != hov) continue;
        if (b.poi < 0 || b.poi >= int(g_pois.size())) break;
        const Poi& p = g_pois[b.poi];
        if (g_manualHidden.insert(p.extId).second) {
            saveManualHidden();
            rebuildHidden();
        }
        int cands = 0;
        ULONGLONG scanMs = 0;
        const uintptr_t rec = teleportAuthoritativeRecordFar(hov, &cands, &scanMs);
        logMsg(KEROSENE_LOG_INFO, "[thread] F3 memory hide [handle=%d] [%s] %s (%s) rec=%llx tp=%d cands=%d scan=%llums",
               hov, kCats[p.cat].shortZh, p.name.c_str(), p.extId.c_str(),
               static_cast<unsigned long long>(rec), rec ? 1 : 0, cands, static_cast<unsigned long long>(scanMs));
        return;
    }
    logMsg(KEROSENE_LOG_INFO, "[thread] F3 hover handle=%d not an active mod blip", hov);
}

void hideHovered(int32_t hov) {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    // 用独立线程持续轮询缓存的悬停 handle(见 hoverHideThreadProc), 按键瞬间现场读常是 0。
    if (!hov) hov = g_cachedHover.load();
    if (!hov) {
        logMsg(KEROSENE_LOG_INFO, "F3: 当前没有悬停的标点 (缓存hover=%d)", hov);
        return;
    }
    if (g_hiddenHandles.count(hov)) return;  // 悬停字段残留: 该标点已处理过, 静默忽略
    for (const auto& b : g_active) {
        if (b.handle != hov) continue;
        const Poi& p = g_pois[b.poi];
        // 线程可能已在暂停地图里写入 manualHidden 并挪走坐标; 这里无论如何都要把活跃记录正式移除。
        const bool added = g_manualHidden.insert(p.extId).second;
        if (added) {
            saveManualHidden();
            rebuildHidden();
        }
        bool gone = false;
        for (size_t i = 0; i < g_active.size(); ++i) {
            if (g_active[i].poi == b.poi) {
                const int hh = g_active[i].handle;
                gone = forceRemoveBlipNow(hh);
                g_hiddenHandles.insert(hh);
                if (!gone) g_pendingKill.push_back(hh);
                g_hasBlip[g_active[i].poi] = 0;
                g_active[i] = g_active.back();
                g_active.pop_back();
                g_activeDirty = true;
                break;
            }
        }
        logMsg(KEROSENE_LOG_INFO, "F3: 已消除悬停标点 [handle=%d] [%s] %s (%s) gone=%d%s",
               hov, kCats[p.cat].shortZh, p.name.c_str(), p.extId.c_str(), gone ? 1 : 0,
               added ? "" : " (already-hidden)");
        return;
    }
    logMsg(KEROSENE_LOG_INFO, "F3: 悬停的不是本模组标点 (handle=%d)", hov);
}

// 移除已隐藏/已收集的活跃 blip, onTick 与独立线程共用。
void pruneHiddenBlips() {
    std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
    bool removedAny = false;
    for (size_t i = 0; i < g_active.size();) {
        const auto& b = g_active[i];
        if (b.poi >= 0 && b.poi < int(g_pois.size()) && visiblePoi(g_pois[b.poi])) {
            ++i;
            continue;
        }
        if (b.handle) {
            int hh = b.handle;
            // 仅 REMOVE_BLIP 在"悬停/选中"状态下会被游戏忽略(实测 v1.4.0 F3 与 v1.7.0 刚捡起的卡):
            // 先 SET_BLIP_SCALE(0) 立刻不可见, 再 REMOVE_BLIP; 若仍未消失交给线程逐帧补删。
            const bool gone = forceRemoveBlipNow(hh);
            g_hiddenHandles.insert(hh);
            if (!gone) g_pendingKill.push_back(hh);
        }
        if (b.poi >= 0 && b.poi < int(g_hasBlip.size())) g_hasBlip[b.poi] = 0;
        g_active[i] = g_active.back();
        g_active.pop_back();
        removedAny = true;
    }
    if (removedAny) g_activeDirty = true;
}

// 独立线程: 暂停地图打开时 onTick 停摆, 只有线程还活着。
// 持续轮询悬停 handle 并检测 F3, 让"悬停标点 + F3 消除"在暂停地图里也能用。
static DWORD WINAPI hoverHideThreadProc(LPVOID) {
    static bool prevF3 = false, prevF2 = false;
    while (!g_hideThreadStop.load(std::memory_order_relaxed)) {
        Sleep(33);
        if (!g_api) continue;
        // 线程只做内存/文件读取 + 按键标记; 任何游戏原生调用(删标点/查询)必须交给脚本纤程 pumpBlips。
        static auto nextProgPoll = std::chrono::steady_clock::now();
        static auto nextLivePoll = std::chrono::steady_clock::now();
        const auto nowTp = std::chrono::steady_clock::now();
        if (nowTp >= nextProgPoll) {
            nextProgPoll = nowTp + std::chrono::milliseconds(1500);
            loadGtaVimapProgress();
        }
        if (nowTp >= nextLivePoll) {
            nextLivePoll = nowTp + std::chrono::milliseconds(700);
            refreshLiveCollectibles();
        }
        const int32_t hov = g_mem1021Ok ? readHoveredBlipHandle() : 0;
        if (hov != 0) {
            g_cachedHover.store(hov, std::memory_order_relaxed);
            g_cachedHoverTick.store(GetTickCount64(), std::memory_order_relaxed);
        }
        if (hov != g_lastLoggedHover) {
            g_lastLoggedHover = hov;
            logMsg(KEROSENE_LOG_INFO, "[thread] hover handle -> %d", hov);
        }
        const bool f2 = (GetAsyncKeyState(0x71) & 0x8000) != 0;
        const bool f3 = (GetAsyncKeyState(0x72) & 0x8000) != 0;
        if (f2 && !prevF2) g_f2Requested.store(true, std::memory_order_relaxed);
        if (f3 && !prevF3) {
            // 悬停缓存只在 400ms 内有效: 光标从标点移开(悬停读数为 0)后按 F3 不应误删旧悬停点。
            int32_t target = hov;
            if (!target) {
                const ULONGLONG tick = g_cachedHoverTick.load(std::memory_order_relaxed);
                if (tick != 0 && GetTickCount64() - tick <= 400)
                    target = g_cachedHover.load(std::memory_order_relaxed);
            }
            logMsg(KEROSENE_LOG_INFO, "[thread] F3 pressed, hover=%d cached=%d target=%d",
                   hov, g_cachedHover.load(), target);
            if (target != 0) {
                // 只有脚本纤程被暂停冻结时才做内存改写(扫描约 0.1~0.5s); 正常游戏里交给 pumpBlips 原生删。
                const ULONGLONG lp = g_lastPumpMs.load(std::memory_order_relaxed);
                const bool pumpAlive = lp != 0 && (GetTickCount64() - lp) <= 300;
                if (!pumpAlive) hideHoveredNowFromThread(target);
                else logMsg(KEROSENE_LOG_INFO, "[thread] F3: pump alive, defer to script fiber");
                g_f3Target.store(target, std::memory_order_relaxed);
                g_cachedHover.store(0, std::memory_order_relaxed);
                g_cachedHoverTick.store(0, std::memory_order_relaxed);
            }
            g_f3Requested.store(true, std::memory_order_relaxed);
        }
        prevF2 = f2;
        prevF3 = f3;
    }
    return 0;
}

static void startHoverHideThread() {
    if (g_hideThread) return;
    g_hideThreadStop.store(false);
    g_hideThread = CreateThread(nullptr, 0, hoverHideThreadProc, nullptr, 0, nullptr);
}

static void stopHoverHideThread() {
    g_hideThreadStop.store(true);
    if (g_hideThread) {
        WaitForSingleObject(g_hideThread, 800);
        CloseHandle(g_hideThread);
        g_hideThread = nullptr;
    }
}

// 所有游戏原生调用(建/删/查询标点)都在这里, 由 ViceHook 脚本纤程每帧调用(暂停地图时也继续跑)。
// Kerosene 的 register_tick 回调在暂停地图会停, 所以它只作为兜底, 真正主力是脚本纤程。
void pumpBlips() {
    if (!g_pumpMutex.try_lock()) return;
    struct PumpUnlock { std::mutex& m; ~PumpUnlock() { m.unlock(); } } _un{g_pumpMutex};
    if (!g_api) return;
    g_lastPumpMs.store(GetTickCount64(), std::memory_order_relaxed);
    const auto nowTp = std::chrono::steady_clock::now();
    double dt = 0.0;
    if (g_pumpLast.time_since_epoch().count() != 0)
        dt = std::chrono::duration<double>(nowTp - g_pumpLast).count();
    g_pumpLast = nowTp;
    if (dt < 0.0) dt = 0.0;
    if (dt > 1.0) dt = 1.0;
    g_now += dt;

    if (g_f2Requested.exchange(false, std::memory_order_relaxed)) {
        std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
        g_preset = (g_preset + 1) % 5;
        g_mask = presetMask(g_preset);
        g_hiddenDirty = true;
        logMsg(KEROSENE_LOG_INFO, "F2 preset=%d (%s) mask=0x%X", g_preset, kPresetNames[g_preset], g_mask);
    }
    if (g_f3Requested.exchange(false, std::memory_order_relaxed)) {
        const int32_t t = g_f3Target.exchange(0, std::memory_order_relaxed);
        hideHovered(t);
    }

    const bool loading = (g_saveLoadOk && vh::invoke<BOOL>(kSavegameLoadPending) != FALSE) ||
                         (g_loadingScreenOk && DLC::GET_IS_LOADING_SCREEN_ACTIVE() != FALSE);
    if (loading || !g_enabled) {
        if (!g_loading || !g_active.empty()) {
            clearAllBlips();
            g_loading = true;
        }
        return;
    }
    if (g_loading) {
        g_loading = false;
        logMsg(KEROSENE_LOG_INFO, "session live again; rebuilding blips preset=%d (%s)", g_preset, kPresetNames[g_preset]);
    }

    if (g_discoverOk && g_now >= g_vehPollNext) {
        g_vehPollNext = g_now + 2.0;
        pollVehicleDiscovery();
    }
    if (g_discoverOk && g_now >= g_wepPollNext) {
        g_wepPollNext = g_now + 2.0;
        pollWeaponOwnership();
    }
    if (g_hiddenDirty) rebuildHidden();

    // Remove blips that are no longer visible.
    pruneHiddenBlips();

    // 补删之前没删掉的标点(每帧重试)。
    {
        std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
        for (size_t i = 0; i < g_pendingKill.size();) {
            const int h = g_pendingKill[i];
            bool tracked = false;
            for (const auto& ab : g_active) {
                if (ab.handle == h) { tracked = true; break; }
            }
            if (tracked) {
                g_pendingKill[i] = g_pendingKill.back();
                g_pendingKill.pop_back();
                continue;
            }
            if (!HUD::DOES_BLIP_EXIST(h)) {
                logMsg(KEROSENE_LOG_INFO, "[pump] pending kill done handle=%d", h);
                g_pendingKill[i] = g_pendingKill.back();
                g_pendingKill.pop_back();
            } else {
                HUD::SET_BLIP_SCALE(h, 0.0f);
                int tmp = h;
                removeBlipHandle(tmp);
                ++i;
            }
        }
    }

    // Create missing blips, throttled per tick.
    {
        std::lock_guard<std::recursive_mutex> lk(g_blipsMutex);
        int created = 0;
        for (const auto& p : g_pois) {
            if (created >= kCreatePerTick) break;
            if (g_hasBlip[p.id]) continue;
            if (!visiblePoi(p)) continue;
            int h = createBlipForPoi(p);
            if (h <= 0) {
                ++g_rejected;
                if (g_now >= g_nextRejectLog) {
                    g_nextRejectLog = g_now + 5.0;
                    logMsg(KEROSENE_LOG_WARNING, "blip create refused (active=%zu/%zu rejected=%u)", g_active.size(), g_pois.size(), g_rejected);
                }
                break;
            }
            g_hasBlip[p.id] = 1;
            g_active.push_back({p.id, h});
            ++created;
            g_activeDirty = true;
        }
    }

    if (g_activeDirty && g_now >= g_writeAfter) saveActiveFile();

    if (g_now >= g_nextLog) {
        g_nextLog = g_now + 30.0;
        logMsg(KEROSENE_LOG_INFO, "state: active=%zu/%zu mask=0x%X preset=%d hidden=%zu live=%zu veh=%zu wep=%zu rejected=%u",
               g_active.size(), g_pois.size(), g_mask, g_preset, g_hidden.size(),
               g_liveFound.size(), g_vehFound.size(), g_wepFound.size(), g_rejected);
    }
}

void onTick(void*, double) { pumpBlips(); }

static void scriptPumpMain() {
    while (!g_scriptStop.load(std::memory_order_relaxed)) {
        pumpBlips();
        scriptWait(0);
    }
}

void onEffectsOff(void*, const KeroEventV1*) {
    g_enabled = false;
    clearAllBlips();
}

bool loadCatalog() {
    g_pois.clear();
    g_pois.reserve(kDataRowCount);
    for (size_t i = 0; i < kDataRowCount; ++i) {
        const auto& r = kDataRows[i];
        if (r.cat >= kCatCount || !r.id || !*r.id || !std::isfinite(r.x) || !std::isfinite(r.y)) continue;
        Poi p;
        p.id = static_cast<int>(g_pois.size());
        p.cat = r.cat;
        p.x = r.x;
        p.y = r.y;
        p.z = r.z;
        p.extId = r.id;
        p.name = r.name ? r.name : "";
        p.group = r.group ? r.group : "";
        p.trustZ = r.trustZ != 0;
        p.hashOff = r.hashOff;
        p.hashCnt = r.hashCnt;
        g_pois.push_back(std::move(p));
    }
    g_hasBlip.assign(g_pois.size(), 0);
    g_hashHidden.assign(g_pois.size(), 0);
    int counts[kCatCount] = {};
    for (const auto& p : g_pois) ++counts[p.cat];
    int grouped = 0;
    for (const auto& p : g_pois) if (!p.group.empty()) ++grouped;
    int trusted = 0, hashed = 0;
    for (const auto& p : g_pois) { if (p.trustZ) ++trusted; if (p.hashCnt > 0) ++hashed; }
    logMsg(KEROSENE_LOG_INFO, "catalog loaded: total=%zu counts=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d] grouped=%d trustZ=%d hashed=%d",
           g_pois.size(), counts[0], counts[1], counts[2], counts[3], counts[4],
           counts[5], counts[6], counts[7], counts[8], counts[9], counts[10], counts[11], grouped, trusted, hashed);
    return !g_pois.empty();
}

}  // namespace

extern "C" {

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    if (!out || out->size < sizeof(KeroseneAddonInfoV1)) return KEROSENE_BAD_ARG;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    out->flags = 0;
    std::snprintf(out->id, sizeof(out->id), "local.native-collectibles");
    std::snprintf(out->name, sizeof(out->name), "原生收集品地图标点");
    std::snprintf(out->version, sizeof(out->version), "1.7.7");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!api || api->size < sizeof(KeroseneApiV1)) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    g_enabled = true;
    g_blipsOk = nativeExists(kAddForCoords) && nativeExists(kSetSprite) && nativeExists(kRemoveBlip) &&
                nativeExists(kBlipExists);
    g_saveLoadOk = nativeExists(kSavegameLoadPending);
    g_loadingScreenOk = nativeExists(kLoadingScreen);
    g_blipTextOk = nativeExists(kBlipSetTextByHash);
    g_discoverOk = nativeExists(kIsDiscovered);
    g_invOk = nativeExists(kNativePedInventory) && nativeExists(kNativeInvItemCount);
    g_gameBase = reinterpret_cast<uintptr_t>(getGameBase());
    g_mem1021Ok = (getGameVersion() == kGameVer1021) && isCanonicalPtr(g_gameBase);

    char dirBuf[512] = {};
    if (KEROSENE_API_HAS(api, get_data_dir) && api->get_data_dir(api->context, dirBuf, sizeof(dirBuf)) == KEROSENE_OK) {
        g_dataDir = utf8ToWide(dirBuf);
        std::error_code ec;
        fs::create_directories(g_dataDir, ec);
    }
    if (!g_dataDir.empty()) {
        std::wstring lp = (fs::path(g_dataDir) / L"native_collectibles.log").wstring();
        g_logFile = _wfopen(lp.c_str(), L"a");
    }
    if (!g_blipsOk) {
        logMsg(KEROSENE_LOG_WARNING, "native blip APIs unavailable; plugin idle");
        return KEROSENE_OK;
    }
    cleanupLeftoverBlips();
    loadManualHidden();
    loadGtaVimapProgress();
    rebuildHidden();
    if (!loadCatalog()) return KEROSENE_BAD_ARG;
    if (KEROSENE_API_HAS(api, subscribe)) {
        api->subscribe(api->context, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
    }
    api->register_tick(api->context, onTick, nullptr);
    startHoverHideThread();
    if (!g_scriptRegistered && g_selfModule) {
        g_scriptStop.store(false, std::memory_order_relaxed);
        scriptRegister(g_selfModule, scriptPumpMain);
        g_scriptRegistered = true;
    }
    logMsg(KEROSENE_LOG_INFO, "v1.7.7 init ok: blips=%d mem1021=%d disc=%d inv=%d script=%d collected=%zu manualHidden=%zu preset=0(all) live=%zu",
           g_blipsOk ? 1 : 0, g_mem1021Ok ? 1 : 0, g_discoverOk ? 1 : 0, g_invOk ? 1 : 0, g_scriptRegistered ? 1 : 0,
           g_collected.size(), g_manualHidden.size(), g_liveFound.size());
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    if (g_scriptRegistered && g_selfModule) {
        g_scriptStop.store(true, std::memory_order_relaxed);
        scriptUnregister(g_selfModule);
        g_scriptRegistered = false;
    }
    stopHoverHideThread();
    clearAllBlips();
    saveActiveFile();
    if (g_logFile) {
        std::fclose(g_logFile);
        g_logFile = nullptr;
    }
    g_api = nullptr;
}

}  // extern "C"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_selfModule = hModule;
    if (reason == DLL_PROCESS_DETACH) {
        g_hideThreadStop.store(true);
        g_scriptStop.store(true);
    }
    return TRUE;
}
