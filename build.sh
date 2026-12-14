#!/usr/bin/env bash
set -euo pipefail

# LLVM clang and lld-link are required. Optional overrides may be absolute paths.
mcm_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
mcm_build="$mcm_root/build"
mcm_clang="${MCM_CLANG:-clang}"
mcm_link="${MCM_LLD_LINK:-lld-link}"
mkdir -p "$mcm_build"

"$mcm_link" /lib /machine:x64 "/def:$mcm_root/k.def" "/out:$mcm_build/kernel32.lib"
"$mcm_link" /lib /machine:x64 "/def:$mcm_root/ntdll.def" "/out:$mcm_build/ntdll.lib"
for mcm_source in mediocre_companion_modloader ini_enable runtime_luau; do
  "$mcm_clang" --target=x86_64-pc-windows-msvc -std=c11 -O2 \
    -ffreestanding -fno-builtin -fno-stack-protector -funwind-tables \
    -c "$mcm_root/$mcm_source.c" -o "$mcm_build/$mcm_source.obj"
done
"$mcm_clang" --target=x86_64-pc-windows-msvc \
  -c "$mcm_root/chkstk.s" -o "$mcm_build/chkstk.obj"
"$mcm_link" /dll /entry:DllMain /nodefaultlib /machine:x64 /timestamp:0 \
  "/out:$mcm_build/mediocre_companion_modloader.dll" \
  "$mcm_build/mediocre_companion_modloader.obj" "$mcm_build/chkstk.obj" \
  "$mcm_build/ini_enable.obj" "$mcm_build/runtime_luau.obj" \
  "$mcm_build/kernel32.lib" "$mcm_build/ntdll.lib"

printf '%s\n' "Built: $mcm_build/mediocre_companion_modloader.dll"
