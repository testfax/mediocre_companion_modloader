# Build information for v0.1.4

## Baseline and scope

The baseline is the complete released v0.1.3 source at commit `b8fb38d5de1b73f5ef52c712808a4211688a8ee4`. All 21 baseline repository files were verified against their Git blob hashes before editing.

Version 0.1.4 changes ordinary `.dtpackmanager` source-file handling, staging diagnostics, the staging-failure completion message, version labels, and the related tests/documentation. The original ownership stamp and installed-copy validation are retained. `ini_enable.c`, `ini_enable.h`, `runtime_luau.c`, `runtime_luau.h`, the menu resolver/hook, import definitions, stack probe, and build commands are unchanged.

## Toolchain

- Compiler: Clang 23.1.7, LLVM commit `6532c21545b74e8dbc62183785d397da73e2442e`.
- Distribution: LLVM-MinGW `20261202-ucrt-ubuntu-22.04-x86_64`.
- Target: `x86_64-pc-windows-msvc`, freestanding C11.
- Linker: the matching `lld-link` from that distribution.
- Recipe: `build.sh`; equivalent Windows commands are in `build.bat`.
- Packaging: `python3 package.py`.
- Imported system libraries: `KERNEL32.dll` and `ntdll.dll`.
- No separately installed C runtime is required.
- Linker and ZIP timestamps are fixed for repeatability with the same toolchain.
- Unwind tables remain enabled for all C translation units.

## Checks for this build

- Successful Windows x64 compilation, freestanding link, and PE architecture/import inspection.
- Independent static review of the source-marker fix, destination protections, last-error capture, and synchronization control flow.
- Twenty focused synchronization tests passed. Nineteen cases use the fixed production C and one baseline test executes both the unmarked control and the original marked-source failure against released v0.1.3.
- Fresh installs and managed updates create the companion's own fresh ownership marker; source marker bytes are never copied. Repeat scans do not reinstall unchanged payloads.
- Tests verify case-insensitive exact-name matching, source and destination marker type rejection, protected/unmanaged/newer destination preservation, comparisons spanning multiple 64 KiB chunks, and an injected copy failure that retains the installed copy.
- The copy-failure test deliberately changes the thread's simulated last-error value during logging/cleanup and confirms that the original Windows error 5 is still reported with the failing filename.
- Runtime ZIP integrity, exact two-file layout, source completeness, manifest/DLL version labels, and generated checksums were verified.
- The source ZIP was extracted into a fresh directory and rebuilt with the recorded toolchain. The resulting DLL matched the install ZIP's DLL byte for byte.

## Reproduce the synchronization regression

From the source directory on a Linux host with Python 3 and GCC or Clang:

```sh
python3 tests/test_sync.py
```

This executes 19 fixed-code scenarios and skips only the optional baseline comparison. To demonstrate the old failure as well:

```sh
python3 tests/test_sync.py --baseline /path/to/v0.1.3/mediocre_companion_modloader.c
```

The baseline directory must also contain the headers from its original source archive. The harness includes the selected production C file unchanged and discards unused Windows/game entry points at link time. Its deterministic in-memory Win32 filesystem shims exercise production logic without reading or modifying any player installation.

## Existing tests retained

The previous configuration, loader-identity, and menu-resolver tests remain in the source package. They were not rerun for this file-synchronization-only change; their production implementations are unchanged from v0.1.3. The original v0.1.3 validation results were 81 configuration-transform assertions, seven loader-validation groups, and sixteen menu/layout methods against its supplied game fixtures. Those historical results are not a claim of testing a new game or loader build.

## Validation limits

No actual Windows filesystem API, private loader initializer, or Dirt Town gameplay session was executed for this build. The new regression suite verifies synchronization logic under its explicit filesystem model; it does not simulate every Windows permission, sharing, antivirus, or network-filesystem behavior.

The existing private Luau activation path remains pinned to the original verified Keem 4.0.1 loader. An already-active compatible public Lua API does not need those private calls. The game resolver remains signature-based. This update makes no additional compatibility claim for future game or loader changes.

No original `version.dll` was modified or included.
