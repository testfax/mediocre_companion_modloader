# Mediocre Companion Modloader

| Item | Value |
| --- | --- |
| Author | Medi0cr3 |
| Version | 0.1.4 |
| Platform | Windows x64 |
| Loader | Keem's Dirt Town Mod Loader 4.0.1 |

Keep native format 2 vehicle mods in the game's `Mods` folder with the rest of your pack. The companion installs missing native mods into existing Dirt Town account mod folders, updates copies it manages, and requests the game's native Reload action at the main menu.

Version 0.1.4 fixes staging when pack folders contain the companion's own `.dtpackmanager` ownership file. The source marker is ignored during copying and comparison. A fresh marker is created after staged files are verified, so distributing a previously managed mod folder no longer requires removing that file by hand.

The companion also enables `extended luau` in the game's `mod_configs/mod_loader.ini`. On the verified original Keem 4.0.1 binary, it asks the existing loader to initialize Luau during the same launch, before the companion synchronizes and reloads the native vehicle pack. It does not replace or patch `version.dll`.

## Install

1. With Dirt Town closed, keep your existing original Keem Mod Loader 4.0.1 installation.
2. Extract `mediocre_companion_modloader-0.1.4.zip` into the folder containing `dirttown.exe`. Replace both the companion DLL and `mod.toml` in the existing companion folder when upgrading.
3. Keep the native vehicle folders in your pack's `Mods` directory and launch Dirt Town normally.
4. Let the main menu appear before entering a world. Configuration, activation, and synchronization run once during the first main-menu callback reached by the companion.

The runtime archive contains exactly two files:

- `Mods/mediocre_companion_modloader/mod.toml`
- `Mods/mediocre_companion_modloader/mediocre_companion_modloader.dll`

There is no launcher, installer, replacement loader, or bundled INI. Remove an earlier `Mods/dirttownmodpackmanager` or `Mods/mediocres_companion_modloader` folder if present so only one companion loads. Existing native-mod ownership records remain compatible.

## Extended Luau startup

The startup task has this order:

1. Read `<game>/mod_configs/mod_loader.ini` and enable its effective `extended luau` value if needed. An already enabled value is left alone.
2. For the verified original loader, call its existing option reader and initialization functions. Check that both its Lua API and sandbox hook are available.
3. Synchronize the native format 2 mods from the pack into existing account mod folders.
4. On a validated native return layout, use this one menu invocation for Reload before the original renderer accepts input. The next invocation renders normally. If that extra layout check fails, retain the previous idle-only Reload behavior.

The INI updater preserves unrelated settings, comments, and line endings. Missing configuration is created; invalid, unsupported, read-only, or concurrently changed configuration is reported instead of blindly replaced. It uses a staged, verified file replacement. Configuration success and runtime activation success have separate log messages.

The manifest requests the loader's `tick` and `frame` integration during its normal startup. The companion validates both subscriptions before trying Luau initialization. Expensive work and private initializer calls run outside `DllMain`; activation runs on the game's main-menu thread.

**Startup scope:** Keem reads its settings and loads native plugin DLLs before the companion can run. This implementation activates Luau before the companion's native pack synchronization and before the hooked menu frame can enter a world. It does not make the companion the first native DLL or rerun initialization code in an earlier DLL that already gave up because Luau was disabled. It also does not promise to retrofit Luau extensions into script states that were already created. Install before launching the game.

The automatic activation path uses private functions whose addresses and instructions were verified against the original 4.0.1 release. It checks the loader file SHA-256, loaded executable and unwind sections, function boundaries, call sites, and API state. It calls the loader's own functions with its own objects; it does not write loader instructions or manually alter loader state. An unknown loader binary or an incomplete earlier initialization is refused. See [RUNTIME_NOTES.md](RUNTIME_NOTES.md) for the exact scope and binding provenance.

## Synchronization

The companion scans existing numeric account folders under `%APPDATA%/Dirt Town` and installs into each account's `mods` directory. Original pack files stay in the game's `Mods` directory.

- Detects top-level `format = 2` manifests; skips disabled folders and other mod formats.
- Installs missing native mods and updates copies marked as managed by this companion.
- Adopts an unmanaged copy only when its files already match the pack. Differing unmanaged copies are logged and skipped.
- Uses staged copies and byte-for-byte comparison before replacement. Previous copies and incomplete staging folders remain outside the native mod scan directory.
- Ignores ordinary `.dtpackmanager` files in pack contents and file comparisons; preserves strict ownership checks before replacing differing installed copies. A directory or reparse point with that name is rejected.
- Skips copies carrying recognized Workshop or Keem ownership markers, and preserves installed versions that compare as newer dotted numeric versions.
- Copies flat native-mod files; source subdirectories are skipped.

There is no network updater. Updating the pack files you distribute supplies the new versions to synchronize. The companion does not download from GitHub or delete an installed mod solely because its source folder disappeared. An existing numeric Dirt Town account profile is required; the companion does not create account identities or retry after a profile appears later in the same launch.

## Reload and updates

The menu renderer is found through unique instruction signatures, a decoded call target, and x64 function-boundary checks. This resolver does not use fixed game build numbers or renderer addresses. Address changes can be tolerated while the checked instruction patterns and calling convention remain compatible; larger game changes may need an update. Keem's loader must also support the game build.

The new private Luau activation path is deliberately pinned to the original **loader 4.0.1 binary**, independently of the game resolver. A different loader version requires new validation for this path. If Luau is already enabled and exposed through a compatible public API, no private initializer is needed.

The startup Reload barrier has its own return-layout check. It verifies the native result constructor, caller movement/destruction, and return instructions before creating the same empty native result with action `0x14`. This prevents a same-frame Continue/Host/Join action from getting ahead of synchronization and Reload on the validated builds. An unknown return layout uses the previous idle-only fallback; that fallback does not guarantee Reload before a player starts a world.

If the main-menu hook or activation checks fail, the companion logs the reason. It still attempts the INI update and ordinary native file synchronization where possible, but does not claim current-launch Luau readiness or successful registration. The Reload log confirms submission of the game's action, not acceptance of every vehicle. A generated player action is never overwritten: the startup barrier runs before the renderer generates one, and the fallback waits for an idle result.

## Logs

- `Mods/mediocre_companion_modloader.log`: configuration, activation, synchronization, and hook setup; replaced each launch.
- `Mods/modloader.log`: mirrored messages and any later idle-fallback Reload submission.

Staging diagnostics identify copy/enumeration/directory-creation failures and their captured Windows error codes. Verification and rejected-entry errors identify the affected paths. A scan with staging failures ends with `Synchronization finished with staging failures; see details above`; a reload request does not mean every mod succeeded.

Successful newly enabled activation is logged as:

```text
Extended Luau: loader initialized its Lua API and sandbox hook on this launch.
```

If the service was already active, it reports that no initializer calls were needed. An INI-only message is not proof that Luau activated. For troubleshooting, include the companion log and `modloader.log` from the same launch.

## Build and verification

The complete C implementation, import definitions, stack-probe assembly, tests, loader manifest, and build scripts are included. LLVM `clang` and `lld-link` are required. The DLL imports only Windows system libraries; no separate C runtime DLL or Windows SDK headers are required for this freestanding build.

- Windows: put LLVM's tools on `PATH` and run `build.bat`.
- Linux: put LLVM's tools on `PATH` and run `bash build.sh`.
- Set `MCM_CLANG` and `MCM_LLD_LINK` if the tool commands have different names or locations.

The output is `build/mediocre_companion_modloader.dll`. Run `python3 package.py` after building to create the runtime ZIP, source ZIP, standalone DLL, and checksums in `dist`. Python is needed for packaging and the optional binary-fixture tests, not to run the mod.

The Windows DLL build and focused synchronization regression tests passed. The synchronization tests execute the production functions against deterministic Win32 filesystem shims on a Linux host; they do not execute Windows filesystem APIs or the game. See [BUILD_INFO.md](BUILD_INFO.md) for the exact checks and limitations.

## Source distribution

Complete source accompanies this package in the source ZIP. Published versions are available in [Releases](https://github.com/testfax/mediocre_companion_modloader/releases). No license has been selected for this repository.
