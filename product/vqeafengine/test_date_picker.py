"""Host tests for the Select-date component (`qeaf_date_picker.h`).

The component is a calendar dialog: date maths (leap years, month length,
weekday, month clamping), a derived layout, a 6x7 grid, hit-testing,
press/release actions (day, prev/next, month dropdown, edit, cancel, ok) and
painting with the outline Inter font from qeaf_fonts.h.

The probe pins those values and draws against a mock ABI table. The header is
also compiled freestanding for both shipped targets with -Werror.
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
HEADER = API / "qeaf_date_picker.h"
PROBE = Path(__file__).resolve().parent / "date_picker_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "date leap=1/0/1/0",
    "days feb=29/28",
    "weekday 2026-08-17=1 2025-08-01=5 2000-01-01=6",
    "add 2025-01-31 +1=228 +1=328 -2=128",
    "short Mon, Aug 17 month August 2026",
    "grid offset=5 first=1 last=31 at35",
    "layout pad=30 cell=87x72 title=50",
    "cell21 97,684",
    "hit day=17 prev=2 next=3 drop=4 edit=5",
    "touch day=1 selected=2025-8-17",
    "touch prev=2 shown=2025-7-17",
    "dropdown=4 expanded=1",
    "month=8 shown=3 expanded=0",
    "cancel=6 ok=7",
    "draw fills=",
    "draw-menu fills=",
    "themes soft=8AD3 light=D73D",
    "parse 1/1/1 bad=0 iso=2026-08-17",
    "ime begin=7 editing=1 text=2025-08-17",
    "ime poll=0/1 selected=2026-1-5 editing=0",
    "ime pencil action=5 editing=1",
    "local date text=2026-03-09 commit=1 selected=2026-3-9",
    "local invalid=-2",
    "local cancel=-1 editing=0",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_date_picker_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class DatePickerSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_DATE_PICKER_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_date_weekday", "qeaf_cal_day_at", "qeaf_cal_hit_test",
                     "qeaf_cal_touch", "qeaf_cal_draw"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_uses_outline_font_not_pixel_text(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn('#include "qeaf_fonts.h"', text)
        self.assertIn("qeaf_fonts_draw_text(", text)
        self.assertNotIn("draw_text_ex", text)
        self.assertIn("QEAF_FONTS_FAMILY_INTER", text)

    def test_two_themes_match_the_reference(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("qeaf_cal_theme_soft", text)
        self.assertIn("qeaf_cal_theme_light", text)


class DatePickerProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="date-picker-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [self.zig, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE), "-o", str(exe)]
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  errors="replace", timeout=600)
            self.assertEqual(proc.returncode, 0, proc.stderr or proc.stdout)
            run = subprocess.run([str(exe)], capture_output=True, text=True,
                                 errors="replace", timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            for expected in EXPECTED_LINES:
                self.assertTrue(any(line.startswith(expected) for line in lines),
                                "%r missing from:\n%s" % (expected, run.stdout))
            self.assertEqual(lines[-1], "ALL PASS")

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_date_picker.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_date_picker_t p;\n'
                        '    qeaf_cal_init(&p, 0, 0, 320, 460, qeaf_date_make(2026, 8, 17),\n'
                        '                 qeaf_date_make(2026, 12, 20), qeaf_cal_theme_light());\n'
                        '    return (int)qeaf_cal_day_at(&p, 0);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="date-picker-fs-") as tmpname:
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
                        timeout=600)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
