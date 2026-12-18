"""Verify the staged VQEAFEngine product before producing its installer."""
from __future__ import annotations

import copy
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

import pefile


def regenerate_design(project: Path) -> None:
    """Rewrite design/ui.json -> src/ui_design.c/h using the repo generator."""
    repo = Path(__file__).resolve().parents[2]
    if str(repo / "app") not in sys.path:
        sys.path.insert(0, str(repo / "app"))
    from widgets import ui_design_model as model  # noqa: PLC0415

    path = project / "design" / "ui.json"
    design = model.normalise_design(
        json.loads(path.read_text(encoding="utf-8")), "Verify")
    model.save_design(path, design)
    model.write_export(design, project)



def require(path: Path) -> Path:
    if not path.is_file():
        raise SystemExit(f"Missing VQEAFEngine release file: {path}")
    return path


def main() -> int:
    stage = Path(sys.argv[1]).resolve()
    ide = require(stage / "VQEAFEngine.exe")
    python = require(stage / "runtime/VQEAFPython.exe")
    cli = require(stage / "sdk/cli/qeaf.py")
    vqea_cli = require(stage / "sdk/cli/vqea.py")
    zig = require(stage / "sdk/toolchain/zig/zig.exe")
    sim = require(stage / "build/qeapp-simulator/qeaf-sim.exe")
    api_header = require(stage / "framework/application_api/qeaf_api.h").read_text(
        encoding="utf-8", errors="replace")
    abi_header = require(stage / "framework/application_api/qeaf_native_abi.h").read_text(
        encoding="utf-8", errors="replace")
    material_header = require(stage / "framework/application_api/qeaf_material.h").read_text(
        encoding="utf-8", errors="replace")
    game_header = require(stage / "framework/application_api/qeaf_game.h").read_text(
        encoding="utf-8", errors="replace")
    timer_header = require(stage / "framework/application_api/qeaf_time.h").read_text(
        encoding="utf-8", errors="replace")
    storage_header = require(stage / "framework/application_api/qeaf_storage.h").read_text(
        encoding="utf-8", errors="replace")
    render_header = require(stage / "framework/render/qeaf_render.h").read_text(
        encoding="utf-8", errors="replace")
    soft_header = require(stage / "framework/render/backend_soft.h").read_text(
        encoding="utf-8", errors="replace")
    gpu_header = require(stage / "framework/render/backend_gpu.h").read_text(
        encoding="utf-8", errors="replace")
    qen = require(stage / "sdk/compiler/qen.py").read_text(
        encoding="utf-8", errors="replace")
    require(stage / "template_qeapp/manifest.json")
    require(stage / "template_qeapp_native/manifest.json")
    require(stage / "template_qeapp_rust/manifest.json")
    require(stage / "template_qeapp_rust/src/main.rs")
    require(stage / "template_qeapp_rust/packaging/package.json")

    font_root = stage / "app/resources/fonts"
    font_faces = sorted(font_root.rglob("*.ttf"))
    font_licenses = sorted(font_root.rglob("OFL.txt")) + sorted(font_root.rglob("UFL.txt"))
    # 15 families in the catalogue: 45 logical faces backed by 42 data files
    # (Noto Sans Cuneiform has Regular only), one licence file per family.
    if len(font_faces) != 42 or len(font_licenses) != 15:
        raise SystemExit(
            f"Bundled font set is incomplete: {len(font_faces)} faces, "
            f"{len(font_licenses)} licences"
        )
    require(font_root / "Google_Sans_Flex/static/GoogleSansFlex_36pt-Regular.ttf")

    # The bundled core must be the current QEAF native ABI v6 line, not an
    # older v2-v5-only SDK that happens to build the sample project. The
    # Material helper header is part of the contract because it is what makes
    # text large and components consistent.
    for label, text, token in (
        ("qeaf_api.h", api_header, "qeaf_app_api_v6"),
        ("qeaf_api.h", api_header, "qeaf_app_api_v7"),
        ("qeaf_api.h", api_header, "qeaf_now_ms_fn"),
        ("qeaf_api.h", api_header, "qeaf_draw_text_ex_fn"),
        ("qeaf_native_abi.h", abi_header, "QEAPP_IMPORT_API_V6"),
        ("qeaf_native_abi.h", abi_header, "QEAPP_IMPORT_API_V7"),
        ("qeaf_native_abi.h", abi_header, "on_tick"),
        ("qeaf_time.h", timer_header, "qeaf_time_steps_add"),
        ("qeaf_storage.h", storage_header, "qeaf_storage_write_text"),
        ("qeaf_material.h", material_header, "qeaf_md_app_bar"),
        ("qeaf_game.h", game_header, "qeaf_app_api_v6"),
        ("qeaf_game.h", game_header, "qeaf_g_tick"),
        ("qeaf_game.h", game_header, "qeaf_g_atlas_init"),
        ("qeaf_game.h", game_header, "qeaf_g_scene_update"),
        ("qeaf_game.h", game_header, "qeaf_g_box_hits_map"),
        ("qeaf_game.h", game_header, "qeaf_g_resolve_solids"),
        ("qeaf_render.h", render_header, "qeaf_render_backend"),
        ("qeaf_render.h", render_header, "qeaf_render_target"),
        ("backend_soft.h", soft_header, "qeaf_soft_backend_make"),
        ("backend_gpu.h", gpu_header, "qeaf_gpu_backend_make"),
        ("qen.py", qen, "IMPORT_API_V6"),
        ("qen.py", qen, "IMPORT_API_V7"),
    ):
        if token not in text:
            raise SystemExit(f"Staged core is not ABI v6 capable: {token} missing from {label}")

    # The game layer must be freestanding: a .qen links with qenlink, which
    # rejects undefined symbols, so a libc include would break every game build.
    for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(", "printf("):
        if banned in game_header:
            raise SystemExit(f"qeaf_game.h is not freestanding: found {banned}")

    # VQEAFEngine is the QEAPP-only fork: none of the VXP/MRE toolchain may ship.
    forbidden = ("engine", "template_blank", "arm-toolchain", "w64devkit")
    leaked_layout = [name for name in forbidden if (stage / name).exists()]
    if leaked_layout:
        raise SystemExit("VXP toolchain leaked into VQEAFEngine release: " + ", ".join(leaked_layout))

    pe = pefile.PE(str(ide), fast_load=True)
    if pe.OPTIONAL_HEADER.Subsystem != pefile.SUBSYSTEM_TYPE["IMAGE_SUBSYSTEM_WINDOWS_GUI"]:
        raise SystemExit("VQEAFEngine.exe is not a Windows GUI executable")

    private_pem = re.compile(
        rb"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----\r?\n"
        rb"[A-Za-z0-9+/=\r\n]{64,}"
        rb"-----END (?:RSA |EC |OPENSSH )?PRIVATE KEY-----"
    )
    for candidate in stage.rglob("*"):
        if not candidate.is_file() or candidate.stat().st_size > 2_000_000:
            continue
        try:
            if private_pem.search(candidate.read_bytes()):
                raise SystemExit(f"Private key material found in release: {candidate.relative_to(stage)}")
        except OSError:
            continue

    env = dict(os.environ)
    env.update({"VQEAF_SDK": str(cli), "ZIG": str(zig), "PYTHONIOENCODING": "utf-8"})
    # Release verification must be reproducible on a clean machine. The image
    # library is discovered from a developer's VQEAFOS checkout, so pin it off:
    # the .vqea probe below is about the container, not about whether this
    # machine happens to have the OS assets.
    env["VQEAF_ASSET_LIBRARY"] = ""
    env["VQEAF_VQEA_MAX_ENTRIES"] = ""
    probe = subprocess.run(
        [str(python), str(cli), "version"],
        capture_output=True, text=True, timeout=60, env=env,
    )
    if probe.returncode != 0 or "VQEAF SDK" not in probe.stdout:
        raise SystemExit("Packaged Python host failed the qeaf CLI probe: "
                         + (probe.stdout + probe.stderr)[-300:])

    with tempfile.TemporaryDirectory(prefix="vqeafengine-qeapp-") as temp_dir:
        project = Path(temp_dir) / "NativeProbe"
        shutil.copytree(stage / "template_qeapp_native", project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        build = subprocess.run(
            [str(python), str(cli), "build", str(project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=600, env=env, cwd=str(project),
        )
        if build.returncode != 0:
            raise SystemExit("Packaged QEAPP build failed: "
                             + (build.stdout + build.stderr)[-500:])
        manifest = json.loads((project / "packaging/package.json").read_text(encoding="utf-8"))
        project_manifest = json.loads((project / "manifest.json").read_text(encoding="utf-8"))
        if project_manifest["architecture"] != ["arm64"]:
            raise SystemExit("Packaged template must target arm64 for the phone; got "
                             + repr(project_manifest["architecture"]))
        package = project / "build" / "releases" / (manifest["name"] + "-x86_64.qeapp")
        if not package.is_file():
            raise SystemExit("Packaged QEAPP build produced no x86_64 .qeapp artifact")
        # The shipped simulator must carry the Redmi Note 7 Pro (violet) device
        # VM, not just the old canvas-only host driver.
        run = subprocess.run(
            [str(sim), str(package), "--device", "violet"],
            capture_output=True, text=True, timeout=120, env=env,
        )
        if (run.returncode != 0
                or "lifecycle: create start pause resume stop destroy" not in run.stdout
                or "device: Redmi Note 7 Pro (violet) panel=1080x2340 "
                   "canvas=720x1560 format=XRGB8888" not in run.stdout
                or "framebuffer: 720x1560" not in run.stdout):
            raise SystemExit("Packaged qeaf-sim device VM failed: "
                             + (run.stdout + run.stderr)[-500:])
        shapes = re.search(r"material shapes: (\d+)", run.stdout)
        if shapes is None or int(shapes.group(1)) <= 0:
            raise SystemExit("Packaged simulator did not execute v6 Material shapes: "
                             + (run.stdout + run.stderr)[-500:])

        # The template paints the generated design, not a hardcoded screen, and
        # a multi-screen design must page. This specific shape is the one that
        # exposed the .rodata relocation bug: `static const char *names[]` in
        # vqeaf_design_screen_name was stored off by len(code), so the sim
        # segfaulted the moment it asked for a screen name. One screen masked
        # it because the bad read landed in zeroed padding.
        design_path = project / "design" / "ui.json"
        design = json.loads(design_path.read_text(encoding="utf-8"))
        if not design.get("screens"):
            raise SystemExit("Template design/ui.json has no screens")
        second = copy.deepcopy(design["screens"][0])
        second["name"] = "Screen2"
        second["title"] = "Screen 2"
        # A clone that only differs by name paints the same bytes, so the
        # framebuffer hash could not prove the repaint. Change the background
        # and every label so screen 2 is unmistakably a different frame.
        second["background"] = "#0B1F3A"
        second["light"] = False
        for component in second.get("components", []):
            if component.get("type") == "Label":
                # Keep the fixture text short: labels do not wrap, so prefixing
                # the original line would overflow the card and clip at the
                # canvas edge. Short replacements still differ per label.
                component["text"] = ("Màn hình 2"
                                     if component.get("text") else component.get("text"))
            elif component.get("type") == "AppBar":
                component["title"] = "Screen 2"
        design["screens"].append(second)
        design_path.write_text(json.dumps(design, ensure_ascii=False, indent=2) + "\n",
                               encoding="utf-8")
        regenerate_design(project)
        build2 = subprocess.run(
            [str(python), str(cli), "build", str(project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=600, env=env, cwd=str(project),
        )
        if build2.returncode != 0:
            raise SystemExit("Two-screen QEAPP build failed: "
                             + (build2.stdout + build2.stderr)[-500:])
        # Touch coordinates are the device panel space (1080x2340), not the
        # canvas: the runtime scales the panel down to 720x1560. Tapping the
        # lower-right corner of the panel must reach the pager strip AND the
        # right half, which is the only way to switch to screen 2.
        def run_sim(touches: str | None) -> subprocess.CompletedProcess:
            args = [str(sim), str(package), "--device", "violet"]
            if touches:
                args += ["--touches", touches]
            return subprocess.run(args, capture_output=True, text=True,
                                  timeout=120, env=env)

        first = run_sim(None)
        if first.returncode != 0:
            raise SystemExit(f"Two-screen run crashed (exit {first.returncode}): "
                             + (first.stdout + first.stderr)[-500:])
        paged = run_sim("840,1950,1")
        if paged.returncode != 0:
            raise SystemExit(f"Two-screen run crashed (exit {paged.returncode}): "
                             + (paged.stdout + paged.stderr)[-500:])
        names = re.findall(r"^\s*(Screen\d+)\s*$", paged.stdout, re.MULTILINE)
        if len(set(names)) < 2 or "Screen2" not in names:
            raise SystemExit("Two-screen design did not switch pages; saw "
                             f"{names or 'no screen log'}: "
                             + (paged.stdout + paged.stderr)[-500:])
        hash_of = lambda out: (re.search(r"framebuffer: \d+x\d+ hash=(0x[0-9a-f]+)", out)
                               or [None, ""])[1]
        if hash_of(first.stdout) == hash_of(paged.stdout):
            raise SystemExit("Page switch repainted nothing: the framebuffer hash "
                             "is identical before and after the tap")

        # The device package must be arm64, and it must be the package the
        # .vqea below wraps. The simulator above deliberately ran the x86_64
        # build of the same source; this build is the phone artifact.
        arm_build = subprocess.run(
            [str(python), str(cli), "build", str(project), "--config", "release",
             "--target", "arm64"],
            capture_output=True, text=True, timeout=600, env=env, cwd=str(project),
        )
        if arm_build.returncode != 0:
            raise SystemExit("Packaged arm64 QEAPP build failed: "
                             + (arm_build.stdout + arm_build.stderr)[-500:])
        arm_package = project / "build" / "releases" / (manifest["name"] + ".qeapp")
        if not arm_package.is_file():
            raise SystemExit("Packaged arm64 build produced no .qeapp artifact")
        with zipfile.ZipFile(arm_package) as archive:
            arm_manifest = json.loads(archive.read("manifest.json"))
            arm_module = archive.read(arm_manifest["entry"])
        if arm_manifest["architecture"] != ["arm64"] or \
                arm_manifest["entry"] != "native/arm64/app.qen":
            raise SystemExit("Packaged arm64 manifest is wrong: "
                             + repr(arm_manifest["architecture"]) + " "
                             + arm_manifest["entry"])
        if arm_module[10] != 6 or arm_module[11] != 1:
            raise SystemExit("Packaged arm64 module header is not ABI v6/arch 1: "
                             "abi=%d arch=%d" % (arm_module[10], arm_module[11]))

        # The advanced bundle must be produced by the packaged compiler, not
        # just exist as source, and its embedded .qeapp must still validate.
        bundle = Path(temp_dir) / "verify-bundle.vqea"
        vqea = subprocess.run(
            [str(python), str(vqea_cli), "build", str(project), "--config", "release",
             "--sdk", str(cli), "--no-build", "--no-library",
             "--output", str(bundle)],
            capture_output=True, text=True, timeout=120, env=env, cwd=str(project),
        )
        if vqea.returncode != 0:
            raise SystemExit("Packaged .vqea build failed: "
                             + (vqea.stdout + vqea.stderr)[-500:])
        check = subprocess.run(
            [str(python), str(vqea_cli), "validate", str(bundle)],
            capture_output=True, text=True, timeout=60, env=env, cwd=str(project),
        )
        if check.returncode != 0 or "VQEA valid" not in check.stdout:
            raise SystemExit("Packaged .vqea validation failed: "
                             + (check.stdout + check.stderr)[-500:])

        # The game engine has to prove itself end to end, not just exist as a
        # header: build the shipped demo with the packaged compiler, run it on
        # the packaged simulator, and require that input actually moved the
        # player and repainted the framebuffer. A static header would pass every
        # other check in this file.
        game_src = require(stage / "examples/game-qeapp-native/manifest.json").parent
        game_manifest = json.loads(
            (game_src / "manifest.json").read_text(encoding="utf-8"))
        if game_manifest["architecture"] != ["arm64"]:
            raise SystemExit("Ship game demo must default to arm64 for the phone; got "
                             + repr(game_manifest["architecture"]))
        game_project = Path(temp_dir) / "GameProbe"
        shutil.copytree(game_src, game_project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        game_build = subprocess.run(
            [str(python), str(cli), "build", str(game_project), "--config", "release",
             "--target", "x86_64"],
            capture_output=True, text=True, timeout=600, env=env,
            cwd=str(game_project),
        )
        if game_build.returncode != 0:
            raise SystemExit("Game demo build failed: "
                             + (game_build.stdout + game_build.stderr)[-500:])
        game_pkg = (game_project / "build" / "releases"
                    / "vqeaf-game-demo-x86_64.qeapp")
        if not game_pkg.is_file():
            raise SystemExit("Game demo build produced no .qeapp artifact")

        def run_game(touches: str | None) -> subprocess.CompletedProcess:
            args = [str(sim), str(game_pkg), "--device", "violet"]
            if touches:
                args += ["--touches", touches]
            return subprocess.run(args, capture_output=True, text=True,
                                   timeout=120, env=env)

        idle = run_game(None)
        if idle.returncode != 0 or "Game demo v6: start" not in idle.stdout:
            raise SystemExit("Game demo failed to start: "
                             + (idle.stdout + idle.stderr)[-500:])
        if "input delivered: 0" not in idle.stdout:
            raise SystemExit("Game demo reported input it never received")
        idle_hash = hash_of(idle.stdout)
        if not idle_hash:
            raise SystemExit("Game demo run produced no framebuffer hash")

        # 40 taps on the right arrow of the on-screen d-pad, in panel
        # coordinates (1080x2340 = canvas * 1.5). The clock must advance one
        # step per event, which is the whole substitute for a real ticker.
        walked = run_game(";".join(["330,2145,1"] * 40))
        if walked.returncode != 0:
            raise SystemExit("Game demo crashed under input: "
                             + (walked.stdout + walked.stderr)[-500:])
        if "input delivered: 40" not in walked.stdout:
            raise SystemExit("Simulator did not deliver all 40 touches to the game")
        steps = re.search(r"final coins \d+ steps (\d+)", walked.stdout)
        if steps is None or int(steps.group(1)) != 40:
            raise SystemExit("Game engine did not tick once per input event: "
                             + (walked.stdout + walked.stderr)[-500:])
        if hash_of(walked.stdout) == idle_hash:
            raise SystemExit("Game demo repainted nothing after 40 input events")
        if re.search(r"call timeout: [1-9]", walked.stdout):
            raise SystemExit("Game engine exceeded its per-call budget")

        # A jump must be reported by the game itself, not inferred from pixels.
        jumped = run_game("852,2145,1;852,2145,0")
        if "jump at x=" not in jumped.stdout:
            raise SystemExit("Game demo never accepted a jump: "
                             + (jumped.stdout + jumped.stderr)[-500:])

        # Every blit the engine issues must address inside its own sheet; a
        # corrupt atlas pointer shows up as a denied decision or a crash.
        if "denied decisions: 0" not in walked.stdout:
            raise SystemExit("Game demo triggered a denied runtime decision")

    gui_env = dict(os.environ)
    gui_env["QT_QPA_PLATFORM"] = "offscreen"
    # The frozen shell quits right after MainWindow construction when this is
    # set. If a module such as frame_simulator_qt was not bundled, PyInstaller
    # shows an error dialog and never reaches the smoke exit -> timeout -> fail.
    gui_env["VQEAFENGINE_SMOKE_EXIT"] = "1"
    with tempfile.TemporaryDirectory(prefix="vqeafengine-smoke-") as smoke_dir:
        smoke_file = Path(smoke_dir) / "default-projects.txt"
        gui_env["VQEAFENGINE_SMOKE_FILE"] = str(smoke_file)
        try:
            gui = subprocess.run(
                [str(ide)], env=gui_env, capture_output=True, text=True, timeout=30,
            )
        except subprocess.TimeoutExpired as exc:
            raise SystemExit(
                "Frozen GUI never reached its smoke exit; "
                "check for a PyInstaller 'No module named' dialog"
            ) from exc
        if gui.returncode != 0:
            raise SystemExit(
                f"Frozen GUI smoke start failed (exit {gui.returncode}): "
                + (gui.stdout + gui.stderr)[-500:]
            )
        if not smoke_file.is_file():
            raise SystemExit("Frozen GUI smoke did not report product markers")
        markers = json.loads(smoke_file.read_text(encoding="utf-8"))
        default_dir = markers["default_projects_dir"]
        if not default_dir.endswith("VQEAF Projects"):
            raise SystemExit(f"Wrong default projects directory in frozen GUI: {default_dir}")
        if markers["run_target"] != "Run Máy ảo VQEAF":
            raise SystemExit(f"Wrong VM run target in frozen GUI: {markers['run_target']}")
        if markers["vm_window"] != "VqeafVmWindow":
            raise SystemExit(f"Wrong VM window class in frozen GUI: {markers['vm_window']}")
        if markers.get("fonts_missing"):
            raise SystemExit("Frozen GUI could not register bundled fonts: "
                             + ", ".join(markers["fonts_missing"]))
        if len(set(markers.get("fonts_loaded", []))) < 6:
            raise SystemExit("Frozen GUI registered too few bundled font families: "
                             + repr(markers.get("fonts_loaded")))
        if markers.get("app_icon_null"):
            raise SystemExit("Frozen GUI did not load the bundled application icon")
        if not any(w >= 256 and h >= 256 for w, h in markers.get("app_icon_sizes", [])):
            raise SystemExit("Frozen GUI application icon has no 256px face: "
                             + repr(markers.get("app_icon_sizes")))

    print(json.dumps({
        "product": "VQEAFEngine",
        "gui_subsystem": "WINDOWS_GUI",
        "layout": "QEAPP-only",
        "no_vxp_toolchain": True,
        "private_keys_in_release": 0,
        "qeapp_cli_probe": "OK",
        "core_abi": "v6 (qeaf_app_api_v6 + qeaf_material.h)",
        "qeapp_build_probe": ".qeapp",
        "vqea_build_probe": ".vqea",
        "bundled_fonts": len(font_faces),
        "qeaf_sim_probe": "OK (Redmi Note 7 Pro / violet)",
        "default_projects_dir": default_dir,
        "vm_run_target": markers["run_target"],
        "vm_window_class": markers["vm_window"],
        "gui_startup_probe": "OK (frozen smoke exit after MainWindow)",
    }, ensure_ascii=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
