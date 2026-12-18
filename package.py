#!/usr/bin/env python3
"""Package an already-built DLL, the loader manifest, and the complete source."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


ROOT = Path(__file__).resolve().parent
NAME = "mediocre_companion_modloader"
SOURCE_FILES = (
    ".gitignore",
    "README.md",
    "RELEASE_NOTES.md",
    "BUILD_INFO.md",
    "RUNTIME_NOTES.md",
    "build.sh",
    "build.bat",
    "package.py",
    "mediocre_companion_modloader.c",
    "ini_enable.c",
    "ini_enable.h",
    "runtime_luau.c",
    "runtime_luau.h",
    "chkstk.s",
    "k.def",
    "ntdll.def",
    "mod.toml",
    "tests/test_ini_enable.c",
    "tests/test_runtime_luau.py",
    "tests/test_menu_resolver.py",
    "tests/test_sync.py",
    "tests/sync_win32_harness.c",
)


def archive(path, files):
    with ZipFile(path, "w", compression=ZIP_DEFLATED, compresslevel=9) as out:
        for name, source in sorted(files):
            info = ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.compress_type = ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            out.writestr(info, source.read_bytes(), compresslevel=9)
    with ZipFile(path) as check:
        bad = check.testzip()
        if bad:
            raise RuntimeError(f"Archive integrity check failed: {bad}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    output = args.output.resolve()
    manifest = ROOT / "mod.toml"
    match = re.search(r'^version\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+)"\s*$',
                      manifest.read_text(), re.MULTILINE)
    if not match:
        raise RuntimeError("mod.toml must contain a full-release numeric version")
    version = match.group(1)
    dll = ROOT / "build" / f"{NAME}.dll"
    if not dll.is_file():
        raise RuntimeError("Build the DLL first using build.sh or build.bat")
    output.mkdir(parents=True, exist_ok=True)
    runtime_zip = output / f"{NAME}-{version}.zip"
    source_zip = output / f"{NAME}-{version}-source.zip"
    dll_asset = output / dll.name
    archive(runtime_zip, (
        (f"Mods/{NAME}/mod.toml", manifest),
        (f"Mods/{NAME}/{NAME}.dll", dll),
    ))
    archive(source_zip, [(name, ROOT / name) for name in SOURCE_FILES])
    shutil.copyfile(dll, dll_asset)
    assets = sorted((runtime_zip, source_zip, dll_asset))
    checksums = "".join(
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n"
        for path in assets
    )
    # The source archive omits this generated receipt to avoid a circular hash.
    (output / "SHA256SUMS.txt").write_text(checksums, encoding="utf-8")
    (ROOT / "SHA256SUMS.txt").write_text(checksums, encoding="utf-8")
    for path in assets:
        print(f"{path} ({path.stat().st_size} bytes)")
    print(output / "SHA256SUMS.txt")


if __name__ == "__main__":
    main()
