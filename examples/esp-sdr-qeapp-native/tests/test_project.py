import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
HOST_RUNNERS = (
    REPO / "build" / "qeapp-host" / "qeaf-run-host.exe",
    REPO / "sdk" / "simulator" / "win32" / "build" / "qeaf-run-host.exe",
)

# Canvas touch helpers (720x1560 portrait). Touches are injected right after
# start(), before the tick loop, exactly like `qeaf-run-host` does.
def TAP(x, y):
    return "%d,%d,1;%d,%d,0" % (x, y, x, y)


# Control deck button centres (see ctrl_rect in src/main.c).
TUNE_DN = TAP(103, 1280)
TUNE_UP = TAP(274, 1280)
REF_DN = TAP(445, 1280)
REF_UP = TAP(616, 1280)
SPAN = TAP(103, 1394)
GAIN = TAP(274, 1394)
PEAK = TAP(445, 1394)
PAUSE = TAP(616, 1394)
PRESET = TAP(189, 1503)
ABOUT = TAP(531, 1503)

# Preset list overlay: 12 rows of 70 px from y=216, buttons at y=1119.
ROW = lambda i: TAP(300, 216 + i * 70 + 35)
PL_NEXT = TAP(572, 1119)
PL_PREV = TAP(148, 1119)
PL_CLOSE = TAP(360, 1119)

# Log literals that survive verbatim in the .rodata string pool. The fixed
# "tuned N MHz", "gain manual N", "stats ..." lines are constant-folded into
# immediate stores by zig, so they are checked at runtime in the headless
# tests instead.
MODULE_MARKERS = (
    b"esp-sdr: create (ABI v8, port of dieron/esp-sdr-lilka, GPL-3.0)",
    b"esp-sdr: start (source=sim-iq, presets=27, nfft=1024, range=1840-2790)",
    b"esp-sdr: peak on",
    b"esp-sdr: peak off",
    b"esp-sdr: pause",
    b"esp-sdr: resume",
    b"esp-sdr: preset ",
    b"esp-sdr: menu open",
    b"esp-sdr: menu close",
    b"esp-sdr: about open",
    b"esp-sdr: about close",
    b"esp-sdr: pause lifecycle",
    b"esp-sdr: resume lifecycle",
    b"esp-sdr: stop",
    # presets (subset of the 27 bands) and simulator notes
    b"ISM 2.4 GHZ",
    b"WIFI CH 1",
    b"WIFI CH 14",
    b"BLE ADV 37",
    b"ZIGBEE 25",
    b"SIRIUSXM",
    b"GLOBALSTAR",
    b"QO-100 UP",
    b"DECT 6.0",
    b"LTE B40",
    b"5G N41",
    # Vietnamese UI strings (embedded Roboto 4-bit, not a pixel font)
    "MÔ PHỎNG I/Q".encode("utf-8"),
    "TẦN SỐ".encode("utf-8"),
    "THAM CHIẾU".encode("utf-8"),
    "BĂNG THÔNG".encode("utf-8"),
    "KHUẾCH ĐẠI".encode("utf-8"),
    "GIỮ ĐỈNH".encode("utf-8"),
    "TẠM DỪNG".encode("utf-8"),
    "DANH SÁCH PRESET".encode("utf-8"),
    "TRỢ GIÚP".encode("utf-8"),
    "NGUỒN DỮ LIỆU: MÔ PHỎNG I/Q".encode("utf-8"),
    "Đây là mô hình tín hiệu, không phải thu sóng thật.".encode("utf-8"),
)


class EspSdrProjectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, sdk_path = launcher.load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.qen = cls.compiler.load_qen()

        cls.shared = tempfile.TemporaryDirectory(prefix="espsdr-shared-")
        try:
            copy = Path(cls.shared.name).resolve() / "project"
            shutil.copytree(PROJECT, copy,
                            ignore=shutil.ignore_patterns("build", "__pycache__"))
            # The manifest targets the phone (arm64); the host executes x86_64.
            package = cls.compiler.compile_project(copy, "release", cls.sdk,
                                                   target="x86_64")
            cls.unpacked = Path(cls.shared.name) / "unpacked"
            with zipfile.ZipFile(package) as archive:
                archive.extractall(cls.unpacked)
            cls.package_ready = True
        except Exception as exc:  # pragma: no cover - surfaced in tests
            cls.package_error = exc
            cls.unpacked = None
            cls.package_ready = False

    @classmethod
    def tearDownClass(cls):
        cls.shared.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="espsdr-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    # ---- static project checks -------------------------------------------

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["id"], "org.vqeaf.espsdr")
        self.assertEqual(manifest["name"], "ESP-SDR")
        self.assertEqual(manifest["version"], "1.0.0")
        self.assertEqual(manifest["runtime"], "native")
        self.assertEqual(manifest["abi_version"], 8)
        self.assertEqual(manifest["font"], "roboto")
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["min_os"], "0.3.0")
        self.assertEqual(set(manifest["permissions"]), {"ui.display", "input.receive"})
        for word in ("esp-sdr-lilka", "GPL-3.0", "1840-2790", "simulator", "16380"):
            self.assertIn(word, manifest["description"])
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertGreater(len(module), 100_000)  # code + 4-bit Roboto atlas
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
        imports, exports = self.qen.read_tables(module)
        self.assertIn("qeaf_app_api_v8", imports)
        self.assertNotIn("qeaf_app_api_v6", imports)
        self.assertNotIn("qeaf_app_api_v7", imports)
        names = {name for name, _ in exports}
        self.assertEqual(names, {"create", "start", "pause", "resume", "stop",
                                 "destroy", "on_input", "on_tick"})
        for marker in MODULE_MARKERS:
            self.assertIn(marker, module, marker)

    def test_sources_are_freestanding_port(self):
        main = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        sim = (self.project / "src" / "iqsim.c").read_text(encoding="utf-8")
        mathx = (self.project / "src" / "mathx.c").read_text(encoding="utf-8")
        for include in ('#include "qeaf_api.h"', '#include "qeaf_material.h"',
                        '#include "qeaf_native_abi.h"', '#include "font_data.h"',
                        '#include "iqsim.h"', '#include "mathx.h"'):
            self.assertIn(include, main)
        # Ported DSP pieces: Welch FFT-1024 Hann, DC/LO notch, 25th percentile
        # floor, 65 dB scale, dB-to-pixel, waterfall of 544 rows.
        for token in ("static void fft_run(", "static void spectrum_from_samples(",
                      "static void update_scale(", "static int db_to_px(",
                      "static void update_traces(", "static void wf_clear(",
                      "NFFT 1024", "RANGE_DB 65.0f", "WF_H (CTRL_Y - WF_Y)",
                      "static const preset_t PRESETS[]"):
            self.assertIn(token, main, token)
        # Upstream wire format: I[0:9], -Q[10:19], gain index[20:27].
        self.assertIn("(s[j] >> 20) & 0x7fu", main)
        self.assertIn("sI | (sQ << 10) | ((gain_idx & 0x7fu) << 20)", sim)
        self.assertIn("static int sext10(", main)
        # No libc/libm/process dependency: ABI v6-v9 has no exec, and the
        # SDK compiles with -ffreestanding -Werror and qenlink rejects
        # undefined symbols.
        for forbidden in ("system(", "popen(", "execv", "fork(", "posix_spawn(",
                          "malloc(", "printf(", "sprintf(", "math.h"):
            self.assertNotIn(forbidden, main + sim + mathx, forbidden)
        self.assertNotIn("#include <stdlib.h>", main + sim + mathx)
        self.assertNotIn("#include <stdio.h>", main + sim + mathx)
        self.assertIn("->blit_pixels(", main)
        self.assertIn("qeaf_api_v8(", main)
        self.assertIn("vq_font_alpha(", main)
        # Display face rasterises only the frequency digits.
        tool = (self.project / "tools" / "make_font.py").read_text(encoding="utf-8")
        self.assertIn('"0123456789-"', tool)
        # Simulated receiver API mirrors upstream sdr_rx.h.
        for fn in ("bool sdr_tune(", "unsigned sdr_frequency(void)",
                   "bool sdr_gain_set(", "sdr_status_t sdr_capture(", "void sdr_bandwidth("):
            self.assertIn(fn, sim, fn)
        self.assertIn("SDR_MAX_SAMPLES 16380u", (self.project / "src" / "iqsim.h").read_text(encoding="utf-8"))
        for fn in ("mx_sincos", "mx_log10f", "mx_pow10f", "mx_sqrtf", "mx_ceilf", "mx_roundf"):
            self.assertIn(fn, mathx, fn)
        # The source label and the "not real reception" note stay in the UI.
        for literal in ("MÔ PHỎNG I/Q", "NGUỒN DỮ LIỆU: MÔ PHỎNG I/Q",
                        "Đây là mô hình tín hiệu, không phải thu sóng thật."):
            self.assertIn(literal, main, literal)

    def test_font_icon_and_tools_assets(self):
        header = (self.project / "src" / "font_data.h").read_text(encoding="utf-8")
        for token in ("ESP_SDR_FONT_DATA_H", "VQ_FONT_FACE_CAPTION", "VQ_FONT_FACE_BODY",
                      "VQ_FONT_FACE_TITLE", "VQ_FONT_FACE_DISPLAY", "vq_font_alpha",
                      "4-bit"):
            self.assertIn(token, header)
        font_c = (self.project / "src" / "font_data.c").read_text(encoding="utf-8")
        self.assertIn("Roboto", font_c)
        self.assertIn("Google Fonts, OFL", font_c)
        self.assertGreater(len(font_c), 190_000)
        self.assertGreater(len((self.project / "src" / "libc.c").read_text(encoding="utf-8")), 200)
        generator = (self.project / "tools" / "make_font.py").read_text(encoding="utf-8")
        self.assertIn('"fonts" / "Roboto" / "static" / "Roboto-Regular.ttf"', generator)
        self.assertIn("Google Fonts", generator)
        self.assertIn("4-bit", generator)
        icon = (self.project / "assets" / "icon.rgba").read_bytes()
        self.assertEqual(len(icon), 64 * 64 * 4)
        png = (self.project / "assets" / "icon.png").read_bytes()
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", png[16:24]), (256, 256))
        icon_tool = (self.project / "tools" / "make_icon.py").read_text(encoding="utf-8")
        self.assertIn("icon.rgba", icon_tool)
        self.assertIn("icon.png", icon_tool)

    def test_release_and_debug_packages(self):
        config = json.loads((self.project / "packaging" / "package.json").read_text(encoding="utf-8"))
        self.assertEqual(config["name"], "espsdr")
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder / "espsdr.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    self.assertIsNone(archive.testzip())
                    names = archive.namelist()
                    self.assertFalse(any(name.startswith(("build/", "compiler/", "tests/",
                                                          "packaging/", "tools/"))
                                         or name in ("build.py", "README.md") for name in names))
                    self.assertTrue(all(item.compress_type == zipfile.ZIP_STORED
                                        for item in archive.infolist()))
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertTrue(manifest["entry"].endswith(".qen"))
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
                    self.assertEqual(len(archive.read(manifest["icon"])), 64 * 64 * 4)
                    self.assertEqual(archive.read("assets/icon.png"),
                                     (self.project / "assets" / "icon.png").read_bytes())
                    self.assertIn(b"esp-sdr: create", module)

    def test_missing_prebuilt_module_is_rebuilt_from_source(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        (self.project / manifest["entry"]).unlink()
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            module = archive.read(manifest["entry"])
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
        self.assertIn(b"esp-sdr: create (ABI v8, port of dieron/esp-sdr-lilka, GPL-3.0)", module)

    # ---- headless runs through qeaf-run-host -----------------------------

    def run_app(self, ticks, touches=None):
        runner = next((p for p in HOST_RUNNERS if p.is_file()), None)
        if runner is None:
            self.skipTest("qeaf-run-host.exe is not built on this machine")
        if not self.package_ready:
            self.fail("package build failed: %r" % getattr(self, "package_error", None))
        env = dict(os.environ, QEAF_HEADLESS="1", QEAF_TEST_TICKS=str(ticks),
                   QEAF_TICK_MS="100")
        if touches:
            env["QEAF_TEST_TOUCHES"] = touches
        proc = subprocess.run([str(runner), str(self.unpacked)], env=env,
                              capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=120)
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        out = proc.stdout + proc.stderr
        self.assertNotIn("load failed", out)
        self.assertNotIn("ERROR event", out)
        return out

    def test_headless_start_and_stats(self):
        out = self.run_app(3)
        self.assertIn("[app] esp-sdr: create (ABI v8, port of dieron/esp-sdr-lilka, GPL-3.0)", out)
        self.assertIn("[app] esp-sdr: start (source=sim-iq, presets=27, nfft=1024, range=1840-2790)", out)
        self.assertIn("[app] esp-sdr: gain manual 60", out)
        self.assertIn("[app] esp-sdr: tuned 2442 MHz span 80", out)
        self.assertIn("qeaf-run: abi=8", out)
        self.assertIn("qeaf-run: test ticks=3 dt=100", out)
        self.assertIn("[app] esp-sdr: stop", out)

        run = self.run_app(25)
        stats = re.findall(
            r"esp-sdr: stats mhz=(\d+) span=(\d+) gain=(\w+) gainidx=[\d.]+ "
            r"floor=(-[\d.]+) top=(-[\d.]+) peak=(-[\d.]+) fps=([\d.]+) frames=(\d+) errors=(\d+)",
            run)
        self.assertGreaterEqual(len(stats), 2, run)
        mhz, span, gain, floor, top, peak, fps, frames, errors = stats[-1]
        self.assertEqual((mhz, span, gain, errors), ("2442", "80", "fixed", "0"))
        self.assertGreaterEqual(int(frames), 10)
        self.assertGreater(float(fps), 0.0)
        # Calibrated simulator levels at gain 60: floor near -62 dBFS, the
        # loudest 2.4 GHz carrier about 40 dB above it, 65 dB scale on top.
        self.assertTrue(-66.0 < float(floor) < -60.0, floor)
        self.assertTrue(float(top) - float(floor) > 50.0, top)
        self.assertTrue(float(peak) - float(floor) > 30.0, peak)
        self.assertTrue(float(peak) < -5.0, peak)

    def test_headless_tune_buttons_tap_and_hold(self):
        up = self.run_app(4, TUNE_UP)
        self.assertIn("[app] esp-sdr: tuned 2443 MHz span 80", up)
        dn = self.run_app(4, TUNE_DN)
        self.assertIn("[app] esp-sdr: tuned 2441 MHz span 80", dn)

        # Tapping the spectrum (or frequency axis) tunes to that frequency:
        # x = 540 is a quarter of the 80 MHz span right of centre -> +20 MHz.
        tap = self.run_app(4, TAP(540, 400))
        self.assertIn("[app] esp-sdr: tap tune 2462 MHz", tap)
        self.assertIn("[app] esp-sdr: tuned 2462 MHz span 80", tap)

        # Holding TUNE UP repeats every 130 ms; after 12 repeats the step
        # grows to 5 MHz so a long hold sweeps quickly.
        hold = self.run_app(30, "%d,%d,1" % (274, 1280))
        tuned = [int(v) for v in re.findall(r"esp-sdr: tuned (\d+) MHz", hold)]
        self.assertEqual(tuned[:6], [2442, 2443, 2445, 2447, 2449, 2451], hold)
        self.assertIn(2459, tuned)
        self.assertTrue(any(b - a >= 5 for a, b in zip(tuned, tuned[1:])), tuned)
        self.assertIn("[app] esp-sdr: tuned 2469 MHz span 80", hold)

    def test_headless_tap_tune_clamps_to_range(self):
        # Preset 16 (LTE B3 DL) is at 1843 MHz, 80 MHz span; the left edge of
        # the plot would ask for 1804 MHz, which clamps to the 1840 MHz limit.
        out = self.run_app(6, PRESET + ";" + PL_NEXT + ";" + ROW(3) + ";" + TAP(5, 400))
        self.assertIn("[app] esp-sdr: preset 16 LTE B3 DL 1843 MHz span 80", out)
        self.assertIn("[app] esp-sdr: tap tune 1840 MHz", out)
        self.assertIn("[app] esp-sdr: tuned 1840 MHz span 80", out)

    def test_headless_span_gain_ref_peak_and_pause(self):
        span = self.run_app(2, SPAN + ";" + SPAN + ";" + SPAN)
        self.assertIn("[app] esp-sdr: span 40 MHz", span)
        self.assertIn("[app] esp-sdr: span 16 MHz", span)
        self.assertEqual(span.count("esp-sdr: span "), 3)  # 40, 16, wraps to 80
        self.assertIn("span=80 gain=fixed", span)

        gain = self.run_app(4, GAIN + ";" + GAIN + ";" + GAIN + ";" + GAIN)
        for line in ("gain manual 70", "gain manual 80", "gain agc", "gain manual 10"):
            self.assertIn("[app] esp-sdr: " + line, gain)
        self.assertIn("gain=agc", self.run_app(4, GAIN + ";" + GAIN + ";" + GAIN))

        ref = self.run_app(2, REF_DN + ";" + REF_DN + ";" + REF_UP)
        self.assertRegex(ref, r"esp-sdr: ref offset -5 top -1[23]")
        self.assertRegex(ref, r"esp-sdr: ref offset -10 top -1[78]")
        self.assertEqual(ref.count("esp-sdr: ref offset -5"), 2)
        self.assertRegex(self.run_app(4, REF_DN), r"stats .* top=-1\d\.")

        peak = self.run_app(2, PEAK + ";" + PEAK)
        self.assertIn("[app] esp-sdr: peak on", peak)
        self.assertIn("[app] esp-sdr: peak off", peak)

        # Paused: no new captures after the one frame start() took.
        paused = self.run_app(10, PAUSE)
        self.assertIn("[app] esp-sdr: pause", paused)
        stats = re.findall(r"frames=(\d+) errors=(\d+)", paused)
        self.assertTrue(stats)
        self.assertEqual(stats[-1], ("1", "0"), paused)
        resumed = self.run_app(25, PAUSE + ";" + PAUSE)
        self.assertIn("[app] esp-sdr: pause", resumed)
        self.assertIn("[app] esp-sdr: resume", resumed)
        frames = [int(v) for v in re.findall(r"frames=(\d+) errors=0", resumed)]
        self.assertGreater(frames[-1], frames[0], resumed)

    def test_headless_preset_list_and_selection(self):
        # Page 1 -> row 2 is preset 3 (Wi-Fi channel 6), span switches to 40.
        out = self.run_app(6, PRESET + ";" + ROW(2))
        self.assertIn("[app] esp-sdr: menu open", out)
        self.assertIn("[app] esp-sdr: menu close", out)
        self.assertIn("[app] esp-sdr: preset 3 WIFI CH 6 2437 MHz span 40", out)
        self.assertIn("[app] esp-sdr: tuned 2437 MHz span 40", out)
        self.assertIn("stats mhz=2437 span=40", out)

        # Paging jumps 12 rows: 0 -> 12 (SIRIUSXM is the first row) -> 24.
        paged = self.run_app(6, PRESET + ";" + PL_NEXT + ";" + ROW(0))
        self.assertIn("[app] esp-sdr: menu page 12", paged)
        self.assertIn("[app] esp-sdr: preset 13 SIRIUSXM 2332 MHz span 40", paged)
        self.assertIn("[app] esp-sdr: tuned 2332 MHz span 40", paged)

        last = self.run_app(6, PRESET + ";" + PL_NEXT + ";" + PL_NEXT + ";" + ROW(0))
        self.assertIn("[app] esp-sdr: menu page 24", last)
        self.assertIn("[app] esp-sdr: preset 25 LTE B7 UL 2535 MHz span 80", last)
        self.assertIn("[app] esp-sdr: tuned 2535 MHz span 80", last)

        # Page back: 12 -> 0.
        back = self.run_app(2, PRESET + ";" + PL_NEXT + ";" + PL_PREV)
        self.assertIn("[app] esp-sdr: menu page 0", back)

        # PREV is disabled on the first page: the tap is ignored and the
        # menu stays open until ĐÓNG is pressed.
        top = self.run_app(2, PRESET + ";" + PL_PREV + ";" + PL_CLOSE)
        self.assertIn("[app] esp-sdr: menu open", top)
        self.assertNotIn("menu page", top)
        self.assertIn("[app] esp-sdr: menu close", top)

        # Tapping outside the rows/buttons closes the menu without tuning.
        outside = self.run_app(2, PRESET + ";" + TAP(360, 1160))
        self.assertIn("[app] esp-sdr: menu close", outside)
        self.assertNotIn("preset ", outside)

    def test_headless_about_overlay(self):
        opened = self.run_app(2, ABOUT)
        self.assertIn("[app] esp-sdr: about open", opened)
        self.assertNotIn("about close", opened)
        closed = self.run_app(2, ABOUT + ";" + TAP(300, 600))
        self.assertIn("[app] esp-sdr: about open", closed)
        self.assertIn("[app] esp-sdr: about close", closed)
        # Any touch closes the about panel; the receiver keeps running.
        self.assertIn("stats mhz=2442", closed)
        self.assertIn("errors=0", closed)


if __name__ == "__main__":
    unittest.main()
