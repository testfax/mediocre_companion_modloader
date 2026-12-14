@echo off
setlocal
cd /d "%~dp0"
if not defined MCM_CLANG set "MCM_CLANG=clang"
if not defined MCM_LLD_LINK set "MCM_LLD_LINK=lld-link"
if not exist build mkdir build
if errorlevel 1 exit /b 1

"%MCM_LLD_LINK%" /lib /machine:x64 /def:k.def /out:build\kernel32.lib
if errorlevel 1 exit /b 1
"%MCM_LLD_LINK%" /lib /machine:x64 /def:ntdll.def /out:build\ntdll.lib
if errorlevel 1 exit /b 1
"%MCM_CLANG%" --target=x86_64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -funwind-tables -c mediocre_companion_modloader.c -o build\mediocre_companion_modloader.obj
if errorlevel 1 exit /b 1
"%MCM_CLANG%" --target=x86_64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -funwind-tables -c ini_enable.c -o build\ini_enable.obj
if errorlevel 1 exit /b 1
"%MCM_CLANG%" --target=x86_64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -funwind-tables -c runtime_luau.c -o build\runtime_luau.obj
if errorlevel 1 exit /b 1
"%MCM_CLANG%" --target=x86_64-pc-windows-msvc -c chkstk.s -o build\chkstk.obj
if errorlevel 1 exit /b 1
"%MCM_LLD_LINK%" /dll /entry:DllMain /nodefaultlib /machine:x64 /timestamp:0 /out:build\mediocre_companion_modloader.dll build\mediocre_companion_modloader.obj build\ini_enable.obj build\runtime_luau.obj build\chkstk.obj build\kernel32.lib build\ntdll.lib
if errorlevel 1 exit /b 1

echo Built: build\mediocre_companion_modloader.dll
endlocal
