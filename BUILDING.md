# Building NativeCollectibles

This repository ships the complete plugin source (`src/native_collectibles.cpp`) and the generated catalog table (`src/collectibles_data.inc`), so no external Python data pipeline is required to compile the plugin.

## Requirements

- Windows x64
- MSVC (Visual Studio 2022 Build Tools / MSVC 14.44) with the Windows 10/11 SDK
- Upstream SDK files (not redistributed here):
  - **Kerosene**: `kerosene_addon.h` from <https://github.com/ACDevkit/Kerosene>
  - **ViceHook**: `inc/` (`natives.h`, `types.h`, `main.h`, `nativecaller.h`) and `lib/ViceHook.lib` from <https://github.com/0x000NULL/vicehook/releases>

## Build

Open an **x64 Native Tools Command Prompt** (or load the MSVC environment), then set the SDK paths and run `build.cmd`:

```bat
set "KEROSENE_INC=C:\path\to\Kerosene\include"
set "VICEHOOK_SDK=C:\path\to\vicehook\SDK"
build.cmd
```

Default paths (if the environment variables are unset) assume this repository sits next to a local checkout of `GTA6-Mods`:

- `..\GTA6-Mods\sdk\kerosene\include`
- `..\GTA6-Mods\sdk\vicehook\SDK`

`build.cmd` compiles with `/std:c++17 /O2 /MT /LD /utf-8` and writes `release\NativeCollectibles.asi`.

## Data table

`src/collectibles_data.inc` contains the generated `CatDataRow` table and hash pool used by the plugin. It is checked in so the plugin builds offline. Editing or regenerating it requires the upstream community datasets and is not part of this repository's build script.

## Verifying the binary

The current `v1.7.7` release binary has SHA-256:

```
c537f07aa92870cf95e86f2b9be9acd091fb3c974c130d43638589fb216aa6c5
```

You can verify a build or download with `certutil -hashfile release\NativeCollectibles.asi SHA256` (Windows) or `sha256sum`.
