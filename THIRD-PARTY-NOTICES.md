# Third-Party Notices / 第三方声明

NativeCollectibles is a fan-made derivative of **HiddenMapBlips** by **wuruoye**. Original code and modifications in this repository are licensed under the MIT License (see [LICENSE](./LICENSE)); the original copyright notice is retained.

No game executables, game assets, encryption keys, player saves, or compiled third-party binaries are included in this repository or its release packages.

## 1. HiddenMapBlips / GTA6-Mods (upstream base)

- Author: **wuruoye**
- Repository: <https://github.com/wuruoye/GTA6-Mods>
- Mod page: <https://github.com/wuruoye/GTA6-Mods/tree/main/mods/hidden-map-blips> (`v4.3.2-no-cards`)
- License: **MIT License** (`Copyright (c) 2026 wuruoye`)
- How this project builds on it:
  - Native blip creation, text, styling and pause-map hover handling approach, and the verified GTA VI 1.0.2.1 memory/blip constants.
  - The 214 rare-vehicle entries and `CDiscoverableManager::IsDiscovered(0, 3, key)` discovery logic originate from `HiddenMapBlips` (`native_guides.inc` / `vehicle_policy.hpp`).
  - `v4.3.2-no-cards` was the starting base for this plugin's code structure; the collectible catalog, live collectible hashing, F2/F3 controls, magazine grouping, and unique-weapon ownership detection were added in this derivative.

## 2. Runtime & compile-time frameworks (not redistributed)

### ViceHook

- Repository: <https://github.com/0x000NULL/vicehook>
- Author: Ethan Aldrich
- License:
  - ViceHook source code and SDK headers (`main.h`, `types.h`, `natives.h`, `ViceHook.lib`): **MIT License** (`Copyright (c) 2026 Ethan Aldrich`)
  - Native database (`data/`) and generated `sdk/inc/natives.h`: **Creative Commons Attribution 4.0 International (CC BY 4.0)**
- Usage: Referenced at compile time and loaded at runtime via `ViceHook.dll`. Neither `ViceHook.dll` nor `ViceHook.lib` is redistributed here.

### Kerosene

- Repository: <https://github.com/ACDevkit/Kerosene>
- Authors: ACDevkit and Kerosene contributors
- License: **MIT License** (`Copyright (c) 2026 ACDevkit and the Kerosene contributors`)
- Usage: Referenced at compile time via `kerosene_addon.h` (Addon ABI v1.1) and hosted at runtime by `Kerosene.asi`. Neither `Kerosene.asi` nor its bundled assets are redistributed here.

## 3. Data sources & community projects

The plugin's embedded catalog (`src/collectibles_data.inc`) is compiled from community-maintained location data and game-extracted values. We gratefully credit the following projects. Their licenses apply to their own data; they do not endorse this project.

### Open GTA 6 Map / GTAVIMap Native

- Data: **Open GTA 6 Map** community location dataset — **CC BY 4.0** (attribution required)
- Tool/reference: **GTAVIMap Native** by **sizzlins** (MIT License); used as the local reference viewer and its live `CCollectableManager` reading approach (`0x09DC62B8`) follows the same source.
- Usage: Base coordinates for collectibles without native game-extracted markers, and reference for live collected-state reading.

### LootGoblinTracker

- Author: **Matotoru**
- Repository: <https://github.com/Matotoru/LootGoblinTracker>
- Usage: Collectible key hashes (`collection_details.json`), unique-weapon kit hashes (`unique_weapons.json` `kitHash`), and label mappings used to build the catalog.
- Note: Only derived lookup keys and compiled coordinate rows are included in `src/collectibles_data.inc`; the upstream datasets themselves are not redistributed in this repository.

### Game-extracted marker data

- Collectible/world marker positions and native keys extracted from GTA VI build `1794606036` (cards, watches, magazines, WAiNK scans, underwater discoveries, etc.) were cross-referenced from community map caches (including the `native-*.json` marker sets used with GTAVIMap). Two unique-weapon kit hashes not present upstream were matched against in-game collection data and the original author's weapon guide list.

### Chinese localized names

- Chinese display names are adapted from community Chinese map/guide translations (including 游民星空 / Gamersky's GTA6 interactive map) with later normalization and corrections; English names are retained for items without a reliable Chinese name.

## 4. Platform & compiler libraries

- Windows SDK / Win32 APIs (`kernel32`, `user32`, etc.) provided by Microsoft Windows and used via MSVC 14.44 (Visual Studio 2022 Build Tools).

## 5. Trademarks

GTA VI, Grand Theft Auto, Rockstar Games and related marks are trademarks of Take-Two Interactive Software, Inc. and/or its subsidiaries. This is an unofficial, non-commercial fan project and is not affiliated with, sponsored by, or endorsed by them.
