# Build information for v0.1.3

## Toolchain

- Compiler: Clang 23.1.7, LLVM commit `6532c21545b74e8dbc62183785d397da73e2442e`.
- Distribution: LLVM-MinGW `20261202-ucrt-ubuntu-22.04-x86_64`.
- Target: `x86_64-pc-windows-msvc`, freestanding C11.
- Linker: the matching `lld-link` from that distribution.
- Recipe: `build.sh`; equivalent Windows commands are in `build.bat`.
- Packaging: `python3 package.py`.
- Imported system libraries: `KERNEL32.dll`, `ntdll.dll` (the Windows structured-exception handler).
- No separately installed CRT is required.
- Linker timestamp and ZIP timestamps are fixed for repeatability with the same toolchain.
- Unwind tables are enabled for all C translation units, including helpers called inside structured exception handlers.

The source is based on companion v0.1.2, commit `5c3cccd2c032bec4e217d11f62a80f1b590f63e4`. Version 0.1.3 adds INI configuration and guarded normal calls into the original loader, and moves startup synchronization onto the main-menu thread. Existing synchronization rules, ownership stamp, base menu signatures, and idle-action fallback remain in place. A separate validated native return contract permits a one-invocation startup Reload before menu input.

## Checks performed

- Windows x64 compilation and successful freestanding link.
- PE architecture and system-library import inspection.
- 81 configuration-transform assertions passed on the native C test host, including missing/disabled/enabled values, duplicate effective keys, comments, encodings, line endings, and rejection boundaries.
- Seven runtime-validation test groups passed with the actual original loader as a read-only fixture. These cover published SHA-256 vectors, incremental and padding cases, file identity, mapped executable/unwind data, original private bindings, corrupt or truncated input rejection, and legitimate mutable-state changes.
- Sixteen menu/return-layout test methods passed against both supplied game builds (`25c710534b58` and `3c3449b46d64`). These compile the actual C resolver, layout checks, and native result constructor, covering altered and ambiguous signatures, relative calls, unwind bounds, caller and constructor contracts, guarded output memory, and idle fallback when only the extra layout checks fail. Game files were read as data and remained unchanged.
- Runtime ZIP integrity and exact two-file installation layout, source completeness, version agreement, and generated checksums were checked during packaging.
- The delivered source archive was extracted into a fresh directory and rebuilt with the recorded toolchain. Its DLL matched the runtime ZIP's DLL byte for byte.

The original loader fixture is not redistributed. Its SHA-256 is:

```text
b5da5abb61960d9dfe9a087bc6b225b9198847c0bb45df249fceb285435c2546
```

## Run the focused tests

On a host with a native C compiler and Python 3, from the source directory:

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror ini_enable.c tests/test_ini_enable.c -o /tmp/mcm-ini-tests
/tmp/mcm-ini-tests
python3 tests/test_runtime_luau.py --loader /path/to/original/version.dll -v
python3 tests/test_menu_resolver.py --game /path/to/dirttown.exe -v
```

The binary-fixture tests read and map bytes for validation; they do not execute the Windows DLL or game. Omitting `--loader` runs only the hashing tests and skips the original-image tests. Repeat `--game` to check multiple game fixtures. `tests/test_ini_enable.c` also contains Windows filesystem integration tests for a Windows build environment; those branches were not executed here.

## Validation limits

No Windows executable, loader private initializer, or Dirt Town session was executed in the preparation environment. A local Wine smoke test was blocked by the environment's IPC permissions before any test executable ran. Static binary checks and native-host tests do not establish that the same-launch activation succeeds in gameplay.

The intended first-launch success condition is the companion log confirming the initialized Lua API and sandbox hook, followed by native Reload submission in `Mods/modloader.log` and successful vehicle behavior in game. The code does not label an INI update alone as successful runtime activation.

No original `version.dll` file was modified or included in the package.
