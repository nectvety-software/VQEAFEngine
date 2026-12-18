"""Host tests for the Audiofy media-player model (`qeaf_audiofy.h`).

Audiofy (github.com/googol-apps/Audiofy) is an Android/Media3/Compose player.
The `.vqe` library ports the portable app model, not the Android runtime:

  * format catalogue (audio/video/subtitle/HLS/DASH) and ExoPlayer content type;
  * fixed-capacity queue with remove/move and a stable current item;
  * transport state machine: play/pause/stop, seek, speed, repeat, shuffle,
    completion and post-playback actions;
  * audio/video/subtitle track selection;
  * resize, touch lock, equalizer and audio-focus policy.

The probe prints a deterministic trace and exits non-zero on a failed CHECK.
The header is also compiled freestanding for both shipped targets with -Werror,
because it is a `.vqe` header a real module includes.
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
HEADER = API / "qeaf_audiofy.h"
PROBE = Path(__file__).resolve().parent / "audiofy_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "fmt mp3=1 kind=audio",
    "fmt mp4=13 kind=video",
    "fmt vtt=20 kind=subtitle",
    "fmt m3u8=17 kind=playlist",
    "fmt bin=0 kind=unknown",
    "content m3u8=1 mpd=2 ism=3 mp3=0",
    "queue count=3 index=0 current=A",
    "after_remove count=2 index=0 current=A",
    "after_move index=1 current=A",
    "play state=ready playing=1",
    "advance pos=500",
    "speed pos=1500 speed=200",
    "seek pos=5000",
    "repeat_one pos=0 playing=1",
    "repeat_off state=ended playing=0",
    "repeat_all index=0",
    "post_next index=1 playing=1",
    "track audio=0 sub=1 selected_sub=1",
    "subs_off sub=-1",
    "focus playing=0 focus=loss",
    "names state=idle repeat=all resize=crop post=next eq=Rock lock=1",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_audiofy_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class AudiofySourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_AUDIOFY_H", text)
        self.assertIn("static inline", text)
        self.assertIn("QEAF_AFY_HAS_AUDIO 0", text)
        self.assertIn("qeaf_afy_complete", text)
        # Header-only: no external function definitions.
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        # No libc, no float, no host calls.
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)
        self.assertNotIn("qeaf_app_api", text)

    def test_ported_audiofy_features_are_named(self):
        text = HEADER.read_text(encoding="utf-8")
        for name in ("QEAF_AFY_REPEAT_ONE", "QEAF_AFY_POST_DELETE",
                     "QEAF_AFY_RESIZE_CROP", "QEAF_AFY_EQ_ROCK",
                     "QEAF_AFY_FOCUS_DUCK", "QEAF_AFY_CONTENT_HLS",
                     "qeaf_afy_select_track", "qeaf_afy_toggle_touch_lock"):
            self.assertIn(name, text)


class AudiofyProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="audiofy-") as tmpname:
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
            self.assertEqual(lines[-1], "ALL PASS")
            for expected in EXPECTED_LINES:
                self.assertIn(expected, lines)
            self.assertTrue(any(line.startswith("shuffle index=") for line in lines))

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_audiofy.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_afy_player_t p; qeaf_afy_init(&p);\n'
                        '    return (int)p.queue_count;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="audiofy-fs-") as tmpname:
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
