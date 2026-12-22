# NativeCollectibles 原生收集品地图标点（`v1.7.7`）

[English](./README.md) | [简体中文](./README.zh-CN.md)

面向 **GTA VI 单机故事模式（v1.0.2.1，构建号 `1794606036`）** 的全收集品世界地图标点插件，支持 Windows x64 下的 **Vodka**、**Larp / Larp-Turbo**、**Nerr**、**VIctory** 兼容层，基于 **ViceHook** 与 **Kerosene** 构建。

> **衍生作品 / 原作者署名**：NativeCollectibles 是基于 **wuruoye** 的 **[HiddenMapBlips](https://github.com/wuruoye/GTA6-Mods/tree/main/mods/hidden-map-blips)**（MIT 许可）独立扩展而来的粉丝作品。原生标点渲染方式、暂停地图悬停/文本处理、经核验的游戏内存常量与稀有载具发现逻辑均来自原插件。本项目与原作者无隶属关系，也不代表原作者认可。
>
> **仅限离线单机故事模式。** 本仓库及发行包不包含任何游戏本体文件、游戏资产、存档或第三方二进制依赖。

## 核心功能

- **10 类共 1,240 处地图标点**（刻意剔除了没有实用价值或不属于收集品的类别）：
  - **480** 张收藏卡
  - **29** 块奢华手表
  - **137** 本杂志 / 造型书刊
  - **6** 封瓶中信
  - **33** 处水下发现
  - **7** 张独特歌单
  - **115** 把独特武器
  - **101** 处 WAiNK 扫描点
  - **118** 个上锁箱子
  - **214** 处稀有载具位置
- **实时存档进度自动隐藏**（无需手动同步）：
  - 直接读取游戏内存中的 `CCollectableManager` 实时状态，已收集的收集品立即从地图隐去。
  - 稀有载具通过原生 `CDiscoverableManager::IsDiscovered`（`PROG_VEHICLES_UNIQUE`）判定。
  - 独特武器通过 `IsDiscovered(0, 5, kitHash)`（`PROG_WEAPONS_UNIQUE`）以及杰森 / 露西亚背包物品计数判定是否已拥有；同一把武器套件的所有点位会一起隐藏，重新登录后也不会再出现。
  - 杂志 / 书刊只要收集任意一本，同一本书的全部副本标点一起隐藏。
- **暂停地图即时隐藏（`F3`）**：把鼠标悬停在标点上按 `F3` 即可立即隐藏。即使暂停地图冻结脚本纤程也能工作：临时改写游戏的权威标点记录坐标，关图后再由脚本纤程调用原生接口正式删除。手动隐藏结果写入 `manual_hidden.txt`，重启游戏后依然保留。
- **预设循环（`F2`）**：在 5 档预设间切换——全部分类、仅收藏卡、小收集品（卡 / 表 / 杂志 / 瓶中信 / 歌单）、容器与载具（水下 / 武器 / WAiNK / 锁箱 / 稀有载具）、全部隐藏。
- **原生地图样式**：使用原生商店标点样式，不挤占小地图边缘、不产生 3D 世界飘点，中文名称显示，无需额外菜单。
- **日常使用不改游戏代码**：自动隐藏只做只读进度查询；`F3` 的内存写入仅限于临时重定向当前悬停标点的记录坐标。

## 安装方式

1. 先按兼容层安装上游框架（本仓库不捆绑）：
   - **游戏版本**：GTA VI 单机故事模式 **v1.0.2.1**（PE 时间戳 `1794606036`，Windows x64）
   - **[ViceHook 0.3.2+](https://github.com/0x000NULL/vicehook/releases)**（实测环境为 VISE 0.9.5 自带的 ViceHook 001400）
   - **[Kerosene 0.10.1+](https://github.com/ACDevkit/Kerosene/releases)**（实测 Kerosene 0.14.0-alpha，扩展接口 ABI v1.1）
2. 将 `NativeCollectibles.asi` 复制到对应启动器的 Kerosene 插件 / 附加组件目录：

   | 兼容层 | 常见目录 |
   |---|---|
   | **Vodka 0.8.1 + VISE** | `<Vodka 目录>\plugins\` |
   | **Larp / Larp-Turbo** | `<Larp 目录>\mods\` |
   | **Nerr** | `<Nerr 目录>\mods\` |
   | **VIctory** | `%LOCALAPPDATA%\victory\mods\` |

3. 启动游戏。暂停大地图与附近小地图会显示标点。插件在 Kerosene 中注册为 `local.native-collectibles`（`原生收集品地图标点`），日志位于 `Kerosene\addons\local.native-collectibles\native_collectibles.log`。

## 按键说明

| 按键 | 作用 |
|---|---|
| `F2` | 循环切换显示预设（全部 → 仅收藏卡 → 小收集品 → 容器与载具 → 全部隐藏） |
| `F3` | 隐藏暂停地图上当前鼠标悬停的标点；选择会保存并在重新登录后继续生效 |

已收集 / 已发现的目标、已拥有的独特武器会**自动隐藏**，无需按键。

## 卸载方式

退出游戏后删除插件目录中的 `NativeCollectibles.asi` 即可，不会修改任何存档。也可以一并删除 `Kerosene\addons\local.native-collectibles\` 数据目录（内含日志与 `manual_hidden.txt`）。

## 注意事项与已知限制

- 瓶中信（6）、独特歌单（7）与上锁箱子（118）在收藏系统中没有逐项存档哈希，如需提前隐藏请用 `F3` 手动处理。
- 独特武器归属依赖游戏原生的发现标记与杰森 / 露西亚背包计数，每 2 秒轮询一次，因此拾取后标点最多约 2 秒内消失。
- 仅针对构建号 `1794606036` 适配；其他游戏版本的内存布局可能不同，不在支持范围内。
- 替换 `.asi` 前请先完全退出游戏。

## 从源码编译

见 [BUILDING.md](./BUILDING.md)。仓库包含完整插件源码（`src/native_collectibles.cpp`）与生成好的数据表（`src/collectibles_data.inc`）；`build.cmd` 可配合 MSVC x64 及上游 ViceHook / Kerosene SDK 头文件生成 `release\NativeCollectibles.asi`。

## 鸣谢、许可与声明

- **许可证**：本仓库的原创代码与修改部分均以 [MIT License](./LICENSE) 开源，并保留 **wuruoye**（`HiddenMapBlips`）的原始版权声明。
- **上游与第三方署名**：详见 [THIRD-PARTY-NOTICES.md](./THIRD-PARTY-NOTICES.md)，包括 **HiddenMapBlips（wuruoye，MIT）**、**ViceHook**、**Kerosene**、**Open GTA 6 Map（CC BY 4.0）**、**LootGoblinTracker（Matotoru）** 与 **GTAVIMap Native（sizzlins，MIT）**。
- **AI 辅助开发声明**：部分代码、数据转换与文档在人工设计、审阅及游戏内实测验证下借助 AI 辅助完成。
- **商标声明**：GTA VI 及相关商标归 Take-Two Interactive / Rockstar Games 所有。本项目为非商业粉丝项目，与上述公司无关联，也未获其认可。
