# NativeCollectibles (`v1.7.7`)

[English](./README.md) | [简体中文](./README.zh-CN.md)

All-collectibles world-map blip plugin for **GTA VI Story Mode (v1.0.2.1, Build `1794606036`)** on Windows x64 compatibility layers (**Vodka**, **Larp / Larp-Turbo**, **Nerr**, **VIctory**), built on **ViceHook** and **Kerosene**.

> **Derivative work / upstream credit**: NativeCollectibles is an independent fan-made extension of **[HiddenMapBlips](https://github.com/wuruoye/GTA6-Mods/tree/main/mods/hidden-map-blips)** by **wuruoye** (MIT License). The native blip rendering approach, pause-map hover/text handling, verified game constants, and rare-vehicle discovery logic are based on the original plugin. This project is not affiliated with or endorsed by the original author.
>
> **Offline story mode only.** No game files, game assets, saves, or third-party binaries are included in this repository or its release packages.

## Features

- **1,240 map markers in 10 collectible categories** (items that were not useful or are not collectibles were intentionally omitted):
  - **480** collectible cards
  - **29** luxury watches
  - **137** magazines / style books
  - **6** messages in bottles
  - **33** underwater discoveries
  - **7** unique playlists
  - **115** unique weapons
  - **101** WAiNK scans
  - **118** loot boxes
  - **214** rare vehicle locations
- **Live save-progress auto-hide** (no manual sync required):
  - Reads the game's live `CCollectableManager` state directly; already-collected entries disappear immediately.
  - Queries native `CDiscoverableManager::IsDiscovered` for rare vehicles (`PROG_VEHICLES_UNIQUE`).
  - Detects owned unique weapons through `IsDiscovered(0, 5, kitHash)` (`PROG_WEAPONS_UNIQUE`) and Jason / Lucia inventory item counts; every placement sharing the same weapon kit hides together and stays hidden after relogging.
  - Hides all copies of the same magazine/book as soon as one copy is collected.
- **Pause-map instant hide (`F3`)**: hover any marker and press `F3`. Works even while the Pause Map freezes script ticks by temporarily redirecting the game's authoritative blip record, then removing the blip through the native script fiber when the map closes. Choices are saved to `manual_hidden.txt` and persist across restarts.
- **Preset cycling (`F2`)**: cycles 5 presets — all categories, cards only, small collectibles (cards / watches / magazines / bottles / playlists), containers & vehicles (underwater / weapons / WAiNK / loot boxes / rare vehicles), and hide all.
- **Native map styling**: vanilla store blip style, no minimap-edge pile-up, Chinese display names, no world 3D clutter, and no Kerosene menu required.
- **No game-memory patching for normal use**: only read-only progress queries are used for auto-hide; the `F3` memory write is limited to a temporary coordinate redirect of the hovered blip record.

## Installation

1. Install the upstream framework for your compatibility layer first (not bundled here):
   - **Game**: GTA VI Story Mode **v1.0.2.1** (PE timestamp `1794606036`, Windows x64)
   - **[ViceHook 0.3.2+](https://github.com/0x000NULL/vicehook/releases)** (tested with the ViceHook 001400 shipped in VISE 0.9.5)
   - **[Kerosene 0.10.1+](https://github.com/ACDevkit/Kerosene/releases)** (tested with Kerosene 0.14.0-alpha; Addon ABI v1.1)
2. Copy `NativeCollectibles.asi` into the Kerosene addons / plugins folder used by your launcher:

   | Compatibility layer | Typical folder |
   |---|---|
   | **Vodka 0.8.1 + VISE** | `<Vodka folder>\plugins\` |
   | **Larp / Larp-Turbo** | `<Larp folder>\mods\` |
   | **Nerr** | `<Nerr folder>\mods\` |
   | **VIctory** | `%LOCALAPPDATA%\victory\mods\` |

3. Start the game. Markers appear on the Pause Map and nearby Minimap. The plugin registers under Kerosene as `local.native-collectibles` (`原生收集品地图标点`), and writes its log to `Kerosene\addons\local.native-collectibles\native_collectibles.log`.

## In-Game Controls

| Key | Action |
|---|---|
| `F2` | Cycle display preset (all → cards only → small collectibles → containers & vehicles → hide all) |
| `F3` | Hide the marker currently hovered on the Pause Map; the choice is saved and survives relogging |

Collected / discovered items and owned unique weapons are hidden automatically without pressing any key.

## Uninstallation

Exit the game and remove `NativeCollectibles.asi` from the plugins/addons folder. Your save files are never modified. You may also delete the plugin data folder `Kerosene\addons\local.native-collectibles\` (contains the log and `manual_hidden.txt`).

## Notes & Known Limitations

- Bottle messages (6), playlists (7), and loot boxes (118) have no per-item save hash in the collectible system; use `F3` to hide them manually if you want them gone before collecting.
- Unique weapon ownership relies on the game's native discovery flag and Jason/Lucia inventory counts. Detection is polled every 2 seconds, so a marker may take up to ~2 seconds to disappear after picking up a weapon.
- Designed for the specific game build `1794606036`; other game versions may change memory layouts and are not supported.
- Always exit the game before replacing the `.asi` file.

## Building from Source

See [BUILDING.md](./BUILDING.md). The repository includes the full plugin source (`src/native_collectibles.cpp`) and the generated data table (`src/collectibles_data.inc`); `build.cmd` builds `release\NativeCollectibles.asi` with MSVC x64 and the upstream ViceHook / Kerosene SDK headers.

## Credits, License & Disclosures

- **License**: original code and modifications in this repository are released under the [MIT License](./LICENSE), retaining the original copyright notice of **wuruoye** (`HiddenMapBlips`).
- **Upstream / third-party attribution**: see [THIRD-PARTY-NOTICES.md](./THIRD-PARTY-NOTICES.md), including **HiddenMapBlips (wuruoye, MIT)**, **ViceHook**, **Kerosene**, **Open GTA 6 Map (CC BY 4.0)**, **LootGoblinTracker (Matotoru)**, and **GTAVIMap Native (sizzlins, MIT)**.
- **AI-assisted development disclosure**: parts of the code, data conversion, and documentation were developed with AI coding assistance under human design, review, and in-game verification.
- **Trademarks**: GTA VI and all related marks are trademarks of Take-Two Interactive / Rockstar Games. This is a non-commercial fan project and is not affiliated with or endorsed by them.
