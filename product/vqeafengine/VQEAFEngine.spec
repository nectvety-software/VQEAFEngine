# -*- mode: python ; coding: utf-8 -*-
"""PyInstaller recipe for the VQEAFEngine product (QEAPP-only fork of the VXPEngine UI)."""
from pathlib import Path
from PyInstaller.utils.hooks import collect_all
import os

ROOT = Path(SPECPATH).resolve().parents[1]
APP = Path(os.environ.get(
    "VQEAFENGINE_OVERLAY_DIR",
    str(ROOT / "product" / "vqeafengine" / "build" / "app"),
))
qta_datas, qta_binaries, qta_hidden = collect_all("qtawesome")

ICON = ROOT / "product" / "vqeafengine" / "assets" / "ic_vqeafengine.ico"
a = Analysis(
    [str(APP / "main.py")],
    pathex=[str(APP), str(ROOT / "simulator"), str(ROOT / "tools")],
    binaries=qta_binaries,
    datas=[
        (str(APP / "vendor/terra/ui/resources"), "vendor/terra/ui/resources"),
        (str(APP / "vendor/terra/sheets"), "vendor/terra/sheets"),
        (str(APP / "resources"), "resources"),
        (str(APP / "os_assets"), "os_assets"),
        (str(APP / "vendor/vpe_pixel/style"), "vendor/vpe_pixel/style"),
        (str(APP / "vendor/vpe_pixel/library"), "vendor/vpe_pixel/library"),
        (str(APP / "vendor/vpe_pixel/tools"), "vendor/vpe_pixel/tools"),
        *[(str(p), "vendor/vpe_pixel/vpx_editor")
          for p in sorted((APP / "vendor/vpe_pixel/vpx_editor").glob("*.py"))],
        (str(APP / "vendor/vpe_pixel/library-manifest.json"), "vendor/vpe_pixel"),
        (str(APP / "vendor/vpe_pixel/tools-manifest.json"), "vendor/vpe_pixel"),
        *qta_datas,
    ],
    hiddenimports=[*qta_hidden, "verify_core", "frame_simulator_qt", "vqeaf_touch",
                   "live_design_sync"],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[str(ROOT / "packaging" / "windows" / "qt_runtime_hook.py")],
    excludes=["tkinter", "unittest", "pip", "setuptools"],
    noarchive=False,
    optimize=1,
)
pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name="VQEAFEngine",
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    console=False,
    disable_windowed_traceback=False,
    argv_emulation=False,
    target_arch=None,
    codesign_identity=None,
    entitlements_file=None,
    icon=str(ICON),
    contents_directory="app",
)

coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=False,
    upx_exclude=[],
    name="VQEAFEngine",
)
