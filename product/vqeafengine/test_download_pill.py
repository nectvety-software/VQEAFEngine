"""Host tests for the floating download pill (`qeaf_download_pill.h`).

The library is an overlay layer with four jobs: paint a pill, hold the
shape/content of the queue, throttle progress repaints, and route touches.
The probe checks all four: byte/ETA formatting, eased progress with a 16 ms
cadence, expand/cancel/swipe, auto-hide to the next job, indeterminate jobs,
and the mock framebuffer call count.

The header is compiled freestanding for both shipped targets with -Werror,
because it ships inside a `.vqe` package.
"""
from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API = REPO / "framework" / "application_api"
HEADER = API / "qeaf_download_pill.h"
PROBE = Path(__file__).resolve().parent / "download_pill_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "bytes 512 B 1.5 KB 2.5 MB",
    "update target=64 eta=6000",
    "tick first=1 early=0 later=1 progress=28 percent=10",
    "expand=1",
    "cancel state=cancelled",
    "autohide active=1 visible=1",
    "indeterminate=1",
    "draw 80,40 560x72 fills=4 texts=4",
    "draw-expanded h=132 fills=5 texts=6",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_download_pill_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class DownloadPillSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_DOWNLOAD_PILL_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_dp_draw", "qeaf_dp_tick", "qeaf_dp_touch_down",
                     "qeaf_dp_touch_up", "qeaf_dp_update_job"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)


class DownloadPillProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="download-pill-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [self.zig, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE), "-o", str(exe)]
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  errors="replace", timeout=180)
            self.assertEqual(proc.returncode, 0, proc.stderr or proc.stdout)
            run = subprocess.run([str(exe)], capture_output=True, text=True,
                                 errors="replace", timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            for expected in EXPECTED_LINES:
                self.assertIn(expected, lines)
            self.assertEqual(lines[-1], "ALL PASS")

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_download_pill.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_dp_pill_t p;\n'
                        '    qeaf_dp_init(&p, 0, 0, 100, 1);\n'
                        '    return (int)p.active;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="download-pill-fs-") as tmpname:
            tmp = Path(tmpname)
            probe = tmp / "probe.c"
            probe.write_text(probe_source, encoding="utf-8")
            for target, extra in (("x86_64-linux-gnu", []),
                                  ("aarch64-linux-musl", ["-mstrict-align"])):
                with self.subTest(target=target):
                    obj = tmp / (target + ".o")
                    proc = subprocess.run(
                        [self.zig, "cc", "-target", target, "-fPIC",
                         "-ffreestanding", "-fno-stack-protector",
                         "-fno-jump-tables", "-O2", "-std=c11", "-Wall",
                         "-Wextra", "-Werror"] + extra +
                        ["-I", str(API), "-c", str(probe), "-o", str(obj)],
                        capture_output=True, text=True, errors="replace",
                        timeout=180)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
