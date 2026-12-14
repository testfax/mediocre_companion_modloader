# Build information for v0.1.2

- Compiler: Clang 23.1.7, LLVM commit `6532c21545b74e8dbc62183785d397da73e2442e`.
- Distribution: LLVM-MinGW `20261202-ucrt-ubuntu-22.04-x86_64`.
- Target: `x86_64-pc-windows-msvc`.
- Linker: the matching `lld-link` from that distribution.
- Build recipe: `build.sh`; equivalent Windows commands are in `build.bat`.
- Packaging recipe: `python3 package.py`.
- Runtime dependency imported by the DLL: `KERNEL32.dll`.
- The linker uses `/timestamp:0`; ZIP entries use a fixed timestamp.

The C implementation matches the corrected-name 0.1.2 source supplied for this release, apart from removing the `-test` startup label and `(test mode)` setup label. The loader manifest version is `0.1.2`. Native-mod ownership records and the reload resolver are unchanged.

Release preparation verified successful Windows x64 compilation, PE headers and imports, source-change scope, manifest version, archive contents, and checksum generation. It did not run Dirt Town or verify live vehicle registration.
