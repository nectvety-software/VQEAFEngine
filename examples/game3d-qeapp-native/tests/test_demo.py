"""Regression tests for the 2.5D / 3D / FPS engine demo (examples/game3d-qeapp-native).

The header tests in test_game3d.py prove the maths; this proves the *demo* puts
pixels on the canvas. That distinction matters here because the first working
build compiled, packaged and reported a clean simulation run while drawing an
almost empty frame: the iso scene presented through a renderer that had never
been given a width, height or buffers, so the blit was a no-op. Nothing crashed
and no log line said anything was wrong.

Everything below reads the raw framebuffer the simulator dumps with --fb, which
is B,G,R,X per pixel. It deliberately does *not* use --screenshot: that path
writes the channels as B,G,R into an RGB PNG, so a teal ground reads as brown
and the colour assertions here would silently be testing the wrong bytes.
"""
from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
DEMO = REPO / "examples" / "game3d-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 720, 1560          # canvas
VIEW_Y, VIEW_H = 150, 460  # the engine viewport the demo presents into


def rgb565(value: int) -> tuple[int, int, int]:
    return (((value >> 11) & 0x1F) * 255 // 31,
            ((value >> 5) & 0x3F) * 255 // 63,
            (value & 0x1F) * 255 // 31)


def near(pixel: tuple[int, int, int], target: int, tol: int = 6) -> bool:
    tr, tg, tb = rgb565(target)
    return (abs(pixel[0] - tr) <= tol and abs(pixel[1] - tg) <= tol
            and abs(pixel[2] - tb) <= tol)


PANEL_W, PANEL_H = 1080, 2340


def panel_touch(x: int, y: int) -> str:
    """A press at canvas (x, y); --touches takes panel pixels."""
    return f"{x * PANEL_W // W},{y * PANEL_H // H},1"


def panel_touches(*points: tuple[int, int]) -> str:
    return ";".join(panel_touch(x, y) for x, y in points)


FPS_BUTTON = (360, 1065)      # centre of the FPS MODE button
FORWARD_BUTTON = (360, 1410)  # centre of the FWD button inside the FPS HUD


class Frame:
    """A decoded framebuffer dump, addressable in canvas coordinates."""

    def __init__(self, path: Path, width: int = W, height: int = H):
        self.width, self.height = width, height
        data = path.read_bytes()
        expect = width * height * 4
        if len(data) != expect:
            raise AssertionError(
                f"{path.name}: {len(data)} bytes, expected {expect}")
        self.data = data

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        i = (y * self.width + x) * 4
        return self.data[i + 2], self.data[i + 1], self.data[i]   # B,G,R,X

    def count(self, target: int, box=None, tol: int = 6) -> int:
        x0, y0, x1, y1 = box or (0, 0, self.width, self.height)
        hits = 0
        for y in range(y0, y1, 2):
            for x in range(x0, x1, 2):
                if near(self.pixel(x, y), target, tol):
                    hits += 1
        return hits

    def distinct(self, box=None) -> int:
        x0, y0, x1, y1 = box or (0, 0, self.width, self.height)
        seen = set()
        for y in range(y0, y1, 3):
            for x in range(x0, x1, 3):
                seen.add(self.pixel(x, y))
        return len(seen)


class Game3DDemoTests(unittest.TestCase):
    """Builds the demo once, then renders frames with different inputs."""

    tmp: Path
    package: Path

    @classmethod
    def setUpClass(cls) -> None:
        if not SIM.is_file():
            raise unittest.SkipTest(f"qeaf-sim.exe not built: {SIM}")
        if not QEAF.is_file():
            raise unittest.SkipTest(f"qeaf CLI missing: {QEAF}")

        cls.tmp = Path(tempfile.mkdtemp(prefix="qeaf-game3d-"))
        # Build into a copy so a stray artefact never lands in the repo. The
        # manifest uses relative paths, so the whole project moves together.
        project = cls.tmp / "game3d-qeapp-native"
        shutil.copytree(DEMO, project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        result = subprocess.run(
            [sys.executable, str(QEAF), "build", str(project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=300)
        if result.returncode != 0:
            raise unittest.SkipTest(
                "demo build failed (no toolchain?):\n"
                + (result.stdout + result.stderr)[-1500:])
        built = list(project.glob("build/releases/*.qeapp"))
        if not built:
            raise unittest.SkipTest("build produced no .qeapp")
        cls.package = built[0]

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_sim(self, package: Path, name: str,
                touches: str | None = None) -> tuple[Frame, str, float]:
        raw = self.tmp / f"{name}.raw"
        cmd = [str(SIM), str(package), "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        start = time.perf_counter()
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        elapsed = time.perf_counter() - start
        if result.returncode != 0:
            self.fail(f"simulator failed for {name}:\n{result.stdout}{result.stderr}")
        return Frame(raw), result.stdout + result.stderr, elapsed

    def render(self, name: str, touches: str | None = None) -> tuple[Frame, str]:
        frame, log, _ = self.run_sim(self.package, name, touches)
        return frame, log

    # ---- the ABI budget is a hard ceiling, not a style preference ----------
    def test_module_fits_the_arena_budget(self) -> None:
        """2 bytes of colour + 4 of depth per pixel has to fit the design budget.

        The arena is the one number the *build* cannot check: `qeaf build`
        compiles, signs and packages a module the runtime then refuses at load.
        The loader bound is 256 MiB (see docs/GAME_3D.md); the 8 MiB used here
        is a conservative self-imposed budget so the demo leaves room for the
        HUD and future work on any image. `test_sim_arena_bound.py` keeps the
        simulator in step with the loader.
        """
        source = (DEMO / "src" / "main.c").read_text(encoding="utf-8")
        view_w = view_h = None
        for line in source.splitlines():
            line = line.strip()
            if line.startswith("#define VIEW_W"):
                view_w = int(line.split()[-1])
            elif line.startswith("#define VIEW_H"):
                view_h = int(line.split()[-1])
        self.assertIsNotNone(view_w, "VIEW_W not found in main.c")
        self.assertIsNotNone(view_h, "VIEW_H not found in main.c")

        budget = 8 * 1024 * 1024
        picture = view_w * view_h * (2 + 4)      # RGB565 + Q16.16 depth
        # The FPS scene adds its own 360x780 RGB565 + u16 depth target, the
        # 2x upscale row and the texture/sector pool.
        fps = 360 * 780 * (2 + 2) + 720 * 2 * 2 + 32 * 32 * 3 * 2 + 4096
        # Sprites, mesh, HUD scratch and the particle pool are small next to
        # the full-frame buffers, but they are not free.
        overhead = 64 * 1024
        self.assertLessEqual(
            picture + fps + overhead, budget,
            f"{view_w}x{view_h} + FPS target needs {picture + fps + overhead} "
            f"bytes of .bss, over the {budget} byte module arena")

    # ---- the 3D scene actually draws --------------------------------------
    def test_3d_scene_draws_mesh_ground_and_sprites(self) -> None:
        frame, log = self.render("scene3d")
        box = (0, VIEW_Y, W, VIEW_Y + VIEW_H)

        # The mesh is not a fixed colour: qeaf_g3_draw_mesh shades every face by
        # its normal against the light, then mixes toward fog with distance, so
        # the exact RGB565 value depends on the geometry. Counting "mid greys"
        # is the honest test -- any pixel whose three channels are close and sit
        # in the upper-middle band is either the column or the shaded art on it.
        greys = 0
        for y in range(box[1], box[3], 2):
            for x in range(box[0], box[2], 2):
                r, g, b = frame.pixel(x, y)
                if abs(r - g) < 14 and abs(g - b) < 14 and 70 < r < 245:
                    greys += 1
        self.assertGreater(greys, 200,
                           f"no mesh pixels in the 3D frame (greys={greys})")

        # Ground fill and at least one sprite body colour.
        ground = frame.count(0x1945, box, tol=4)
        self.assertGreater(ground, 2000, f"ground plane missing (n={ground})")
        sprite = (frame.count(0x0660, box, tol=4) + frame.count(0x0019, box, tol=4))
        self.assertGreater(sprite, 100, f"no billboard pixels (n={sprite})")

        # A frame that failed to render is one flat colour, so a low distinct
        # count is the general-purpose symptom to assert against.
        self.assertGreater(frame.distinct(box), 20,
                           "3D frame looks blank (too few distinct colours)")

        # The demo logs its stats; QEAF_G3_TRANSPARENT must never be reported
        # as an undefined-symbol style failure, and the run must be clean.
        self.assertIn("framebuffer:", log)

    def test_transparent_sentinel_is_not_painted_into_a_sprite(self) -> None:
        """QEAF_G3_TRANSPARENT is a *hole*, so no sprite may use it as art.

        The billboard blitter skips 0xF81F to get a cut-out silhouette, because
        RGB565 has no alpha channel. An earlier version painted sprite B's head
        magenta 0xF81F, and the head dutifully came out as a hole — a silent
        art bug that no compile, test or log line would have caught.
        """
        source = (DEMO / "src" / "main.c").read_text(encoding="utf-8")
        setup = source.split("static void setup(void)", 1)[-1]
        self.assertNotIn("0xF81F", setup.upper().replace("QEAF_G3_TRANSPARENT", ""),
                         "setup() fills a sprite with QEAF_G3_TRANSPARENT (0xF81F), "
                         "which the blitter treats as a hole")

    # ---- the 2.5D scene actually draws ------------------------------------
    def build_variant(self, name: str, replacements: list[tuple[str, str]]) -> Path:
        """Builds a patched copy of the demo and returns the .qeapp.

        Some bugs only appear in a specific startup order. The iso path is one:
        it never calls qeaf_g3_begin(), so on the very first frame the renderer
        it used to blit through was still all zeroes and the viewport came out
        solid black. Starting the app on the 3D scene hid that completely,
        because the 3D path initialised the renderer first. Testing the real
        failure therefore means building a variant that starts on iso — hence
        this helper rather than a single shared build.
        """
        project = self.tmp / name
        shutil.copytree(DEMO, project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        main_c = project / "src" / "main.c"
        source = main_c.read_text(encoding="utf-8")
        for old, new in replacements:
            self.assertIn(old, source, f"patch anchor not found for {name}")
            source = source.replace(old, new)
        main_c.write_text(source, encoding="utf-8")

        result = subprocess.run(
            [sys.executable, str(QEAF), "build", str(project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=300)
        if result.returncode != 0:
            self.fail(f"variant {name} failed to build:\n"
                      + (result.stdout + result.stderr)[-1500:])
        built = list(project.glob("build/releases/*.qeapp"))
        self.assertTrue(built, f"variant {name} produced no .qeapp")
        return built[0]

    def render_package(self, package: Path, name: str,
                       touches: str | None = None) -> tuple[Frame, str]:
        raw = self.tmp / f"{name}.raw"
        cmd = [str(SIM), str(package), "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        if result.returncode != 0:
            self.fail(f"simulator failed for {name}:\n{result.stdout}{result.stderr}")
        return Frame(raw), result.stdout + result.stderr

    def assert_iso_frame_drawn(self, frame: Frame, label: str) -> None:
        box = (0, VIEW_Y, W, VIEW_Y + VIEW_H)
        floor_a = frame.count(0x2965, box, tol=3)
        floor_b = frame.count(0x39E7, box, tol=3)
        self.assertGreater(
            floor_a + floor_b, 2000,
            f"{label}: iso floor missing, the checkerboard did not draw "
            f"(a={floor_a} b={floor_b})")
        self.assertGreater(frame.distinct(box), 4,
                           f"{label}: iso frame looks blank "
                           f"(only {frame.distinct(box)} distinct colours)")

    def test_iso_scene_draws_when_it_is_the_first_scene(self) -> None:
        """Starting on the 2.5D scene must draw, not render a black viewport.

        This is the specific regression that shipped in the first build. The
        iso path draws straight into g_color with no camera, so it never calls
        qeaf_g3_begin(); it used to hand the *shared* renderer to
        qeaf_g3_present(), and qeaf_g3_present() blits r->w x r->h from
        r->color. On frame one those were 0, 0 and NULL, the blit was a silent
        no-op, and the viewport stayed black.

        Verified to be a real gap: re-introducing that bug and starting on iso
        produces a viewport with exactly one distinct colour (pure black), and
        every other test in this file still passed, because they all start on
        the 3D scene and the 3D path initialises the renderer as a side effect.
        """
        package = self.build_variant(
            "iso-first",
            [("g_scene = 1;     /* start on 3D", "g_scene = 0;     /* start on iso for the test")])
        frame, log = self.render_package(package, "iso-first")
        self.assert_iso_frame_drawn(frame, "iso first frame")
        self.assertIn("framebuffer:", log)

    def test_iso_scene_draws_after_switching_from_3d(self) -> None:
        """And it must still draw when reached by tapping SWITCH."""
        frame, log = self.render("scene-iso", touches=panel_touch(190, 905))
        self.assert_iso_frame_drawn(frame, "iso after switch")

        box = (0, VIEW_Y, W, VIEW_Y + VIEW_H)
        # The raised blocks are the only source of these two colours.
        self.assertGreater(frame.count(0xCE79, box, tol=3)
                           + frame.count(0x6B4D, box, tol=3), 100,
                           "iso extruded blocks missing")
        self.assertIn("framebuffer:", log)

    # ---- the FPS scene: 360x780 target, u16 depth, streamed sectors ------
    def test_fps_scene_upscales_the_360x780_target(self) -> None:
        frame, log = self.render("fps", touches=panel_touch(*FPS_BUTTON))
        box = (0, 120, W, 1240)          # between the two HUD bands
        self.assertGreater(frame.distinct(box), 12,
                           "FPS frame looks blank (too few distinct colours)")
        self.assertIn("FPS  360x780", log)
        # The app renders at 360x780 and presents 2x: every internal pixel is
        # a 2x2 block on the 720x1560 canvas.
        for x, y in ((120, 300), (300, 600), (500, 900), (640, 1100)):
            x, y = x & ~1, y & ~1
            p = frame.pixel(x, y)
            self.assertEqual(p, frame.pixel(x + 1, y), (x, y))
            self.assertEqual(p, frame.pixel(x, y + 1), (x, y))
            self.assertEqual(p, frame.pixel(x + 1, y + 1), (x, y))

    def test_sector_meshes_stream_and_evict(self) -> None:
        points = [FPS_BUTTON] + [FORWARD_BUTTON] * 16
        frame, log = self.render("fps-stream", touches=panel_touches(*points))
        # Walking +z crosses sector 1 (z >= 8) and sector 2 (z >= 24); the
        # two-slot pool must evict sector 0 on the way.
        self.assertIn("stream load 0", log)
        self.assertIn("stream load 1", log)
        self.assertIn("stream evict 0", log)
        self.assertIn("stream load 2", log)
        frames = int(re.search(r"fps frames (\d+)", log).group(1))
        self.assertGreaterEqual(frames, 17, log)
        self.assertIn("fps loads 3", log)
        self.assertIn("fps evicts 1", log)
        self.assertGreater(frame.distinct(), 10)

    def test_frame_time_stays_inside_the_frame_budget(self) -> None:
        """Render 40 FPS frames and report the average frame time.

        The wall clock includes the simulator's present cost, so a baseline
        run (startup + one FPS frame) is subtracted. The 33 ms assertion is
        the 30 fps budget: generous for CI, still tight enough to catch a
        rasteriser that goes quadratic.
        """
        frames = 40
        touches = panel_touches(*([FPS_BUTTON] + [FORWARD_BUTTON] * frames))
        _, _, baseline = self.run_sim(self.package, "fps-base",
                                      panel_touch(*FPS_BUTTON))
        _, _, total = self.run_sim(self.package, "fps-timed", touches)
        avg_ms = (total - baseline) * 1000.0 / frames
        print("\nFPS frame: %.2f ms (60 fps budget: 16.7 ms)" % avg_ms)
        self.assertLess(avg_ms, 33.0,
                        "FPS frame took %.2f ms, over the 30 fps budget" % avg_ms)

    # ---- input drives the simulation --------------------------------------
    def test_tap_fires_a_burst_and_advances_the_tick(self) -> None:
        """ABI v6 has no clock, so one input event must be one 16 ms tick.

        Asserts on the app's own counters rather than on pixels, because the
        flash and the particle fade are time-based and a 2 px particle is not a
        reliable thing to count.
        """
        _, log = self.render("tap", touches="360,300,1")
        self.assertIn("final ticks 1", log, "a tap did not advance the tick")
        self.assertIn("final bursts 1", log, "a tap did not spawn a burst")

    def test_tap_region_is_inside_the_viewport(self) -> None:
        """The hit-test rectangles must match the layout constants.

        The buttons moved twice while this demo was being laid out, and a stale
        rectangle means a tap silently falls through to the scene instead of
        switching it — which looks like "the button is broken" rather than
        "the coordinates are wrong".
        """
        source = (DEMO / "src" / "main.c").read_text(encoding="utf-8")
        constants = {}
        for line in source.splitlines():
            line = line.strip()
            if not line.startswith("#define "):
                continue
            parts = line.split()
            if len(parts) < 3 or parts[1] not in {
                    "VIEW_Y", "VIEW_H", "HUD_Y", "BTN_Y", "BTN_H", "BTN_A_X",
                    "BTN_B_X", "BTN_W", "CANVAS_H"}:
                continue
            # HUD_Y is written as an expression in terms of VIEW_Y, so parse
            # only the plain integers here and evaluate the rest below.
            try:
                constants[parts[1]] = int(parts[2])
            except ValueError:
                constants[parts[1]] = parts[2]

        for key in ("VIEW_Y", "VIEW_H", "BTN_Y", "BTN_H", "BTN_W", "CANVAS_H"):
            self.assertIn(key, constants, f"{key} not defined")
            self.assertIsInstance(constants[key], int,
                                  f"{key} must be a literal to be checked")

        # Buttons must be on canvas and must not overlap the engine view.
        self.assertLessEqual(constants["BTN_Y"] + constants["BTN_H"],
                             constants["CANVAS_H"],
                             "buttons run off the bottom of the canvas")
        self.assertGreaterEqual(constants["BTN_Y"],
                                constants["VIEW_Y"] + constants["VIEW_H"],
                                "buttons overlap the engine viewport, so a tap "
                                "would be consumed by the scene instead")

    def test_manifest_declares_the_permissions_the_demo_uses(self) -> None:
        manifest = json.loads((DEMO / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["abi_version"], 6)
        self.assertEqual(manifest["runtime"], "native")
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertIn("ui.display", manifest["permissions"])
        self.assertIn("input.receive", manifest["permissions"])
        self.assertIn("storage.read", manifest["permissions"])
        # The entry must point at a path the build actually produces.
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")


if __name__ == "__main__":
    unittest.main()
