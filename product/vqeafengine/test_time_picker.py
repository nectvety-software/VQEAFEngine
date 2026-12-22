"""Host tests for the Select-time component (`qeaf_time_picker.h`).

Covers time normalisation and 12-hour conversion, circle-point maths, the
derived layout, hit-testing (boxes, AM/PM, keyboard, dial number), touch
actions (mode switch, dial minute, AM/PM, keyboard toggle, wheel drag) and
painting both presentations against a mock ABI table.

The header is compiled freestanding for both shipped targets with -Werror.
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
HEADER = API / "qeaf_time_picker.h"
PROBE = Path(__file__).resolve().parent / "time_picker_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "time 25:70=2:10 -1:0=23:0",
    "hour12 0=12 7=7 12=12 23=11",
    "unit 0=0,-100 15=100,0 30=0,100 45=-100,0",
    "layout pad=30 field=122x122 hour=210 ampm=542/124 dial=360,577 "
    "r=168 nr=137 footer=943 wheel=297/288/96",
    "hit hour=1 minute=2 am=3 pm=4 keyboard=6 dial7=5/7",
    "touch minute mode=2",
    "touch dial minute=5",
    "touch pm hour=19 am hour=7",
    "keyboard=6 wheel=1",
    "wheel-hour region=9 row=0 drag hour=6",
    "draw fills=",
    "draw-wheel fills=",
    "themes soft=8AD3 light=D73D",
    "parse 07:30=7:30",
    "parse 7:30PM=19:30",
    "parse 0730=7:30",
    "parse bad=0",
    "ime begin=7 editing=1 text=07:00",
    "ime poll=1 hour=18 minute=45 editing=0",
    "pencil region=11",
    "pencil action=11 editing=1",
    "draw-editing fills=",
    "local time text=18:45 commit=1 time=18:45",
    "local invalid=-2",
    "local cancel=-1 editing=0",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_time_picker_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class TimePickerSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_TIME_PICKER_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_time_normalize", "qeaf_tp_unit", "qeaf_tp_hit_test",
                     "qeaf_tp_touch", "qeaf_tp_draw"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_uses_outline_font_and_two_presentations(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn('#include "qeaf_fonts.h"', text)
        self.assertIn("qeaf_fonts_draw_text(", text)
        self.assertNotIn("draw_text_ex", text)
        self.assertIn("QEAF_TP_DIAL", text)
        self.assertIn("QEAF_TP_WHEEL", text)
        self.assertIn("qeaf_tp_theme_soft", text)
        self.assertIn("qeaf_tp_theme_light", text)


class TimePickerProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="time-picker-") as tmpname:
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
        probe_source = ('#include "qeaf_time_picker.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_time_picker_t p;\n'
                        '    qeaf_tp_init(&p, 0, 0, 320, 460, 7, 0, qeaf_tp_theme_light());\n'
                        '    return (int)qeaf_tp_hand_index(&p);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="time-picker-fs-") as tmpname:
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
