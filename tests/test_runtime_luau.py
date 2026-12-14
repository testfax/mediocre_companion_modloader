"""Native tests of SHA-256 and rejection guards; no Windows/game execution.

Run:
  python3 tests/test_runtime_luau.py --loader /path/to/original/version.dll

The external fixture must be the original Keem 4.0.1 release. It is never modified
or loaded as executable code. Tests compile the same C hashing/validation code
used by the companion into a native temporary shared library.
"""
from pathlib import Path
import argparse
import ctypes
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

PIN = "b5da5abb61960d9dfe9a087bc6b225b9198847c0bb45df249fceb285435c2546"
ROOT = Path(__file__).resolve().parents[1]
OPTIONS = None


def mapped_image(raw):
    pe, = struct.unpack_from("<I", raw, 60)
    count, = struct.unpack_from("<H", raw, pe + 6)
    optional_size, = struct.unpack_from("<H", raw, pe + 20)
    opt = pe + 24
    image_size, headers_size = struct.unpack_from("<II", raw, opt + 56)
    result = bytearray(image_size)
    result[:headers_size] = raw[:headers_size]
    for i in range(count):
        at = opt + optional_size + i * 40
        rva, raw_size, raw_offset = struct.unpack_from("<III", raw, at + 12)
        result[rva:rva + raw_size] = raw[raw_offset:raw_offset + raw_size]
    return result


class RuntimeLuauTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = os.environ.get("CC") or shutil.which("cc") or shutil.which("clang")
        if not compiler:
            raise RuntimeError("A native C compiler is needed for these tests")
        cls.temp = tempfile.TemporaryDirectory(prefix="mcm-runtime-luau-")
        library = Path(cls.temp.name) / "runtime_luau_test.so"
        subprocess.run([compiler, "-std=c11", "-O2", "-DMCM_RUNTIME_TEST", "-shared", "-fPIC",
                        str(ROOT / "runtime_luau.c"), "-o", str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.mcm_test_sha256.argtypes = [ctypes.c_void_p, ctypes.c_ulonglong,
                                          ctypes.c_uint, ctypes.c_void_p]
        cls.lib.mcm_test_sha256.restype = None
        for name in ["mcm_test_validate_file", "mcm_test_validate_image"]:
            fn = getattr(cls.lib, name)
            fn.argtypes = [ctypes.c_void_p, ctypes.c_ulonglong]
            fn.restype = ctypes.c_int
        cls.raw = None
        if OPTIONS.loader:
            cls.raw = OPTIONS.loader.read_bytes()
            if hashlib.sha256(cls.raw).hexdigest() != PIN:
                raise RuntimeError("--loader must point to the exact original Keem 4.0.1 release")
            cls.image = mapped_image(cls.raw)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def digest(self, data, chunk=0):
        source = ctypes.create_string_buffer(data)
        output = (ctypes.c_ubyte * 32)()
        self.lib.mcm_test_sha256(source, len(data), chunk, output)
        return bytes(output).hex()

    def image_ok(self, data):
        buf = ctypes.create_string_buffer(bytes(data))
        return self.lib.mcm_test_validate_image(buf, len(data))

    def file_ok(self, data):
        buf = ctypes.create_string_buffer(bytes(data))
        return self.lib.mcm_test_validate_file(buf, len(data))

    def fixture(self):
        if self.raw is None:
            self.skipTest("pass --loader for the pinned original binary tests")

    def test_sha256_published_vectors(self):
        vectors = [
            (b"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
            (b"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
            (b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
             "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),
            (b"a" * 1000000, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"),
        ]
        for data, expected in vectors:
            with self.subTest(length=len(data)):
                self.assertEqual(self.digest(data), expected)

    def test_sha256_streaming_and_padding_boundaries(self):
        for size in [1, 55, 56, 63, 64, 65, 111, 112, 119, 120, 127, 128, 8191, 8192, 8193, 20000]:
            data = bytes((i * 43 + 17) & 255 for i in range(size))
            expected = hashlib.sha256(data).hexdigest()
            for chunk in [1, 7, 63, 64, 65, 8192]:
                with self.subTest(size=size, chunk=chunk):
                    self.assertEqual(self.digest(data, chunk), expected)

    def test_truncated_input_is_rejected_before_parsing(self):
        for size in [0, 1, 63, 64, 512, 4096, 1413119]:
            self.assertEqual(self.image_ok(bytes(size)), 0)

    def test_original_file_pin(self):
        self.fixture()
        self.assertEqual(self.file_ok(self.raw), 1)
        altered = bytearray(self.raw)
        altered[-1] ^= 1
        self.assertEqual(self.file_ok(altered), 0)
        self.assertEqual(self.file_ok(self.raw[:-1]), 0)
        self.assertEqual(self.file_ok(self.raw + b"\0"), 0)

    def test_original_loaded_image_and_mutable_state(self):
        self.fixture()
        self.assertEqual(self.image_ok(self.image), 1)
        # The initializer is allowed to change its OWN data. Such state must
        # not be confused with immutable instruction/pdata identity.
        state = bytearray(self.image)
        state[0x126448:0x12644B] = b"\1\1\1"
        state[0x13DE58:0x13DE60] = bytes.fromhex("0012345678000000")
        state[0x13F008:0x13F010] = bytes.fromhex("0087654321000000")
        self.assertEqual(self.image_ok(state), 1)

    def test_changed_code_and_unwind_metadata_are_rejected(self):
        self.fixture()
        for at in [0x1000, 0x41620, 0x3B0D0, 0x29110, 0xAD00, 0xB026,
                   0xAEBC, 0x3B11C, 0x608F6, 0x14B000, 0x14B000 + 42371]:
            with self.subTest(rva=hex(at)):
                changed = bytearray(self.image)
                changed[at] ^= 1
                self.assertEqual(self.image_ok(changed), 0)

    def test_corrupt_pe_headers_and_ranges_are_rejected(self):
        self.fixture()
        pe, = struct.unpack_from("<I", self.image, 60)
        opt = pe + 24
        mutations = [
            (0, b"NO"), (60, struct.pack("<I", 0xFFFFFFF0)),
            (pe, b"PX\0\0"), (pe + 4, struct.pack("<H", 0x14C)),
            (pe + 6, struct.pack("<H", 96)), (pe + 20, struct.pack("<H", 0xFFFF)),
            (opt, struct.pack("<H", 0x10B)),
            (opt + 56, struct.pack("<I", 0xFFFFFFFF)),
            (opt + 60, struct.pack("<I", 0xFFFFFFFF)),
            (opt + 136, struct.pack("<I", 0xFFFFFFF0)),
            (opt + 140, struct.pack("<I", 12)),
            (opt + 240 + 12, struct.pack("<I", 0xFFFFFFF0)),
        ]
        for at, value in mutations:
            with self.subTest(offset=hex(at)):
                changed = bytearray(self.image)
                changed[at:at + len(value)] = value
                self.assertEqual(self.image_ok(changed), 0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--loader", type=Path, default=os.environ.get("MCM_ORIGINAL_LOADER"))
    OPTIONS, remainder = parser.parse_known_args()
    if OPTIONS.loader is not None:
        OPTIONS.loader = Path(OPTIONS.loader)
    unittest.main(argv=[sys.argv[0], *remainder])
