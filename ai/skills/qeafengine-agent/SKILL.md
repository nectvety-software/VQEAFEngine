---
name: qeafengine-agent
description: Develop, inspect, validate, run and document VQEAFEngine QEAPP native apps (C and Rust), the Python QEAF SDK, the Rust tooling crates (vqeaf), and the header-only game layers. Use for .qeapp/.qen ABI v6 (default) and v7 (timer/storage on LinuxViolet), Material UI, per-app font selection from fonts/font_catalog.json, 720x1560 canvas, qeaf-sim v6 runtime, package signatures, touch input, framebuffer proof, .vqea bundles, and the VQEAF virtual device. Never use MRE/VXP/VXPEmu.
---

# QEAFEngine Agent

Workspace: `D:\desktop-webapps\VQEAFEngine`.

Read `PROMPT.md` for the operating contract and `SKILLS.md` for recipes. For the
current repository state, `crates/README.md`, `sdk/cli/README.md` and
`docs/README.md` are the source of truth.

## Default route

For a new QEAPP native app:

`manifest.json → src/main.c or src/main.rs → .qen ABI v6 (or v7) → .qeapp (signed) → qeaf.py validate → qeaf.py simulate (v6) / qeaf-run-host (v7)`

For product changes:

`product/vqeafengine/` overlay, `sdk/` or `crates/`, never edit `app/` directly
for VQEAFEngine-specific behaviour.

## Required rules

1. Target the QEAPP canvas **720×1560**, format version 2. Default to **ABI v6**; use **ABI v7** only when the app needs `now_ms`, `on_tick` or app-private storage, and run it on LinuxViolet rather than the v6-only qeaf-sim.
2. There is no MRE/VXP layer. Do not mention or invoke `.vxp`, VXPEmu, `coremre`,
   ARM GCC or S30+ tools.
3. Validate a package with `qeaf.py validate` before executing it.
4. The package HMAC is a development key, not publisher authentication.
   LinuxViolet's `qeaf-install`/`qeaf-run` do not verify HMAC or Ed25519; the
   SDK/IDE is the signature gate. A directly-run `.vqea` only checks that
   `SIGNATURE` is 64 hex and the payload SHA-256 matches.
5. The host runtime is the prebuilt Windows x86_64 `qeaf-sim.exe`; do not claim
   arm64 execution on the host. The phone runtime is aarch64 only.
6. `qeaf-sim --touches` takes **panel** coordinates (1080×2340); app
   `on_input()` receives **canvas** coordinates (720×1560). Panel = canvas × 1.5.
7. Prove UI work with a real `.qeapp` run: lifecycle log, pixel hash and a
   screenshot or raw framebuffer. A static code review is not a runtime PASS.
8. `manifest.font` is **design/SDK metadata**, not a runtime font selector:
   LinuxViolet and `qeaf-sim` render the built-in 8×8 ASCII face and never read
   it. Never hardcode a `.ttf` path and never assume the IDE font equals the app
   font. The SDK validates the id; an app that needs a TTF must ship it and
   render it itself (VQGraphies). Do not use a host hash change to prove font
   selection.
9. There is no `rust/` engine and no `qeaf-engine.exe`/`qeaf-sdk.exe`. Runtime is
   `qeaf-sim`; Python SDK is `sdk/cli/qeaf.py`; Rust tooling is `crates/`.
10. Keep hot paths bounded; the app runtime is immediate-mode and
    allocation-light.
11. Preserve unknown manifest keys and existing project files when editing.
12. Do not commit/push, do not touch signing keys, and do not reset unrelated
    working-tree changes unless asked.

## Key references

- `sdk/cli/README.md` — Python SDK: create, build, validate, simulate, Rust apps.
- `crates/README.md` — Rust tooling workspace and `vqeaf` binary.
- `sdk/rust/` — `no_std` Rust API used inside `.qen` apps.
- `docs/README.md` — documentation index.
- `docs/VM.md` — virtual device, simulator, touch bridge, screenshots.
- `docs/UI_DESIGNER.md` — designer and live sync.
- `docs/FONTS.md` — font catalog, `manifest.font`, per-app selection, licensing.
- `docs/GAME_ENGINE.md` — `qeaf_game.h` 2D layer.
- `docs/GAME_3D.md` — `qeaf_game3d.h` 2.5D/3D layer.
- `docs/VQEA_FORMAT.md` — `.vqea` distribution container.
- `docs/OS_ALIGNMENT.md` — what LinuxViolet's `qeaf-install`/`qeaf-run` actually
  do (payload install, `fonts/`+`advanced/` copy, no `assets/`, no signature
  verification, 8×8 text).
- `references/workflows.md` — build/validate/run commands.
- `references/project-layout.md` — QEAPP and Rust tree ownership.
- `references/troubleshooting.md` — ABI, signature, font, simulator and touch failures.
