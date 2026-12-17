"""Build the bisection probe at a chosen level and run it in the simulator.

Each level adds one layer of the real app. The first level that exits 139 is
the layer that faults.
"""
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BUILD = HERE / "build"
SIM = ROOT / "build" / "qeapp-simulator" / "qeaf-sim.exe"

sys.path.insert(0, str(ROOT))
from sdk.compiler import qen, qenlink  # noqa: E402
from sdk.compiler.qecompile import NATIVE_TARGETS, find_zig  # noqa: E402
from sdk.compiler.vqg import find_vqgraphies  # noqa: E402

VQG = find_vqgraphies()

VQG_SOURCES = [
    "engine/vqe.c", "engine/vqe_draw.c", "engine/vqe_path.c",
    "engine/vqe_font.c", "engine/vqe_display.c",
    "src/qeaf.c", "src/qeaf_controls.c", "src/qeaf_overlay.c", "src/qeaf_rs.c",
]


def cc(zig, includes, source, obj, extra):
    obj.parent.mkdir(parents=True, exist_ok=True)
    cmd = [zig, "cc", "-target", NATIVE_TARGETS["x86_64"], "-fPIC",
           "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
           "-O2", "-std=c11", "-w"] + includes + extra + [
           "-c", str(source), "-o", str(obj)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode:
        raise SystemExit("compile %s\n%s" % (source, p.stderr[:1200]))
    return str(obj)


def build(level, src_name=None, define="PROBE_LEVEL"):
    zig = find_zig()
    api = ROOT / "framework" / "application_api"
    inc = ["-I", str(api), "-I", str(VQG / "include"),
           "-I", str(VQG / "engine"), "-I", str(VQG)]
    objs = []
    vqg_objs = BUILD / "vqg"
    for src in VQG_SOURCES:
        objs.append(cc(zig, ["-I", str(VQG / "include"),
                             "-I", str(VQG / "engine"), "-I", str(VQG)],
                       VQG / src, vqg_objs / (Path(src).stem + ".o"), []))
    objs.append(cc(zig, inc, HERE.parent / "native-src" / "libc.c",
                   BUILD / "app" / "libc.o", []))
    objs.append(cc(zig, inc, HERE / (src_name or "probe.c"),
                   BUILD / "app" / ("%s%d.o" % ((src_name or "probe")[:-2], level)),
                   ["-D%s=%d" % (define, level)]))

    linked = qenlink.link_objects(objs, "x86_64")
    exports = dict(linked["exports"])
    for need in ("create", "start", "stop", "destroy"):
        if need not in exports:
            raise SystemExit("missing export " + need)
    module = qen.build_module(
        linked["code"], linked["rodata"], linked["data"],
        linked["bss_size"], linked["exports"], arch="x86_64",
        min_api=6, abi_version=6, entry_offset=exports["create"])
    errs = qen.validate_module(module, "x86_64")
    if errs:
        raise SystemExit("invalid: " + "; ".join(errs))
    return module, linked


def package(module, out, level=1):
    """Zip + HMAC-sign exactly the way qecompile does, so the loader accepts it."""
    from sdk.qeapp.package import package_signature
    entries = {
        "manifest.json": MANIFEST.encode("utf-8"),
        "native/x86_64/app.qen": module,
        "assets/icon.rgba": ICON.read_bytes(),
    }
    if level >= 9 or WITH_TTF:
        entries["assets/Montserrat-Medium.ttf"] = TTF.read_bytes()
    entries["SIGNATURE"] = package_signature(entries.items()).encode("ascii")
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.exists():
        out.unlink()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        for name, data in sorted(entries.items()):
            z.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data)
    return out


MANIFEST = """{
  "format": "qeapp",
  "format_version": 2,
  "abi_version": 6,
  "runtime": "native",
  "id": "org.vqeaf.neon-probe",
  "name": "Neon Probe",
  "version": "1.0.0",
  "description": "bisection probe",
  "publisher": "Qeafivels Software",
  "author": "VQEAF SDK",
  "entry": "native/x86_64/app.qen",
  "icon": "assets/icon.rgba",
  "font": "roboto",
  "min_os": "0.2.0",
  "architecture": ["x86_64"],
  "permissions": ["ui.display", "input.receive", "storage.read"],
  "dependencies": [],
  "signature": null
}
"""

ICON = HERE.parent / "assets" / "icon.rgba"
TTF = HERE.parent / "assets" / "Montserrat-Medium.ttf"
WITH_TTF = True


def main():
    args = sys.argv[1:] or [str(n) for n in range(1, 9)]
    for arg in args:
        gated = arg.startswith("g")
        level = int(arg[1:] if gated else arg)
        module, linked = build(level,
                               "main_gated.c" if gated else None,
                               "PROBE_CLIP" if gated else "PROBE_LEVEL")
        out = BUILD / ("probe%s%s%d.qeapp" % ("g" if gated else "", "" if gated else "", level))
        package(module, out, level)
        p = subprocess.run([str(SIM), str(out)], capture_output=True, text=True)
        logs = [ln.strip() for ln in p.stdout.splitlines()
                if ln.strip().startswith("P ")]
        last = logs[-1] if logs else "<none>"
        print("%s%-3d exit %-4d bss %-8d code %-7d exports %-4d  last=%-16s %s"
              % ("G" if gated else "L", level, p.returncode, linked["bss_size"], len(linked["code"]),
                 len(linked["exports"]), last,
                 "OK" if p.returncode == 0 else "FAIL"))
        if p.returncode != 0 and p.stdout:
            print("    stdout tail: " + p.stdout.strip().splitlines()[-1])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
