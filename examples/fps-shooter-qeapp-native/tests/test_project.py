"""Tests for the FPS shooter demo (examples/fps-shooter-qeapp-native).

The demo is a native QEAPP on ABI v8: the host calls ``on_tick`` at
``QEAF_TICK_MS``, so the test drives it deterministically with
``QEAF_TEST_TICKS`` instead of sleeping, injects canvas touches with
``QEAF_TEST_TOUCHES`` and reads the PPM snapshot from ``QEAF_SNAPSHOT``.

What is covered:

  * the manifest/module are valid and the project declares the permissions it
    uses (``storage.read`` for the streamed map);
  * assets/map.bin has a consistent index and every sector parses;
  * the 640x360 target is presented 2x: adjacent canvas pixels come in 2x2
    blocks of the same colour;
  * walking forward streams sectors in and evicts the LRU one;
  * the measured frame time stays inside the 60 fps budget (the app reports
    ``fps render_ms`` from ABI v8 ``now_ms``; the test also measures wall time).
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import shutil
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
PROJECT = REPO / "examples" / "fps-shooter-qeapp-native"
HOST = REPO / "sdk" / "simulator" / "win32" / "build" / "qeaf-run-host.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 1560, 720
TICK_MS = 16
JOY_UP = "180,450,1"       # hold the joystick forward (canvas coordinates)
FIRE = "1400,560,1"        # hold FIRE

# SHA-256 of the P6 snapshot after 120 ticks of joystick-forward + fire,
# captured from the pre-refactor renderer and pinned here: Phase 1a moved the
# frame through qeaf_render.h + backend_soft and the pixels must not move.
PARITY_SHA256 = "12242bed10daa80b810f81597be823ae72025359c5b3eddae17c67ff4e67eb3c"


class Ppm:
    """Decoded P6 snapshot; pixels are RGB tuples."""

    def __init__(self, path: Path):
        raw = path.read_bytes()
        header, body = raw.split(b"\n255\n", 1)
        magic, size = header.split(b"\n")[:2]
        if magic != b"P6":
            raise AssertionError(f"{path.name}: not a P6 PPM")
        width, height = (int(v) for v in size.split())
        if len(body) != width * height * 3:
            raise AssertionError(f"{path.name}: {len(body)} bytes, expected {width * height * 3}")
        self.width, self.height, self.data = width, height, body
        self.raw = raw

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        i = (y * self.width + x) * 3
        return self.data[i], self.data[i + 1], self.data[i + 2]

    def distinct(self, box) -> int:
        x0, y0, x1, y1 = box
        return len({self.pixel(x, y) for y in range(y0, y1, 3)
                    for x in range(x0, x1, 3)})


class FpsShooterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        if not HOST.is_file():
            raise unittest.SkipTest(f"qeaf-run-host.exe not built: {HOST}")
        if not QEAF.is_file():
            raise unittest.SkipTest(f"qeaf CLI missing: {QEAF}")
        cls.tmp = Path(tempfile.mkdtemp(prefix="qeaf-fps-"))
        project = cls.tmp / "fps-shooter-qeapp-native"
        shutil.copytree(PROJECT, project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        result = subprocess.run(
            [sys.executable, str(QEAF), "build", str(project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=300)
        if result.returncode != 0:
            raise unittest.SkipTest("demo build failed (no toolchain?):\n"
                                    + (result.stdout + result.stderr)[-1500:])
        built = list(project.glob("build/releases/*.qeapp"))
        if not built:
            raise unittest.SkipTest("build produced no .qeapp")
        cls.package = built[0]

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_app(self, name: str, ticks: int, touches: str | None = None):
        snapshot = self.tmp / f"{name}.ppm"
        env = os.environ.copy()
        env["QEAF_HEADLESS"] = "1"
        env["QEAF_TEST_TICKS"] = str(ticks)
        env["QEAF_TICK_MS"] = str(TICK_MS)
        env["QEAF_SNAPSHOT"] = str(snapshot)
        if touches:
            env["QEAF_TEST_TOUCHES"] = touches
        else:
            env.pop("QEAF_TEST_TOUCHES", None)
        start = time.perf_counter()
        result = subprocess.run([str(HOST), str(self.package)], env=env,
                                capture_output=True, text=True, timeout=300)
        elapsed = time.perf_counter() - start
        self.assertEqual(result.returncode, 0,
                         f"host failed for {name}:\n{result.stdout}{result.stderr}")
        self.assertTrue(snapshot.is_file(), f"no snapshot for {name}")
        return result.stdout + result.stderr, elapsed, Ppm(snapshot)

    @staticmethod
    def stat(log: str, label: str) -> int:
        match = re.search(re.escape(label) + r" (\d+)", log)
        if match is None:
            raise AssertionError(f"{label!r} missing from the app log:\n{log[-2000:]}")
        return int(match.group(1))

    def test_manifest_and_module(self) -> None:
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["abi_version"], 8)
        self.assertEqual(manifest["runtime"], "native")
        self.assertEqual(manifest["orientation"], "landscape")
        self.assertIn("storage.read", manifest["permissions"])
        self.assertIn("input.receive", manifest["permissions"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertTrue((PROJECT / manifest["entry"]).is_file())

    def test_map_asset_index_is_consistent(self) -> None:
        data = (PROJECT / "assets" / "map.bin").read_bytes()
        self.assertEqual(data[:4], b"QMAP")
        version, count, index_offset = struct.unpack_from("<HHI", data, 4)
        self.assertEqual(version, 1)
        self.assertEqual(count, 4)
        end = len(data)
        for i in range(count):
            offset, size, min_x, max_x, min_z, max_z = struct.unpack_from(
                "<IIiiii", data, index_offset + i * 24)
            self.assertLessEqual(offset + size, end)
            self.assertEqual(data[offset:offset + 4], b"QSEC")
            sid, walls, enemies = struct.unpack_from("<HHH", data, offset + 4)
            self.assertEqual(sid, i)
            self.assertLess(min_x, max_x)
            self.assertLess(min_z, max_z)
            need = 32 + walls * 20 + enemies * 12
            self.assertEqual(need, size, f"sector {i}: index size disagrees with contents")

    def test_frame_renders_and_upscales(self) -> None:
        log, _, frame = self.run_app("frame", ticks=2)
        self.assertIn("stream load 0", log)
        self.assertEqual((frame.width, frame.height), (W, H))
        band = (300, 100, 1300, 500)   # the 16:9 view, between HUD areas
        self.assertGreater(frame.distinct(band), 5,
                           "the 3D frame looks blank")
        # 640x360 presented 2x: every internal pixel is a 2x2 canvas block.
        for x, y in ((500, 300), (700, 400), (900, 250), (1000, 350)):
            x, y = x & ~1, y & ~1
            colour = frame.pixel(x, y)
            self.assertEqual(colour, frame.pixel(x + 1, y), (x, y))
            self.assertEqual(colour, frame.pixel(x, y + 1), (x, y))
            self.assertEqual(colour, frame.pixel(x + 1, y + 1), (x, y))

    def test_snapshot_parity_with_pre_backend_renderer(self) -> None:
        """The Phase 1a refactor must not move a single pixel.

        This scenario (walk forward while firing for 120 ticks) was captured
        before fps-shooter started drawing through qeaf_render.h and
        backend_soft. The SHA-256 covers the whole 1560x720 canvas: 3D view,
        upscale and HUD.
        """
        _, _, frame = self.run_app("parity", ticks=120, touches=f"{JOY_UP};{FIRE}")
        digest = hashlib.sha256(frame.raw).hexdigest()
        self.assertEqual(digest, PARITY_SHA256,
                         "backend_soft changed the rendered frame")

    def test_streaming_loads_and_evicts_sectors(self) -> None:
        # 650 ticks at 0.08 units/tick from z=0 walks through all four sectors
        # (bounds -8..8, 8..20, 20..32, 32..44); three slots force an eviction.
        log, _, _ = self.run_app("stream", ticks=650, touches=JOY_UP)
        for sid in range(4):
            self.assertIn(f"stream load {sid}", log)
        self.assertIn("stream evict 0", log)
        self.assertEqual(self.stat(log, "stream loads"), 4)
        self.assertGreaterEqual(self.stat(log, "stream evicts"), 1)

    def test_buttons_fire_and_kill(self) -> None:
        log, _, _ = self.run_app("fire", ticks=120, touches=f"{JOY_UP};{FIRE}")
        self.assertGreaterEqual(self.stat(log, "kills"), 1,
                                "holding FIRE did not kill the enemy ahead")
        self.assertLessEqual(self.stat(log, "health"), 100)
        self.assertEqual(self.stat(log, "fps frames"), 121)

    def test_frame_time_budget(self) -> None:
        """The app reports render_ms from now_ms; the test also times the host.

        Wall-clock includes process startup, so the one-tick run is subtracted.
        The 33 ms assertion is the 30 fps budget: generous for CI, still tight
        enough to catch a rasteriser that goes quadratic.
        """
        log, base, _ = self.run_app("timing-base", ticks=1)
        log, total, _ = self.run_app("timing", ticks=120, touches=f"{JOY_UP};{FIRE}")
        frames = self.stat(log, "fps frames")
        render_ms = self.stat(log, "fps render_ms")
        app_avg = render_ms / frames
        wall_avg = (total - base) * 1000.0 / (frames - 1)
        print(f"\nFPS shooter: app {app_avg:.2f} ms/frame, host {wall_avg:.2f} ms/frame")
        self.assertLess(app_avg, 16.0, f"app render {app_avg:.2f} ms/frame over 60 fps")
        self.assertLess(wall_avg, 33.0, f"host {wall_avg:.2f} ms/frame over 30 fps")


if __name__ == "__main__":
    unittest.main()
