"""Host tests for the menu component (`qeaf_menu.h`).

The component covers the select field with a floating label, the popup list
(highlight, check, separator, disabled, submenu arrow) and context-menu
painting with an app icon callback, under two themes.

The probe pins layout, hit-testing, touch, keyboard movement, submenu and
disabled handling, outside-close, panel flip/clamp and draw counts. The header
is compiled freestanding for both shipped targets with -Werror.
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
HEADER = API / "qeaf_menu.h"
PROBE = Path(__file__).resolve().parent / "menu_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "select hit=1/0",
    "select draw fills=34",
    "layout 100,162 300x336 visible=5",
    "hit row1=1 outside=-1",
    "touch select action=1 chosen=1 open=0",
    "key down selected=2 enter=2 chosen=2",
    "key disabled=0",
    "separator-skip selected=0",
    "outside action=3 open=0",
    "flip y=1058",
    "clamp x=412",
    "draw fills=29",
    "themes soft=1/8AD3 light=0/D73D",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_menu_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class MenuSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_MENU_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_menu_layout", "qeaf_menu_hit", "qeaf_menu_touch",
                     "qeaf_menu_key", "qeaf_menu_draw", "qeaf_select_draw"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_uses_outline_font_and_both_themes(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn('#include "qeaf_fonts.h"', text)
        self.assertIn("qeaf_fonts_draw_text(", text)
        self.assertNotIn("draw_text_ex", text)
        self.assertIn("qeaf_menu_theme_soft", text)
        self.assertIn("qeaf_menu_theme_light", text)
        self.assertIn("QEAF_MENU_FLAG_SUBMENU", text)
        self.assertIn("QEAF_MENU_FLAG_SEPARATOR", text)


class MenuProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="menu-") as tmpname:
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
        probe_source = ('#include "qeaf_menu.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_menu_t m;\n'
                        '    qeaf_menu_init(&m);\n'
                        '    (void)qeaf_menu_add(&m, "One", 0, QEAF_MENU_FLAG_ENABLED);\n'
                        '    return (int)m.count;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="menu-fs-") as tmpname:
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
