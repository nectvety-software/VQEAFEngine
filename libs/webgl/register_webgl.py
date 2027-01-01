"""Run once from the VQEAFEngine root: adds the webgl spec to sdk/tools/vqe.py."""
from pathlib import Path
path = Path("sdk/tools/vqe.py")
text = path.read_text(encoding="utf-8")
if '"webgl",' in text:
    raise SystemExit("webgl is already registered")
marker = '    specs = [\n        spec(\n            "qeaf",'
if text.count(marker) != 1:
    raise SystemExit("unexpected vqe.py layout; add the spec by hand")
entry = '''    specs = [
        spec(
            "webgl",
            "QEAF WebGL-like software 3D",
            "CPU triangle rasterizer with depth buffer and a Rust WebGL-like API.",
            ["qeaf_webgl.h"],
            [("raster", "qeaf_webgl_triangle", "include/qeaf_webgl.h",
              "Depth-tested triangle")],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/WEBGL.md",),
            extra_copy=[("src/webgl.rs", ROOT / "libs" / "webgl" / "rust" / "webgl.rs")],
        ),
        spec(
            "qeaf",'''
path.write_text(text.replace(marker, entry), encoding="utf-8")
print("registered webgl")
