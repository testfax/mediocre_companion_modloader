"""Validate the actual menu resolver against supplied game PE files.

Run on a 64-bit Linux host with a C compiler:
  python3 tests/test_menu_resolver.py --game /path/to/dirttown.exe \
      --game /path/to/another-dirttown.exe

Only the companion's pure C byte-matching functions are compiled/executed. Game
files are read as data and never loaded as executable code or modified. Changed
instruction and ambiguity fixtures exist only in private memory. Game binaries
are external fixtures and are not distributed with the source archive.
"""

from pathlib import Path
import argparse
import ctypes
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
OPTIONS = None
KNOWN = {
    "c8569b9d05f75550d7adc4ef868e2826fe792bcf194290c20979ca76e01acf35": {
        "build": "25c710534b58", "call": 0x8EB689, "renderer": 0x1294410,
        "end": 0x1298623,
    },
    "7591b6ba38a780c349a2e4f73e5a85c415ec5369a78e1aa24fbd988fd9fdc481": {
        "build": "3c3449b46d64", "call": 0x8EB689, "renderer": 0x1293D10,
        "end": 0x1297E0E,
    },
}


def u16(data, at):
    return struct.unpack_from("<H", data, at)[0]


def u32(data, at):
    return struct.unpack_from("<I", data, at)[0]


def function_end(source, function):
    end = source.index("{", function) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return end


def extract_checker(source):
    """Compile the real implementation, not a Python reimplementation."""
    start = source.index("static unsigned rd32(")
    end = function_end(source, source.index("static B reload_layout(", start))
    constructor = source.index("static void* native_reload_result(")
    constructor_end = function_end(source, constructor)
    return (
        "typedef int B;\n"
        "_Static_assert(sizeof(unsigned) == 4 && sizeof(void*) == 8, \"ABI\");\n"
        + source[start:end]
        + "\n" + source[constructor:constructor_end]
        + "\nint mcm_test_menu_resolve(const unsigned char *g, unsigned *call, "
        "unsigned *target) { return resolve(g, call, target); }\n"
        "int mcm_test_reload_layout(const unsigned char *g) { unsigned call, target; "
        "if (!resolve(g, &call, &target)) return -1; return reload_layout(g, call, target); }\n"
        "void *mcm_test_reload_result(void *out) { return native_reload_result(out); }\n"
    )


def read_patterns(source):
    patterns = {}
    for name in ("caller", "entry", "button", "action", "result_init_new", "result_init_old", "result_caller"):
        match = re.search(r"static const short " + name + r"\[\]=\{([^}]+)\};", source)
        if not match:
            raise RuntimeError(f"Missing actual resolver pattern: {name}")
        values = [int(item.strip(), 0) for item in match[1].split(",")]
        expression = b"".join(b"." if value < 0 else re.escape(bytes([value]))
                              for value in values)
        patterns[name] = (re.compile(expression, re.DOTALL), len(values))
    return patterns


class Fixture:
    def __init__(self, path, patterns, checker):
        self.path = path
        raw = path.read_bytes()
        self.sha256 = hashlib.sha256(raw).hexdigest()
        self.known = KNOWN.get(self.sha256)
        self.label = self.known["build"] if self.known else path.name
        if len(raw) < 256 or raw[:2] != b"MZ":
            raise RuntimeError(f"Not a PE fixture: {path}")
        pe = u32(raw, 60)
        if pe + 264 > len(raw) or raw[pe:pe + 4] != b"PE\0\0" or u16(raw, pe + 4) != 0x8664:
            raise RuntimeError(f"Not a Windows x64 PE fixture: {path}")
        self.opt = pe + 24
        if u16(raw, self.opt) != 0x20B:
            raise RuntimeError("A PE32+ optional header is required")
        size, headers = struct.unpack_from("<II", raw, self.opt + 56)
        if not 4096 <= size <= 256 * 1024 * 1024 or headers > min(size, len(raw)):
            raise RuntimeError("Invalid or excessive PE image/header size")
        section = self.opt + u16(raw, pe + 20)
        count = u16(raw, pe + 6)
        if not 1 <= count <= 96 or section + count * 40 > headers:
            raise RuntimeError("Invalid PE section table")
        image = bytearray(size)
        image[:headers] = raw[:headers]
        self.text = None
        for index in range(count):
            at = section + index * 40
            virtual_size, rva, raw_size, raw_at = struct.unpack_from("<IIII", raw, at + 8)
            if rva + max(virtual_size, raw_size) > size or raw_at + raw_size > len(raw):
                raise RuntimeError("A PE section falls outside the fixture")
            image[rva:rva + raw_size] = raw[raw_at:raw_at + raw_size]
            if raw[at:at + 8].rstrip(b"\0") == b".text":
                self.text = (rva, rva + virtual_size)
        if self.text is None:
            raise RuntimeError("Fixture has no .text section")
        self.image = bytes(image)
        self.pdata, self.pdata_size = struct.unpack_from("<II", image, self.opt + 136)
        if self.pdata_size % 12 or self.pdata + self.pdata_size > size:
            raise RuntimeError("Invalid exception-directory range")
        ok, self.call, self.renderer = checker(self.image)
        if not ok:
            raise RuntimeError(f"The actual resolver rejected the original fixture: {path}")
        rows = [(at, struct.unpack_from("<III", image, at))
                for at in range(self.pdata, self.pdata + self.pdata_size, 12)]
        matches = [(at, row) for at, row in rows if row[0] == self.renderer]
        if len(matches) != 1:
            raise RuntimeError("Resolved renderer has no unique unwind entry")
        self.unwind_at, row = matches[0]
        self.end = row[1]
        self.locations = {}
        self.patterns = patterns
        for name in ("caller", "entry", "button", "action", "result_caller"):
            low, high = (self.renderer, self.end) if name == "action" else self.text
            hits = self.hits(self.image, name, low, high)
            if len(hits) != 1:
                raise RuntimeError(f"Original fixture has no unique {name} pattern")
            self.locations[name] = hits[0]
        constructors = []
        for name in ("result_init_new", "result_init_old"):
            hits = self.hits(self.image, name, self.renderer, self.end)
            if hits:
                if hits != [self.renderer + 0x16D]:
                    raise RuntimeError(f"Unexpected {name} constructor location")
                constructors.append(name)
                self.locations[name] = hits[0]
        if len(constructors) != 1:
            raise RuntimeError("Fixture must have one known native result constructor")
        self.constructor = constructors[0]
        self.protected = [(at, at + patterns[name][1]) for name, at in self.locations.items()]
        self.protected.extend((self.renderer + at, self.renderer + at + length)
                              for at, length in ((0x68, 3), (0x20F4, 3), (0x2149, 1)))
        print(f"Fixture {self.label}: call RVA 0x{self.call:X} -> renderer RVA "
              f"0x{self.renderer:X}, unwind end 0x{self.end:X}; SHA-256 {self.sha256}", flush=True)

    def hits(self, image, name, low=None, high=None):
        if low is None:
            low, high = self.text
        return [match.start() for match in self.patterns[name][0].finditer(image, low, high)]

    def duplicate(self, name):
        low, high = (self.renderer, self.end) if name == "action" or name.startswith("result_init_") else self.text
        length = self.patterns[name][1]
        original = self.locations[name]
        for at in range(low, high - length, 64):
            if all(at + length <= begin or at >= end for begin, end in self.protected):
                image = bytearray(self.image)
                image[at:at + length] = image[original:original + length]
                hits = self.hits(image, name, low, high)
                if original not in hits or at not in hits or len(hits) < 2:
                    raise RuntimeError("Failed to construct the ambiguity fixture")
                return image
        raise RuntimeError("No non-overlapping location for an ambiguity fixture")


class MenuResolverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = os.environ.get("CC") or shutil.which("cc") or shutil.which("clang")
        if not compiler:
            raise RuntimeError("A native C compiler is required")
        source = (ROOT / "mediocre_companion_modloader.c").read_text()
        cls.temp = tempfile.TemporaryDirectory(prefix="mcm-menu-resolver-")
        cls.addClassCleanup(cls.temp.cleanup)
        directory = Path(cls.temp.name)
        native_source = directory / "menu_resolver.c"
        native_source.write_text(extract_checker(source))
        library = directory / "menu_resolver.so"
        subprocess.run([compiler, "-std=c11", "-O2", "-shared", "-fPIC",
                        str(native_source), "-o", str(library)], check=True)
        cls.library = ctypes.CDLL(str(library))
        cls.function = cls.library.mcm_test_menu_resolve
        cls.function.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_uint)]
        cls.function.restype = ctypes.c_int
        cls.layout_function = cls.library.mcm_test_reload_layout
        cls.layout_function.argtypes = [ctypes.c_void_p]
        cls.layout_function.restype = ctypes.c_int
        cls.result_function = cls.library.mcm_test_reload_result
        cls.result_function.argtypes = [ctypes.c_void_p]
        cls.result_function.restype = ctypes.c_void_p
        cls.fixtures = [Fixture(path, read_patterns(source), cls.checker) for path in OPTIONS.game]

    @classmethod
    def checker(cls, image):
        # Bytes are immutable data. The compiled C function takes a const pointer.
        data = ctypes.c_char_p(bytes(image)) if image is not None else None
        call, target = ctypes.c_uint(0xA5A5A5A5), ctypes.c_uint(0x5A5A5A5A)
        ok = cls.function(data, ctypes.byref(call), ctypes.byref(target))
        return ok, call.value, target.value

    def reject(self, image):
        self.assertEqual(self.checker(image), (0, 0xA5A5A5A5, 0x5A5A5A5A),
                         "Rejected images must not publish a call or target")

    @classmethod
    def layout(cls, image):
        return cls.layout_function(ctypes.c_char_p(bytes(image)))

    def reject_layout(self, fixture, image):
        self.assertEqual(self.checker(image), (1, fixture.call, fixture.renderer),
                         "A changed result layout must retain the base resolver/idle fallback")
        self.assertEqual(self.layout(image), 0)

    def test_original_call_target_and_exact_unwind_boundary(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                self.assertEqual(fixture.image[fixture.call], 0xE8)
                rel32, = struct.unpack_from("<i", fixture.image, fixture.call + 1)
                self.assertEqual(fixture.call + 5 + rel32, fixture.renderer)
                self.assertEqual(fixture.locations["caller"] + 32, fixture.call)
                self.assertEqual(fixture.locations["entry"], fixture.renderer)
                if fixture.known:
                    self.assertIn(fixture.known["build"].encode(), fixture.image)
                    self.assertEqual((fixture.call, fixture.renderer, fixture.end),
                                     tuple(fixture.known[key] for key in ("call", "renderer", "end")))

    def test_preferred_image_base_does_not_pin_addresses(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                image = bytearray(fixture.image)
                struct.pack_into("<Q", image, fixture.opt + 24, 0x710000000000)
                self.assertEqual(self.checker(image), (1, fixture.call, fixture.renderer))

    def test_native_result_layout_on_both_original_fixtures(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                self.assertEqual(fixture.locations["result_caller"], fixture.call + 5)
                self.assertEqual(self.layout(fixture.image), 1)

    def test_changed_and_duplicate_result_constructor_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label, change="missing"):
                image = bytearray(fixture.image)
                image[fixture.locations[fixture.constructor] + 3] ^= 1
                self.reject_layout(fixture, image)
            with self.subTest(build=fixture.label, change="duplicate"):
                self.reject_layout(fixture, fixture.duplicate(fixture.constructor))

    def test_changed_result_caller_sso_and_payload_rejected(self):
        for fixture in self.fixtures:
            for offset in (18, 26, 49):
                with self.subTest(build=fixture.label, caller_offset=offset):
                    image = bytearray(fixture.image)
                    image[fixture.call + 5 + offset] ^= 1
                    self.reject_layout(fixture, image)

    def test_changed_output_register_and_return_contract_rejected(self):
        for fixture in self.fixtures:
            for offset in (0x68, 0x69, 0x6A, 0x20F4, 0x20F5, 0x20F6, 0x2149):
                with self.subTest(build=fixture.label, renderer_offset=hex(offset)):
                    image = bytearray(fixture.image)
                    image[fixture.renderer + offset] ^= 1
                    self.reject_layout(fixture, image)

    def test_native_reload_result_exact_object_and_guard_bytes(self):
        for fill in (0x00, 0xA5, 0xFF):
            with self.subTest(previous_contents=fill):
                guarded = (ctypes.c_ubyte * 96)(*([fill] * 96))
                address = ctypes.addressof(guarded) + 16
                self.assertEqual(self.result_function(address), address)
                expected = bytearray(64)
                struct.pack_into("<I", expected, 0, 0x14)
                struct.pack_into("<Q", expected, 0x18, address + 0x28)
                self.assertEqual(bytes(guarded[16:80]), bytes(expected))
                self.assertEqual(bytes(guarded[:16]), bytes([fill]) * 16)
                self.assertEqual(bytes(guarded[80:]), bytes([fill]) * 16)
        self.assertIsNone(self.result_function(None))

    def test_changed_caller_instruction_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                image = bytearray(fixture.image)
                image[fixture.locations["caller"]] ^= 1
                self.reject(image)

    def test_changed_relative_call_target_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                image = bytearray(fixture.image)
                struct.pack_into("<i", image, fixture.call + 1, fixture.renderer + 1 - fixture.call - 5)
                self.reject(image)

    def test_ambiguous_patterns_rejected(self):
        for fixture in self.fixtures:
            for name in ("caller", "entry", "button", "action"):
                with self.subTest(build=fixture.label, pattern=name):
                    self.reject(fixture.duplicate(name))

    def test_changed_native_reload_action_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                image = bytearray(fixture.image)
                image[fixture.locations["action"] + 4] = 0x15
                self.reject(image)

    def test_inconsistent_button_stack_offsets_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label):
                image = bytearray(fixture.image)
                at = fixture.locations["button"]
                image[at + 22] = (image[at + 8] + 25) & 255
                self.assertEqual(fixture.hits(image, "button"), [at])
                self.reject(image)

    def test_missing_or_duplicate_unwind_entry_rejected(self):
        for fixture in self.fixtures:
            with self.subTest(build=fixture.label, change="missing"):
                image = bytearray(fixture.image)
                struct.pack_into("<I", image, fixture.unwind_at, fixture.renderer + 1)
                self.reject(image)
            with self.subTest(build=fixture.label, change="duplicate"):
                image = bytearray(fixture.image)
                other = fixture.pdata if fixture.pdata != fixture.unwind_at else fixture.pdata + 12
                image[other:other + 12] = image[fixture.unwind_at:fixture.unwind_at + 12]
                self.reject(image)

    def test_invalid_renderer_end_rejected(self):
        for fixture in self.fixtures:
            for end in (fixture.renderer, fixture.text[1] + 1):
                with self.subTest(build=fixture.label, end=hex(end)):
                    image = bytearray(fixture.image)
                    struct.pack_into("<I", image, fixture.unwind_at + 4, end)
                    self.reject(image)

    def test_null_image_rejected(self):
        self.reject(None)

    def test_fixture_files_remain_byte_identical(self):
        for fixture in self.fixtures:
            self.assertEqual(hashlib.sha256(fixture.path.read_bytes()).hexdigest(), fixture.sha256)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--game", type=Path, action="append", required=True)
    OPTIONS, remainder = parser.parse_known_args()
    unittest.main(argv=[sys.argv[0], *remainder])
