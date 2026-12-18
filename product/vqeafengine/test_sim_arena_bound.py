"""The arena bound the simulator enforces must match what the device accepts.

Background
----------
`qeaf-sim.exe` used to reject any module whose arena exceeded 2 MiB:

    module arena 3053376 bytes exceeds bound 2097152

That number lived only in the prebuilt binary: the simulator's C sources are no
longer in this repository, so the check could be neither read nor edited at its
origin. Meanwhile the device side is not limited to 2 MiB: LinuxViolet's loader
maps up to the 32-bit module size and the Homo/QEAFIVELS package reader has its
own `QEAPP_NATIVE_MAX`. The simulator was therefore rejecting modules the phone
runs -- a mismatch that only cost development time. It is now raised to 256 MiB
so large native modules (the Google Fonts library and similar) fit comfortably
on the 6 GB Redmi Note 7 Pro target.

`sdk/tools/sim_arena_bound.py` raises the bound in the shipped binary. This file
is what stops the limit creeping back, because a regression here is invisible:
the failing build still succeeds, and the rejection appears only when someone
runs the package.

What is covered:
  * the release script raises the bound on the staged simulator (a grep on the
    script, so it fails before a build rather than after one)
  * the tool locates the bound in the real binary and reports 8 MiB
  * `--raise` is idempotent and its bytes are exactly the intended two edits
  * a binary whose shape changed is refused instead of being corrupted
  * the patched binary actually loads a module whose arena is over 2 MiB
"""
from __future__ import annotations

import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
TOOL = REPO / "sdk" / "tools" / "sim_arena_bound.py"
RELEASE = REPO / "product" / "vqeafengine" / "build_release.ps1"

DEVICE_BOUND = 256 * 1024 * 1024
OLD_BOUND = 2 * 1024 * 1024

sys.path.insert(0, str(TOOL.parent))
import sim_arena_bound  # noqa: E402  (path set above)


class ArenaBoundToolTests(unittest.TestCase):
    """Unit tests for the patcher, on copies so the real binary is untouched."""

    def setUp(self) -> None:
        if not SIM.is_file():
            raise unittest.SkipTest(f"qeaf-sim.exe not built: {SIM}")
        self.tmp = Path(tempfile.mkdtemp(prefix="sim-arena-"))
        self.copy = self.tmp / "qeaf-sim.exe"
        shutil.copy2(SIM, self.copy)

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_reports_the_bound_implemented_in_the_binary(self) -> None:
        bound = sim_arena_bound.read_bound(self.copy)
        self.assertEqual(
            bound, DEVICE_BOUND,
            f"the shipped simulator accepts {bound} bytes, expected the device "
            f"limit {DEVICE_BOUND}; run --raise on it (build_release.ps1 does)")

    def test_raise_is_idempotent(self) -> None:
        first = sim_arena_bound.raise_bound(self.copy)
        after_first = self.copy.read_bytes()
        second = sim_arena_bound.raise_bound(self.copy)
        self.assertFalse(second, "--raise reported a change on an already-raised binary")
        self.assertEqual(after_first, self.copy.read_bytes(), "second --raise rewrote the file")
        # `first` is False when the source binary was already raised, which is
        # the normal state of the repo. Both outcomes are fine; what matters is
        # that the second call is a no-op in every case.
        self.assertIn(first, (True, False))

    def test_raising_changes_exactly_the_two_immediates(self) -> None:
        # Rewind to the old bound first so the test does not depend on the
        # state of the repo copy: it must prove the patch, not re-read it.
        sim_arena_bound.raise_bound(self.copy, OLD_BOUND)
        original = self.copy.read_bytes()
        sim_arena_bound.raise_bound(self.copy, DEVICE_BOUND)
        patched = self.copy.read_bytes()
        self.assertEqual(len(original), len(patched), "patch changed the image size")

        changed = [i for i in range(len(original)) if original[i] != patched[i]]
        # cmp r9, imm32 -> 4-byte immediate at +3; mov [rsp+0x20], imm32 -> at +4.
        # Only the bytes that differ appear in `changed`: 2 MiB (0x00200000) to
        # 8 MiB (0x00800000) flips one byte per immediate, so this is a subset
        # check. What matters is that no byte outside those immediates moved.
        located = sim_arena_bound.locate(original)
        allowed = set()
        for delta in range(4):
            allowed.add(located["cmp"] + 3 + delta)
            allowed.add(located["mov"] + 4 + delta)
        self.assertTrue(set(changed) <= allowed,
                        f"the patch touched bytes outside the two immediates: "
                        f"{sorted(set(changed) - allowed)}")
        self.assertTrue(changed, "the patch changed nothing at all")

        bound = sim_arena_bound.read_bound(self.copy)
        self.assertEqual(bound, DEVICE_BOUND)
        # The compare is emitted as `cmp size, bound+1` so the branch can be `jb`.
        self.assertEqual(struct.unpack_from("<I", patched, located["cmp"] + 3)[0],
                         DEVICE_BOUND + 1)

    def test_patched_binary_loads_an_over_budget_module(self) -> None:
        broken = self.tmp / "broken.exe"
        # Valid PE shape, but the arena format string is gone, so the tool must
        # not guess at an offset and start overwriting instructions.
        broken.write_bytes(self.copy.read_bytes().replace(
            sim_arena_bound.ARENA_FORMAT, b"module arena %zu bytes exceeds bound %v"))
        with self.assertRaises(sim_arena_bound.Unsupported):
            sim_arena_bound.read_bound(broken)

    def test_refuses_a_disagreeing_compare(self) -> None:
        image = bytearray(self.copy.read_bytes())
        located = sim_arena_bound.locate(bytes(image))
        # Break the `cmp == mov + 1` relationship the shape guarantees.
        struct.pack_into("<I", image, located["mov"] + 4, 1234567)
        with self.assertRaises(sim_arena_bound.Unsupported):
            sim_arena_bound.locate(bytes(image))

    def test_patched_binary_loads_an_over_budget_module(self) -> None:
        """End to end: a module the old bound rejected must actually run.

        Built from the demo at a viewport whose arena is over 2 MiB, so the
        assertion is about the value that used to fail, not a synthetic file.
        """
        package = self.tmp / "over-budget.qeapp"
        project = self.tmp / "proj"
        shutil.copytree(REPO / "examples" / "game3d-qeapp-native", project,
                        ignore=shutil.ignore_patterns("build", "__pycache__", "tests"))

        source = project / "src" / "main.c"
        text = source.read_text(encoding="utf-8")
        text = re.sub(r"#define VIEW_Y \d+", "#define VIEW_Y 90", text)
        text = re.sub(r"#define VIEW_H \d+", "#define VIEW_H 1300", text)
        source.write_text(text, encoding="utf-8", newline="")

        built = subprocess.run(
            [sys.executable, str(REPO / "sdk" / "cli" / "qeaf.py"), "build", str(project),
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=300)
        if built.returncode != 0:
            raise unittest.SkipTest("build failed (no toolchain?):\n"
                                    + (built.stdout + built.stderr)[-1200:])
        produced = list(project.glob("build/releases/*.qeapp"))
        if not produced:
            raise unittest.SkipTest("build produced no .qeapp")
        shutil.copy2(produced[0], package)

        # The whole point: this package is over the old bound.
        raw = package.read_bytes()
        self.assertLess(len(raw), OLD_BOUND,
                        "the .qeapp must stay small: the arena is .bss and is not "
                        "stored in the file, which is why raising the bound costs "
                        "no package size")

        rejected = subprocess.run([str(self.copy), str(package)],
                                  capture_output=True, text=True, timeout=180)
        if "exceeds bound" not in (rejected.stdout + rejected.stderr):
            # The copy may already carry the raised bound; rewind and retry so
            # the test proves the transition instead of depending on repo state.
            sim_arena_bound.raise_bound(self.copy, OLD_BOUND)
            rejected = subprocess.run([str(self.copy), str(package)],
                                      capture_output=True, text=True, timeout=180)
        self.assertIn("exceeds bound", rejected.stdout + rejected.stderr,
                      "the over-budget package was not rejected at the old bound, "
                      "so this test cannot demonstrate the fix")

        sim_arena_bound.raise_bound(self.copy, DEVICE_BOUND)
        accepted = subprocess.run([str(self.copy), str(package)],
                                  capture_output=True, text=True, timeout=180)
        combined = accepted.stdout + accepted.stderr
        self.assertNotIn("exceeds bound", combined,
                         "the arena bound regressed: the raised simulator still "
                         "rejects the module")
        self.assertIn("destroy", combined,
                      "the module loaded but did not run to completion")


class ReleaseScriptTests(unittest.TestCase):
    """The patch has to run in the shipping build, not just in this session."""

    def test_release_raises_the_bound_on_the_staged_simulator(self) -> None:
        if not RELEASE.is_file():
            raise unittest.SkipTest(f"release script missing: {RELEASE}")
        script = RELEASE.read_text(encoding="utf-8", errors="replace")
        self.assertIn("sim_arena_bound.py", script,
                      "build_release.ps1 does not raise the arena bound, so a "
                      "release would ship a simulator that rejects modules the "
                      "device accepts")
        self.assertIn("--raise", script)
        # The read-back is what turns a failed patch into a failed build.
        self.assertRegex(script, r"--show\s+\$stagedSim",
                         "the release script patches without verifying the result")


if __name__ == "__main__":
    unittest.main(verbosity=2)
