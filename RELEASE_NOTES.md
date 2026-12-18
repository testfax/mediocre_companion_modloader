# Mediocre Companion Modloader v0.1.4

Prepared by **Medi0cr3** for Windows x64.

## Fix

Version 0.1.3 treated its own `.dtpackmanager` ownership file as forbidden when it appeared in a source mod folder. This aborted staging and prevented otherwise identical copies from being recognized as current. The affected pack folders were dragline, maz_haulers, scraper_627f, scraper_657, and strip_miner.

Version 0.1.4 ignores an ordinary `.dtpackmanager` file during source copying and both comparison passes. It creates and verifies a fresh marker after the actual mod files pass staging. Pack creators and players do not need to remove source markers manually.

Directories or reparse points named `.dtpackmanager` remain rejected. Differing unmanaged destinations, recognized Workshop/Keem ownership, and newer installed versions retain the existing protections. A marker in the source never grants permission to overwrite an unrelated installed copy.

## Diagnostics

- Copy, enumeration, and staging-directory failures identify the operation, path, and immediately captured Windows error code.
- Verification and rejected-entry failures identify the affected paths.
- A scan with staging failures now reports `Synchronization finished with staging failures; see details above`.

## Install

With Dirt Town closed, extract `mediocre_companion_modloader-0.1.4.zip` into the game installation folder containing `dirttown.exe`. Replace both files in `Mods/mediocre_companion_modloader`: the companion DLL and `mod.toml`.

Do not extract this companion into the account-profile mods folder under AppData. Keep the vehicle folders in the pack's game-side `Mods` directory and start normally. The existing same-launch synchronization and native Reload flow remains in place. Existing ownership markers and old staging folders require no manual cleanup for this fix.

The install ZIP contains only the companion DLL and manifest. It does not contain or modify `version.dll`, another mod DLL, a launcher, or a replacement INI. Extended Luau configuration, guarded activation, and the game signature resolver are unchanged from 0.1.3. An unrecognized loader still disables private initialization; an already-active public Lua API can still be used.

## Validation

- Windows x64 DLL compiled and linked successfully; imports remain Windows system libraries only.
- Twenty focused synchronization tests passed, including reproduction of the old marker failure and successful installation with the fixed source.
- Tests cover fresh installation, managed updates, repeat current scans, case-insensitive markers, fresh ownership creation, unmanaged/protected/newer destinations, invalid marker types, multi-chunk payload comparison, and a copy failure that preserves the existing installation and logs error 5.
- Source archive rebuild and exact runtime archive contents were verified.

The filesystem regression tests execute production C functions against deterministic Win32 shims on Linux. They are not an actual Windows filesystem or Dirt Town gameplay test. See `BUILD_INFO.md` for the reproduction commands and limits.

## Files

- `mediocre_companion_modloader-0.1.4.zip` — install package.
- `mediocre_companion_modloader-0.1.4-source.zip` — complete source, tests, manifest, notes, and build scripts.
- `mediocre_companion_modloader.dll` — standalone compiled DLL.
- `SHA256SUMS.txt` — generated package hashes.
