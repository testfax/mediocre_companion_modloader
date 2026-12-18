#!/usr/bin/env python3
"""Run production synchronization functions with deterministic Win32 shims.

Requires GCC or Clang on Linux. No Windows binaries, game files, network access,
or writes outside a temporary build directory are needed. The companion C file
is included unchanged; unused Windows/game entry points are discarded at link.
The shims model the relevant filesystem results and deliberate errors, not the
full Windows filesystem or actual game integration.

    python3 tests/test_sync.py
    python3 tests/test_sync.py --baseline /path/to/v0.1.3/mediocre_companion_modloader.c

The optional baseline proves the original marked-source installation fails,
while the same unmarked-source test works with the same harness.
"""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / "mediocre_companion_modloader.c"
BASELINE = None
CASES = (
    "source_marker_absent",
    "source_marker_present",
    "source_marker_case_insensitive",
    "managed_update",
    "unmanaged_conflict",
    "identical_unmanaged_adoption",
    "source_workshop_marker",
    "source_hidden_workshop_marker",
    "source_keem_marker",
    "destination_workshop_marker",
    "destination_keem_marker",
    "source_marker_directory",
    "source_marker_reparse",
    "destination_marker_directory",
    "destination_marker_reparse",
    "marker_name_exact",
    "copy_failure_preserves_destination",
    "comparison_across_chunks",
    "newer_destination_preserved",
)


def compile_harness(source, output):
    command = shlex.split(os.environ.get("CC", "cc")) + [
        "-std=c11", "-O1", "-fshort-wchar", "-ffunction-sections", "-fdata-sections",
        "-Wl,--gc-sections",
        f'-DMCM_PRODUCTION_SOURCE="{source.resolve().as_posix()}"',
        str(HERE / "sync_win32_harness.c"), "-o", str(output),
    ]
    subprocess.run(command, check=True, capture_output=True, text=True)


class SynchronizationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="mcm-sync-tests-")
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.binary = Path(cls.temporary.name) / "sync-tests"
        try:
            compile_harness(SOURCE, cls.binary)
            if BASELINE:
                cls.baseline_binary = Path(cls.temporary.name) / "sync-baseline"
                compile_harness(BASELINE, cls.baseline_binary)
        except subprocess.CalledProcessError as exc:
            raise RuntimeError(f"Harness compilation failed:\n{exc.stderr}") from exc

    def run_case(self, name, binary=None):
        return subprocess.run([str(binary or self.binary), name],
                              capture_output=True, text=True, timeout=10)

    def test_baseline_reproduces_source_marker_failure(self):
        if BASELINE is None:
            self.skipTest("pass --baseline to compare the released v0.1.3 source")
        control = self.run_case("source_marker_absent", self.baseline_binary)
        self.assertEqual(control.returncode, 0, control.stdout + control.stderr)
        regression = self.run_case("source_marker_present", self.baseline_binary)
        self.assertEqual(regression.returncode, 1, regression.stdout + regression.stderr)
        self.assertIn("source marker prevented installation", regression.stderr)
        self.assertIn("staging failed", regression.stderr)


def add_case(case):
    def test(self):
        result = self.run_case(case)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(f"PASS: {case}", result.stdout)
    test.__name__ = "test_" + case
    setattr(SynchronizationTests, test.__name__, test)


for CASE in CASES:
    add_case(CASE)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--baseline", type=Path)
    args, remaining = parser.parse_known_args()
    SOURCE = args.source
    BASELINE = args.baseline
    unittest.main(argv=[__file__] + remaining, verbosity=2)
