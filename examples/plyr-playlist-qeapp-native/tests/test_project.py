import importlib.util
import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
PLYR_VQE = REPO / "dist" / "vqe" / "vqeafengine-plyr-0.1.0.vqe"
HOST_RUNNERS = (
    REPO / "build" / "qeapp-host" / "qeaf-run-host.exe",
    REPO / "sdk" / "simulator" / "win32" / "build" / "qeaf-run-host.exe",
)
CLIPS = {"clip1.qvf": 96, "clip2.qvf": 108, "clip3.qvf": 84}


def parse_qvf_table(blob):
    """Walks a QVF container exactly like qeaf_videoplayer_open()."""
    if blob[:4] != b"QVF1":
        raise ValueError("not a QVF1 container")
    version, codec, w, h, fps = struct.unpack_from("<HHIIH", blob, 4)
    flags, = struct.unpack_from("<I", blob, 24)
    count, = struct.unpack_from("<I", blob, 20)
    entries = []
    off = 32
    raw_need = w * h * 2
    for _ in range(count):
        raw, comp = struct.unpack_from("<II", blob, off)
        if raw != raw_need or comp == 0 or comp > 128 * 1024:
            raise ValueError("bad frame entry at offset %d" % off)
        entries.append((off, comp))
        off += 8 + comp
    if off != len(blob):
        raise ValueError("trailing bytes after frame table: %d of %d" % (off, len(blob)))
    return {"version": version, "codec": codec, "w": w, "h": h, "fps": fps,
            "flags": flags, "count": count, "entries": entries}


class PlaylistPlayerProjectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, sdk_path = launcher.load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.qen = cls.compiler.load_qen()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="plyr-playlist-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["id"], "org.vqeaf.plyr-playlist")
        self.assertEqual(manifest["runtime"], "native")
        self.assertEqual(manifest["abi_version"], 7)
        self.assertEqual(manifest["font"], "roboto")
        self.assertEqual(set(manifest["permissions"]),
                         {"ui.display", "input.receive", "storage.read"})
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertGreater(len(module), 100_000)  # code + embedded 4-bit Roboto atlas
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
        imports, exports = self.qen.read_tables(module)
        self.assertIn("qeaf_app_api_v7", imports)
        self.assertNotIn("qeaf_app_api_v6", imports)
        names = {name for name, _ in exports}
        self.assertEqual(names, {"create", "start", "pause", "resume", "stop",
                                 "destroy", "on_input", "on_tick"})
        for marker in (
            b"plyr-playlist: create (ABI v7, qeaf_plyr + qeaf_videoplayer)",
            b"plyr-playlist: start (3 clips, qeaf_plyr model drives QVF frames)",
            b"plyr-playlist: COMPLETE",
            b"assets/media/clip1.qvf",
            b"assets/media/clip2.qvf",
            b"assets/media/clip3.qvf",
            b"assets/media/clip1.vi.vtt",
            b"assets/media/clip1.en.vtt",
            # qeaf_videoplayer.h diagnostics carried into the error card
            b"NO VIDEO FILE",
            b"BAD FRAME ENTRY",
            b"FRAME DECODE FAILED",
        ):
            self.assertIn(marker, module, marker)

    def test_sources_drive_plyr_library(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        self.assertIn('#include "qeaf_plyr.h"', source)
        self.assertIn('#include "qeaf_videoplayer.h"', source)
        # The transport/caption/quality state must come from the library, not a
        # private reimplementation of the Plyr model.
        for symbol in (
            "qeaf_plyr_init", "qeaf_plyr_initialize", "qeaf_plyr_ready",
            "qeaf_plyr_play", "qeaf_plyr_pause", "qeaf_plyr_seek_to",
            "qeaf_plyr_rewind", "qeaf_plyr_forward", "qeaf_plyr_set_loop",
            "qeaf_plyr_set_speed_milli", "qeaf_plyr_set_duration",
            "qeaf_plyr_update_position", "qeaf_plyr_ended", "qeaf_plyr_fail",
            "qeaf_plyr_add_quality", "qeaf_plyr_set_quality",
            "qeaf_plyr_add_subtitle", "qeaf_plyr_remove_subtitles",
            "qeaf_plyr_set_current_track", "qeaf_plyr_set_captions_visible",
            "qeaf_plyr_caption_text", "qeaf_plyr_get_metadata",
            "qeaf_plyr_set_fullscreen", "qeaf_plyr_format",
            "qeaf_plyr_next_event",
        ):
            self.assertIn(symbol + "(", source, symbol)
            self.assertNotIn("static " + symbol + "(", source, symbol)

    def test_qvf_clips_follow_framework_layout(self):
        for name, frames in CLIPS.items():
            with self.subTest(clip=name):
                blob = (self.project / "assets" / "media" / name).read_bytes()
                info = parse_qvf_table(blob)
                self.assertEqual((info["version"], info["codec"]), (1, 1))
                self.assertEqual((info["w"], info["h"], info["fps"]), (240, 135, 12))
                self.assertEqual(info["flags"], 0)
                self.assertEqual(info["count"], frames)
                self.assertEqual(len(info["entries"]), frames)

    def test_release_and_debug_packages(self):
        config = json.loads((self.project / "packaging" / "package.json").read_text(encoding="utf-8"))
        self.assertEqual(config["name"], "plyr-playlist")
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder / (config["name"] + ".qeapp"))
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
                    self.assertEqual(len(archive.read("assets/icon.png")), 2211)
                    for name, frames in CLIPS.items():
                        blob = archive.read("assets/media/" + name)
                        info = parse_qvf_table(blob)
                        self.assertEqual(info["count"], frames)
                        self.assertEqual((info["w"], info["h"]), (240, 135))
                    for name in ("clip1.vi.vtt", "clip1.en.vtt", "clip2.vi.vtt",
                                 "clip2.en.vtt", "clip3.vi.vtt", "clip3.en.vtt"):
                        vtt = archive.read("assets/media/" + name).decode("utf-8")
                        self.assertTrue(vtt.startswith("WEBVTT\n\n"), name)
                        self.assertEqual(vtt.count(" --> "), 4, name)
                    self.assertNotIn("src/main.qe", names)

    def test_missing_prebuilt_module_is_rebuilt_from_source(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        (self.project / manifest["entry"]).unlink()
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            module = archive.read(manifest["entry"])
            self.assertIn("assets/media/clip1.qvf", archive.namelist())
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
        self.assertIn(b"plyr-playlist: COMPLETE", module)

    def test_plyr_vqe_matches_framework_header(self):
        if not PLYR_VQE.is_file():
            self.skipTest("dist/vqe/vqeafengine-plyr-0.1.0.vqe not packed yet (run `qeaf vqe pack`)")
        with zipfile.ZipFile(PLYR_VQE) as archive:
            manifest = json.loads(archive.read("manifest.vqe.json"))
            self.assertEqual(manifest["id"], "org.vqeafengine.plyr")
            self.assertEqual(manifest["kind"], "header")
            self.assertEqual(manifest["version"], "0.1.0")
            self.assertIn({"id": "org.vqeafengine.qeaf", "version": "=0.1.0"},
                          manifest["dependencies"])
            self.assertEqual(archive.read("include/qeaf_plyr.h"),
                             (REPO / "framework" / "application_api" / "qeaf_plyr.h").read_bytes())
            self.assertEqual(archive.read("src/plyr.rs"),
                             (REPO / "libs" / "plyr" / "rust" / "plyr.rs").read_bytes())

    def test_headless_playlist_run(self):
        runner = next((p for p in HOST_RUNNERS if p.is_file()), None)
        if runner is None:
            self.skipTest("qeaf-run-host.exe is not built on this machine")
        # The manifest targets the phone (arm64); the host executes x86_64.
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")
        extract = Path(self.temp.name) / "unpacked"
        with zipfile.ZipFile(package) as archive:
            archive.extractall(extract)

        def run(ticks, touches=None):
            env = dict(os.environ, QEAF_HEADLESS="1", QEAF_TEST_TICKS=str(ticks),
                       QEAF_TICK_MS="100")
            if touches:
                env["QEAF_TEST_TOUCHES"] = touches
            proc = subprocess.run([str(runner), str(extract)], env=env,
                                  capture_output=True, text=True, encoding="utf-8",
                                  errors="replace", timeout=120)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            return proc.stdout + proc.stderr

        playlist = run(95)  # clip1 is 8.0 s: COMPLETE must auto-advance to clip2
        self.assertIn("plyr-playlist: load clip=0 assets/media/clip1.qvf frames=96 fps=12 ms=8000", playlist)
        self.assertIn("plyr-playlist: COMPLETE", playlist)
        self.assertIn("plyr-playlist: load clip=1 assets/media/clip2.qvf frames=108 fps=12 ms=9000", playlist)
        self.assertNotIn("clip open failed", playlist)
        self.assertNotIn("ERROR event", playlist)

        paused = run(50, "360,828,1;360,828,0")
        self.assertIn("touch 360,828 down state=PAUSED clip=0 pos=0 dur=8000", paused)
        self.assertNotIn("COMPLETE", paused)

        captioned = run(40, "410,932,1;410,932,0")
        self.assertIn("cap=1", captioned)
        vtt = (self.project / "assets" / "media" / "clip1.vi.vtt").read_text(encoding="utf-8")
        cue_lines = [line for line in vtt.splitlines()
                     if line and line != "WEBVTT" and "-->" not in line and not line.isdigit()]
        self.assertEqual(cue_lines[0], "Mặt trời ló dạng sau rặng đảo.")
        self.assertIn("plyr-playlist: caption " + cue_lines[0], captioned)
        # 4.0 s into clip1 falls in the second cue of the packaged Vietnamese VTT.
        self.assertIn("plyr-playlist: caption " + cue_lines[1], captioned)

        fullscreen = run(20, "646,208,1;646,208,0")
        self.assertIn("fs=1", fullscreen)

        looped = run(95, "90,932,1;90,932,0")
        self.assertIn("loop=1", looped)
        self.assertNotIn("plyr-playlist: COMPLETE", looped)
        self.assertNotIn("load clip=1", looped)


if __name__ == "__main__":
    unittest.main()
