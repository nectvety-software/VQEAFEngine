"""Host tests for the SFX synthesis library (`qeaf_sfx.h`).

Ported from Kawaiiak's `src/8bit/sfxEngine.ts` as fixed-point C. The probe
checks seeded noise, oscillator shapes, the envelope, all eight presets
(normalized peak, non-silence), determinism, DC blocking, the low-pass
roughness, and the PCM16 WAV header.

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
HEADER = API / "qeaf_sfx.h"
PROBE = Path(__file__).resolve().parent / "sfx_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "noise same=1 diff=1",
    "square 65536 65536 -65536 -65536 -65536",
    "sine 0 65536 0 -65536",
    "click samples=480 peak=22000",
    "preset 0 click samples=480 peak=22000",
    "preset 4 explosion samples=6400 peak=26000",
    "preset 6 powerup samples=4800 peak=24999",
    "coin repeat=1",
    "coin mean=-29",
    "rough filtered=9156998 raw=26948934",
    "wav bytes=12844 riff=1 rate=16000 data=12800 small=-1",
    "preset names click/laser/chime",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_sfx_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class SfxSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_SFX_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_sfx_render", "qeaf_sfx_wav", "qeaf_sfx_coin",
                     "qeaf_sfx_explosion", "qeaf_sfx_powerup",
                     "qeaf_sfx_chime", "qeaf_sfx_layer_sample"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_documents_the_kawaiiak_port(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("Kawaiiak", text)
        self.assertIn("sfxEngine.ts", text)
        self.assertIn("mulberry32", text)
        self.assertIn("QEAF_SFX_RATE", text)
        self.assertIn("audio sink", text)


class SfxProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="sfx-") as tmpname:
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
        probe_source = ('#include "qeaf_sfx.h"\n'
                        'int probe(void) {\n'
                        '    static int16_t pcm[128];\n'
                        '    static int32_t mix[128];\n'
                        '    qeaf_sfx_spec_t s = qeaf_sfx_click();\n'
                        '    return (int)qeaf_sfx_render(&s, pcm, 128, mix);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="sfx-fs-") as tmpname:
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
