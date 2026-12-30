"""Builds VQG City Drive: C++ OpenCity graphics engine -> app.qen (zig c++ +
SDK qenlink), then packages it as a signed .vqg with the SDK compiler.
The SDK itself compiles only src/*.c and *.rs, so this project takes the
prebuilt module at the manifest entry.

    python build.py [--target arm64|x86_64] [--config release|debug] [--sdk PATH]
"""
import argparse
import json
import subprocess
import tempfile
from pathlib import Path

from compiler.qecompile import load_compiler

ROOT = Path(__file__).resolve().parent
ABI = 7


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", choices=("arm64", "x86_64"), default="arm64")
    ap.add_argument("--config", choices=("release", "debug"), default="release")
    ap.add_argument("--sdk")
    ap.add_argument("--protect", action="store_true",
                    help="Seal the module (ChaCha20 + SipHash) with the SDK qenseal")
    args = ap.parse_args()
    compiler, sdk_path = load_compiler(args.sdk)
    qen, qenlink = compiler.load_qen(), compiler.load_qenlink()
    api = sdk_path.parents[2] / "framework" / "application_api"
    flags = ["-target", compiler.NATIVE_TARGETS[args.target], "-std=c++17", "-O2",
             "-fPIE", "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
             "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
             "-fno-math-errno", "-I", str(ROOT / "src"), "-I", str(ROOT / "game"),
             "-I", str(api)]
    if args.target == "arm64":
        flags.append("-mstrict-align")
    else:
        flags += ["-include", str(ROOT / "src" / "hidden.h")]
    zig = compiler.find_zig()
    with tempfile.TemporaryDirectory() as temp:
        objects = []
        for src in sorted((ROOT / "game").glob("*.cpp")) + sorted((ROOT / "src").glob("*.cpp")):
            obj = Path(temp) / (src.stem + ".o")
            subprocess.run([zig, "c++", *flags, "-c", str(src), "-o", str(obj)], check=True)
            objects.append(obj)
        if args.protect:
            module = compiler.load_qenseal().seal_objects(
                qen, qenlink, zig, args.target, ABI, objects, Path(temp))
        else:
            linked = qenlink.link_objects(objects, args.target)
            module = qen.build_module(linked["code"], linked["rodata"], linked["data"],
                                      linked["bss_size"], linked["exports"], arch=args.target,
                                      min_api=ABI, abi_version=ABI,
                                      entry_offset=linked["entry_offset"])
    out = ROOT / "native" / args.target / "app.qen"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(module)
    print("module: %s (%d bytes)" % (out, len(module)))
    return compiler.main(["--project", str(ROOT), "--config", args.config,
                          "--target", args.target, "--sdk", str(sdk_path)])


if __name__ == "__main__":
    raise SystemExit(main())
