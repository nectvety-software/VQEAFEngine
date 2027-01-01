---
name: qeafengine-agent
description: Develop, inspect, validate, run and document VQEAFEngine QEAPP native apps (C and Rust), the Python QEAF SDK, the Rust tooling crates (vqeaf), and the header-only game layers. Use for .vqg/.qen ABI v6 (default), v7 (timer/storage on LinuxViolet) v8 (system keyboard IME, shared clipboard history, font scale) and v9 (host-brokered TCP/UDP internet sockets, net.internet), Material UI, outline-font UI rule (never pixel/bitmap fonts unless the developer explicitly requests), LinuxViolet OS font settings (font scale via ABI v8; family/weight/italic native-only), per-app font selection from fonts/font_catalog.json, 720x1560 canvas, qeaf-sim v6 runtime, package signatures, touch input, framebuffer proof, .vqg packages, and the VQEAF virtual device. Never use MRE/VXP/VXPEmu.
---

# QEAFEngine Agent

Workspace: `D:\desktop-webapps\VQEAFEngine`.

Read `PROMPT.md` for the operating contract and `SKILLS.md` for recipes. For the
current repository state, `crates/README.md`, `sdk/cli/README.md` and
`docs/README.md` are the source of truth.

## Default route

For a new QEAPP native app:

`manifest.json → src/main.c or src/main.rs → .qen ABI v6 (or v7/v8) → .vqg (signed) → qeaf.py validate → qeaf.py simulate (v6) / qeaf-run-host (v7–v8)`

For product changes:

`product/vqeafengine/` overlay, `sdk/` or `crates/`, never edit `app/` directly
for VQEAFEngine-specific behaviour.

## Required rules

1. Target the QEAPP canvas **720×1560**, format version 2. Default to **ABI v6**; use **ABI v7** only when the app needs `now_ms`, `on_tick` or app-private storage, and **ABI v8** when it needs the system keyboard (`qeaf_ime_*`), shared clipboard (`qeaf_clip_*`) system font scale (`qeaf_font_scale_percent`), and **ABI v9** when it needs internet connectivity (`qeaf_net_*` in `qeaf_net.h`, permission `net.internet`, docs/ABI_V9.md). v7/v8/v9 modules must run on LinuxViolet `qeaf-run` / `qeaf-run-host`, not the v6-only prebuilt qeaf-sim.
2. There is no MRE/VXP layer. Do not mention or invoke `.vxp`, VXPEmu, `coremre`,
   ARM GCC or S30+ tools. LinuxViolet is the only OS target: use
   `D:\os-system\LinuxViolet` or `$env:VQEAF_OS_ROOT`, never a retired OS image
   or its absolute developer paths.
3. Validate a package with `qeaf.py validate` before executing it.
4. The package HMAC is a development key, not publisher authentication.
   LinuxViolet's `qeaf-install` calls `qeaf-verify`, which enforces the mandatory
   HMAC and verifies Ed25519 `PUBLISHER.SIG` when present before extraction; the
   SDK/IDE is still the host-side validation/trust gate. A directly-run `.vqg`
   only checks that `SIGNATURE` is 64 hex and the payload SHA-256 matches.
5. The host runtime is the prebuilt Windows x86_64 `qeaf-sim.exe`; do not claim
   arm64 execution on the host. The phone runtime is aarch64 only.
6. `qeaf-sim --touches` takes **panel** coordinates (1080×2340); app
   `on_input()` receives **canvas** coordinates (720×1560). Panel = canvas × 1.5.
7. Prove UI work with a real `.vqg` run: lifecycle log, pixel hash and a
   screenshot or raw framebuffer. A static code review is not a runtime PASS.
8. **Font rule (2026-12-20): default to outline/TrueType fonts for every app UI;
   never design with pixel/bitmap/dot-matrix/8×8/8×16 fonts unless the developer
   explicitly requests it; and UI text must follow LinuxViolet OS font settings.**
   Use bundled outline families (`roboto`, `be-vietnam-pro`, `inter`, ...) through
   `org.vqeafengine.fonts` (`qeaf_fonts.h`, docs/FONTS_LIBRARY.md) or VQGraphies;
   the runtime's 8×8 ASCII face is a technical fallback only. `manifest.font` is
   **design/SDK metadata**, not a runtime font selector: LinuxViolet and
   `qeaf-sim` never read it, so do not claim it changes app text and do not use a
   host hash change to prove font selection. Never hardcode a `.ttf` path. OS
   settings contract: QEAF gets only **font size** via
   `qeaf_font_scale_percent(api)` (ABI v8; read once at startup, runtime clamps
   85–150, returns 100 on v6/v7) and must scale every text size with
   `qeaf_fonts_scaled_size`/`fonts::scaled_size` or equivalent; ABI v8/v9 does
   **not** expose `font_family`/`font_weight`/`font_italic` — never claim they
   apply or read `/opt/state/font_*` directly. Native OS apps use
   `nv_text`/`nv_textw`, which apply scale + family/weight/italic automatically
   (`D:\os-system\LinuxViolet\docs\fonts.md`). If the developer explicitly asks
   for a pixel font, record the exception scope in the app README/changelog.
   Full rule: `ai/prompts/font-no-pixel-prompt.md` and
   `references/font-rule.md`.
9. There is no `rust/` engine and no `qeaf-engine.exe`/`qeaf-sdk.exe`. Runtime is
   `qeaf-sim`; Python SDK is `sdk/cli/qeaf.py`; Rust tooling is `crates/`.
10. Keep hot paths bounded; the app runtime is immediate-mode and
    allocation-light.
11. Preserve unknown manifest keys and existing project files when editing.
12. Do not commit/push, do not touch signing keys, and do not reset unrelated
    working-tree changes unless asked.
13. Never draw your own keyboard, keep a private clipboard, or hard-code a
    text zoom in an app. Text entry uses the system keyboard
    (`qeaf_ime_*`, docs/KEYBOARD.md, docs/KEYBOARD_PROMPT.md); copy/paste
    uses the shared OS clipboard history (`qeaf_clip_*`,
    docs/OS_SERVICES.md, docs/OS_SERVICES_PROMPT.md); text sizes scale by
    `qeaf_font_scale_percent()`. Implemented in ABI v8
    (`qeaf_app_api_v8`, `qeaf_os_services.h`); v6/v7 tables stay frozen.
    Internet access is ABI v9: `qeaf_app_api_v9`, `qeaf_net.h`
    (`qeaf_net_resolve/open/state/send/recv/close`), permission
    `net.internet`; non-blocking sockets polled from `on_tick`, no TLS.
    On host preview headless `qeaf_ime_request` returns -1: degrade
    without drawing fake keys; password/PIN content never reaches the
    clipboard or logs. Long-press text selection must show highlighted
    text, two draggable selection handles and a menu whose Copy/Cut/Paste
    actions call `qeaf_clip_*`. Details: `references/os-services.md`.

14. VQGraphies (bản sao `libs/vqgraphies`, VQEABI 1.0) là thư viện đồ họa
    tích hợp: dự án native bật bằng `"libraries": ["vqgraphies"]` trong
    `packaging/package.json` hoặc `qeaf create <tên> --vqgraphies` (ABI 9).
    SDK tự link VQE + QEAF + VQEABI + lifecycle mặc định + `vqeabi_rt.c` +
    Montserrat nhúng — app chỉ định nghĩa `vqeabi_app_descriptor()` và dựng
    trang trong `build()`, không thêm `libc.c`/`create()` riêng. Mạng dùng
    `vqeabi_net_*` (ABI v9, quyền `net.internet`); gói v9 chỉ chạy trên
    LinuxViolet `qeaf-run`/`qeaf-run-host`, không chạy `qeaf-sim` v6. Chi
    tiết: `docs/VQGRAPHIES.md`.

## Key references

- `sdk/cli/README.md` — Python SDK: create, build, validate, simulate, Rust apps.
- `crates/README.md` — Rust tooling workspace and `vqeaf` binary.
- `sdk/rust/` — `no_std` Rust API used inside `.qen` apps.
- `docs/README.md` — documentation index.
- `docs/VM.md` — virtual device, simulator, touch bridge, screenshots.
- `docs/UI_DESIGNER.md` — designer and live sync.
- `docs/FONTS.md` — font catalog, `manifest.font`, per-app selection, licensing.
- `references/font-rule.md` — **font rule (2026-12-20): outline/TrueType by
  default, no pixel/bitmap/8×8 fonts unless the developer explicitly requests;
  follow LinuxViolet OS font settings (QEAF only gets `qeaf_font_scale_percent`,
  85–150)**; canonical prompt `ai/prompts/font-no-pixel-prompt.md`; OS settings
  source of truth `D:\os-system\LinuxViolet\docs\fonts.md`.
- `docs/GAME_ENGINE.md` — `qeaf_game.h` 2D layer.
- `docs/GAME_3D.md` — `qeaf_game3d.h` 2.5D/3D layer.
- `docs/VQGRAPHIES.md` — bundled VQGraphies/VQEABI, `libraries: ["vqgraphies"]`, ABI v9 net helpers.
- `docs/PIXELFX.md` — bundled `libs/vqeaf-pixelfx` (port pixelfx MIT): ABI headers
  `qeaf_pixelfx.h` / `qeaf_pixelfx_player.h`, `"libraries": ["vqeaf-pixelfx"]`,
  `qeaf pixelfx bake` (.pfx clips); `docs/VQG3D.md` — `crates/vqg3d` + `qeaf_gfx.h`.
- `docs/VQG_FORMAT.md` — `.vqg` package format (ZIP đã ký, manifest, module `.qen`, HMAC, publisher Ed25519).
- `docs/RUST_LIBRARIES.md` — writing/updating a Rust library under
  `libs/<name>/rust/` and auto-packaging it as `.vqe` (VQGraphies mechanism,
  `sdk/tools/vqe.py pack`, `spec(...)` + `extra_copy`); prompt:
  `ai/prompts/rust-library-vqe-prompt.md`.
- `docs/OS_ALIGNMENT.md` — what LinuxViolet's `qeaf-install`/`qeaf-run` actually
  do (payload install, `fonts/`+`advanced/` copy, no `assets/`, no signature
  verification, 8×8 text).
- `references/os-services.md` — system keyboard / shared clipboard / font
  scale rules for apps and runtime work.
- `docs/KEYBOARD.md`, `docs/OS_SERVICES.md` — ABI v8 usage guide: system
  keyboard lifecycle, shared clipboard history, font scale, long-press
  selection handles and Copy/Paste menu.
- `docs/KEYBOARD_PROMPT.md`, `docs/OS_SERVICES_PROMPT.md` — canonical
  prompts/rules for IME, clipboard and font-scale APIs.
- `references/workflows.md` — build/validate/run commands.
- `references/project-layout.md` — QEAPP and Rust tree ownership.
- `references/troubleshooting.md` — ABI, signature, font, simulator and touch failures.
