# Mediocre Companion Modloader v0.1.3

Release by **Medi0cr3** for Windows x64 and the original Keem's Dirt Town Mod Loader 4.0.1.

## Changes

- Enable the effective `extended luau` setting in the game's `mod_configs/mod_loader.ini`, preserving unrelated configuration. Leave an already enabled setting unchanged.
- Add a guarded activation path that calls the original loader's existing settings reader and Luau initializer during the same launch. It verifies the Lua API and sandbox hook afterward.
- Run activation on the main-menu thread before native pack synchronization. No private calls or filesystem work are added to `DllMain`.
- Request the standard tick/frame hooks in the companion manifest and check their availability.
- Retain managed native-mod updates, existing ownership markers, and signature-based game menu discovery. Add a separately validated startup Reload result before menu input, with the previous idle-only path retained when its return-layout checks fail.
- Keep the runtime package to the companion DLL and manifest. No `version.dll`, launcher, replacement INI, or other mod binary is included.

## Install

With Dirt Town closed, extract the runtime ZIP beside `dirttown.exe`, replacing **both the DLL and manifest** under `Mods/mediocre_companion_modloader`. The manifest now requests the required tick/frame hooks; replacing the DLL alone is not a complete upgrade. Start the game normally and allow the main menu to appear before entering a world.

## Scope

Keem's startup discovery and native DLL loading precede this companion. The new path addresses current-launch Luau activation before the companion's native pack work; it cannot retroactively change an earlier native DLL's initialization. It is not a live upgrade for script VMs that are already running.

Private initializer calls require the exact verified original 4.0.1 loader file and loaded code. Unknown versions and partial previous initialization are refused. No loader file, loader instructions, or loader data are patched; ordinary calls let the loader initialize its own state.

The existing game menu resolver remains based on validated patterns rather than a fixed build number. This does not guarantee compatibility with every future game or loader release.

## Verification

Compilation, configuration-transform tests, exact-original loader identity tests, and archive validation are recorded in `BUILD_INFO.md`. No actual game session or private initialization call was run in the preparation environment. The success log to look for after newly enabling Luau is:

```text
Extended Luau: loader initialized its Lua API and sandbox hook on this launch.
```

## Files

- `mediocre_companion_modloader-0.1.3.zip` — ready-to-extract companion.
- `mediocre_companion_modloader.dll` — compiled Windows x64 DLL.
- `mediocre_companion_modloader-0.1.3-source.zip` — complete source, tests, manifest, notes, and build scripts.
- `SHA256SUMS.txt` — hashes of these package assets.
