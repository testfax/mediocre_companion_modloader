# Mediocre Companion Modloader

**Author:** Medi0cr3  
**Version:** 0.1.2  
**Platform:** Windows x64  
**Loader:** Keem's Dirt Town Mod Loader 4.0.1

Keep native format 2 vehicle mods in the same game `Mods` folder as the rest of your pack. This companion installs missing native mods into Dirt Town's AppData mod folders, synchronizes copies it manages, and requests the game's native Reload action from an idle menu during the same launch.

## Install

1. Install Keem's Mod Loader 4.0.1, or a compatible newer loader that supports your game build and the API used here.
2. Download **`mediocre_companion_modloader-0.1.2.zip`** from [Releases](https://github.com/testfax/mediocre_companion_modloader/releases).
3. Extract the ZIP into the folder containing `dirttown.exe`. Keep the existing native vehicle folders in `Mods`.
4. Launch Dirt Town normally.

The archive contains exactly these two files:

- `Mods/mediocre_companion_modloader/mod.toml`
- `Mods/mediocre_companion_modloader/mediocre_companion_modloader.dll`

For an upgrade from an earlier name, remove `Mods/dirttownmodpackmanager` or `Mods/mediocres_companion_modloader` if present, so only this companion loads. Existing native-mod ownership records remain compatible.

## Synchronization

The companion scans existing numeric account folders under `%APPDATA%\Dirt Town` and installs into each account's `mods` directory. It keeps the original pack files in the game's `Mods` directory.

- Detects top-level `format = 2` manifests; skips disabled folders and other mod formats.
- Installs missing native mods and updates copies marked as managed by this companion.
- Adopts an unmanaged copy only when its files already match the pack; differing unmanaged copies are logged and skipped.
- Uses staged copies and byte-for-byte comparison before replacement. Previous copies and incomplete staging folders are retained outside the native mod scan directory.
- Skips copies carrying recognized Workshop or Keem ownership markers, and preserves installed versions that compare as newer dotted numeric versions.
- Copies flat native-mod files; source subdirectories are skipped. It does not download updates from GitHub or remove installed mods solely because their source folders disappear.

## Automatic reload and game updates

Version 0.1.2 finds the menu renderer at runtime using unique instruction signatures, a decoded call target, and x64 function-boundary checks. It does not rely on a fixed game fingerprint or renderer address.

After successful synchronization, it arms one native Reload request for an idle menu. Already-current synchronized mods also arm this request. The hook does not overwrite a pending player menu action. This release retains the existing synchronization and reload implementation; removing the earlier release labels does not add new runtime verification.

Address changes can be tolerated while the checked instruction patterns and calling convention remain compatible. Larger game changes may require an update. Keem's loader must still support the game build. If the companion cannot validate the signatures or install the hook, it retains synchronization and reports that automatic reload is unavailable.

The reload log confirms submission of the native action, not that every vehicle was accepted by the game. In-game behavior has not been revalidated as part of preparing these release files.

## Logs

- `Mods\mediocre_companion_modloader.log`: synchronization and hook setup; replaced on each launch.
- `Mods\modloader.log`: mirrored messages when Keem's API is available, including native Reload action submission.

## Build from source

The repository includes the C source, x64 stack-probe assembly, Kernel32 import definition, loader manifest, and both build scripts. LLVM **clang** and **lld-link** are required. No Windows SDK headers or separate C runtime DLL are needed by this freestanding build.

- Windows: put LLVM's tools on `PATH` and run `build.bat`.
- Linux: put LLVM's tools on `PATH` and run `bash build.sh`.
- Set `MCM_CLANG` and `MCM_LLD_LINK` to tool paths if the commands are named differently.

The output is `build/mediocre_companion_modloader.dll`. The release was built with LLVM-MinGW 20261202 (Clang 23.1.7), targeting `x86_64-pc-windows-msvc`. The scripts use a fixed PE timestamp for repeatable outputs with the same toolchain.

Run `python3 package.py` after building to create the runtime ZIP, source ZIP, standalone DLL, and `SHA256SUMS.txt` in `dist`. Python 3 is only needed for packaging. See [BUILD_INFO.md](BUILD_INFO.md) for the build and validation record.

## Source distribution

Source is provided alongside the compiled release. No license has been selected for this repository.
