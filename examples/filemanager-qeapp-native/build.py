"""Build neon-files as a native QEAPP module.

Three steps, each one a real compile or link :

  1. VQGraphies (C)  -> ELF64 objects, via the SDK's own zig flags.
  2. libc shim + app -> ELF64 objects.
  3. qenlink         -> one position-independent blob, then qen.build_module.

The point of this script is that VQGraphies does *not* need modifying to run in
a native module: the sandbox gaps are filled from the outside (libc.c) rather
than by editing the library.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
BUILD = HERE / "build"

sys.path.insert(0, str(ROOT))
from sdk.compiler import qen, qenlink  # noqa: E402
from sdk.compiler.qecompile import NATIVE_TARGETS, find_zig  # noqa: E402
from sdk.compiler.vqg import find_vqgraphies  # noqa: E402

# Bundled copy (libs/vqgraphies) first, then VQEAF_VQGRAPHIES / the authoring
# checkout in D:\os-system\LibraryS\VQGraphies.
VQG = find_vqgraphies()


def canonical_arch(name):
    return "arm64" if name == "aarch64" else name

VQG_SOURCES = [
    "engine/vqe.c", "engine/vqe_draw.c", "engine/vqe_path.c",
    "engine/vqe_font.c", "engine/vqe_display.c",
    "src/qeaf.c", "src/qeaf_controls.c", "src/qeaf_overlay.c", "src/qeaf_rs.c",
]

APP_SOURCES = [HERE / "native-src" / "libc.c", HERE / "native-src" / "main.c"]


def flags(arch):
    api = ROOT / "framework" / "application_api"
    common = [
        "-target", NATIVE_TARGETS[arch], "-fPIC", "-ffreestanding",
        "-fno-stack-protector", "-fno-jump-tables", "-O2", "-std=c11",
        "-w",
    ]
    if arch == "arm64":
        common.append("-mstrict-align")
    vqg = ["-I", str(VQG / "include"), "-I", str(VQG / "engine"), "-I", str(VQG)]
    app = ["-I", str(api), "-I", str(VQG / "include"),
           "-I", str(VQG / "engine"), "-I", str(VQG)]
    return common, vqg, app


def compile_one(zig, common, includes, source, obj):
    obj.parent.mkdir(parents=True, exist_ok=True)
    cmd = [zig, "cc"] + common + includes + ["-c", str(source), "-o", str(obj)]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise SystemExit("compile failed: %s\n%s" % (source, proc.stderr[:1500]))
    return str(obj)


def package(module, manifest_data, entry, name):
    """Zip + HMAC-sign the way qecompile does, so the loader accepts it.

    `qeaf package` cannot be used here: it always compiles `src/*.c` when that
    directory exists, and this project deliberately has none (the sources live
    in native-src/ precisely so the packager takes the prebuilt-module branch).
    Signing is the SDK's own `package_signature`, not a reimplementation.
    """
    import zipfile

    from sdk.qeapp.package import package_signature

    entries = {"manifest.json": manifest_data, entry: module}
    for asset in sorted((HERE / "assets").rglob("*")):
        if asset.is_file():
            entries[asset.relative_to(HERE).as_posix()] = asset.read_bytes()

    entries["SIGNATURE"] = package_signature(entries.items()).encode("ascii")

    out = HERE / "build" / "releases" / name
    out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as archive:
        for entry_name, data in sorted(entries.items()):
            archive.writestr(zipfile.ZipInfo(entry_name, (1980, 1, 1, 0, 0, 0)), data)
    return out


def main():
    parser = argparse.ArgumentParser(description="Build neon-files for a QEAF architecture")
    parser.add_argument("--target", choices=("arm64", "aarch64", "x86_64"),
                        help="override the manifest architecture (aarch64 = arm64 alias)")
    args = parser.parse_args()

    manifest_data = (HERE / "manifest.json").read_bytes()
    manifest = json.loads(manifest_data)
    project_arch = canonical_arch(manifest["architecture"][0])
    arch = canonical_arch(args.target) if args.target else project_arch
    entry = "native/%s/app.qen" % arch
    if manifest["architecture"] != [arch] or manifest["entry"] != entry:
        packaged = dict(manifest)
        packaged["architecture"] = [arch]
        packaged["entry"] = entry
        manifest_data = (json.dumps(packaged, indent=2, ensure_ascii=False)
                         + "\n").encode("utf-8")

    zig = find_zig()
    common, vqg_inc, app_inc = flags(arch)
    BUILD.mkdir(parents=True, exist_ok=True)

    print("1/3 VQGraphies -> ELF64 objects (%s)" % arch)
    objects = []
    for src in VQG_SOURCES:
        obj = BUILD / "vqg" / (Path(src).stem + ".o")
        objects.append(compile_one(zig, common, vqg_inc, VQG / src, obj))
    print("    %d objects" % len(objects))

    print("2/3 libc shim + app")
    for src in APP_SOURCES:
        obj = BUILD / "app" / (src.stem + ".o")
        objects.append(compile_one(zig, common, app_inc, src, obj))
    print("    %d objects total" % len(objects))

    print("3/3 link -> .qen")
    try:
        linked = qenlink.link_objects(objects, arch)
    except Exception as exc:
        print("LINK FAILED: %s" % exc)
        return 1

    exports = dict(linked["exports"])
    missing = [n for n in ("create", "start", "stop", "destroy")
               if n not in exports]
    if missing:
        print("missing lifecycle exports: %s" % ", ".join(missing))
        return 1

    module = qen.build_module(
        linked["code"], linked["rodata"], linked["data"],
        linked["bss_size"], linked["exports"], arch=arch,
        min_api=6, abi_version=6, entry_offset=exports["create"])

    errors = qen.validate_module(module, arch)
    if errors:
        print("VALIDATION FAILED:")
        for err in errors:
            print("  " + err)
        return 1

    out = HERE / entry
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(module)

    suffix = "" if arch == project_arch else "-" + arch
    pkg = package(module, manifest_data, entry, "neon-files%s.qeapp" % suffix)

    print("OK")
    print("  code    %7d bytes" % len(linked["code"]))
    print("  rodata  %7d bytes" % len(linked["rodata"]))
    print("  data    %7d bytes" % len(linked["data"]))
    print("  bss     %7d bytes  (arena limit 268435456)" % linked["bss_size"])
    print("  exports %7d" % len(linked["exports"]))
    print("  module  %7d bytes -> %s" % (len(module), out.relative_to(HERE)))
    print("  package %7d bytes -> %s" % (pkg.stat().st_size, pkg.relative_to(HERE)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
