# Mediocre Companion Modloader v0.1.2

Public release by **Medi0cr3** for Windows x64 and Keem's Dirt Town Mod Loader 4.0.1.

## Download and install

Download **`mediocre_companion_modloader-0.1.2.zip`** and extract it beside `dirttown.exe`. This adds `Mods/mediocre_companion_modloader/` with the DLL and manifest. Keep the existing vehicle folders in your pack's `Mods` directory.

Remove an earlier `dirttownmodpackmanager` or `mediocres_companion_modloader` folder if present to avoid loading two copies.

## Included

- Automatic installation of missing local format 2 mods into existing Dirt Town account mod folders.
- Updates to copies managed by this companion, with staged copies and byte-for-byte verification.
- Native Reload action requested from an idle menu after synchronization, including already-current copies.
- Runtime instruction-signature and function-boundary validation in place of fixed reload addresses.
- Corrected `mediocre_companion_modloader` folder, DLL, source and log names.
- Version `0.1.2` throughout, with the earlier development labels removed.
- Complete source and reproducible LLVM build scripts.

## Compatibility

Game updates that preserve the validated patterns can be detected without a fixed build number. Keem's loader still needs to support the game build. If validation fails, automatic reload is skipped and the reason is logged; file synchronization remains available. Differing unmanaged installations and recognized Workshop/Keem-managed copies are skipped.

This publication retains the existing 0.1.2 functionality. The DLL was rebuilt and the packaged files checked; live in-game reload behavior was not revalidated during release preparation.

## Assets

- `mediocre_companion_modloader-0.1.2.zip` — ready-to-extract mod.
- `mediocre_companion_modloader.dll` — compiled Windows x64 DLL.
- `mediocre_companion_modloader-0.1.2-source.zip` — complete source, manifest, documentation and build scripts.
- `SHA256SUMS.txt` — hashes for the downloadable assets.
