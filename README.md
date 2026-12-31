# VQEAFEngine

**English** | [Tiếng Việt](README_vn.md)

VQEAFEngine is the PySide6 IDE and toolchain for **native QEAPP** applications
running on **QEAF OS** and the **VQEAF Virtual Machine**. The QEAF SDK
(**VQEAF SDK 0.1.0**) compiles freestanding C/C++17 or Rust `no_std` code into
`.qen` modules and packages them into signed **`.vqg`** packages that QEAF OS's
`nova-package` installer can install directly. **`.vqg` is the only package
format**; `.qeapp` and `.vqea` have been retired (the SDK only reads a legacy
`.qeapp` to convert it with `qeaf vqg`). See [CHANGELOG.md](CHANGELOG.md) for
the ABI/SDK history.

> **VQEAFEngine and VXPEngine are separate projects.** They only share an
> installer/UI shell. VQEAFEngine does not use the MRE SDK, `.vxp`, VXPEmu or
> any VXPEngine packaging flow. The coremre engine, VXP templates, core packages
> and VXP documents have been **removed from this repository**; use `qeaf.py`,
> `.vqg`, `.qen` and QEAF OS for QEAPP work.

The only OS target for the SDK/runtime in this repository is **LinuxViolet**
(`D:\os-system\LinuxViolet`, or `$env:VQEAF_OS_ROOT` when pinning another
checkout).

## Highlights

- **Single package format** — `.vqg`: a signed ZIP containing `manifest.json`
  (`format_version` 2, `runtime: "native"`), a `.qen` module for `arm64` or
  `x86_64`, `assets/icon.rgba`, an HMAC `SIGNATURE` and an optional Ed25519
  `PUBLISHER.SIG`.
- **Native ABI headers and compiler** — ABI v2 through v14 (template default:
  v6), with append-only, byte-compatible API tables. Recent additions include
  system overlay (v10), HTTP/HTTPS + REST + gRPC (v13) and Bluetooth (v14).
  See [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md) for manifest/install rules.
- **Two native app languages** — freestanding C/C++17 (`qeaf.py build`) and
  Rust `no_std` (`qeaf.py create --rust`), both building the same `.vqg`
  output for `arm64` (device) and `x86_64` (host simulator).
- **`.vqe` library ecosystem** — VQGraphies engine/UI layers, C11 + Rust
  `no_std` framework libraries (Design Materials, Responsive, fonts, media,
  game engines, networking, games and more) and NovaLinux OS components,
  aggregated by `sdk/tools/vqe.py pack` into `dist/vqe/` and the
  `vqeafengine-libraries` bundle.
- **Graphics and games** — `qeaf_game.h` (2D), `qeaf_game3d.h` (2.5D/3D),
  `qeaf_gfx.h`, `vqg3d` (Rust + C ports of three.js/PlayCanvas/Babylon.js/
  LittleJS/q1k3/WaveFunctionCollapse algorithms), gamepad UI, multi-touch,
  SFX, FPS metrics and anti-aliasing helpers.
- **Device integration** — system keyboard/IME, shared clipboard history, OS
  font scale, system overlay jobs, permissions and the LinuxViolet runtime.
- **IDE** — project management, build/run, VQEAF VM, UI Designer and package
  validation in one PySide6 application.

## Components

- **IDE** — editor, project manager, build/run actions, VQEAF VM, UI Designer
  and package inspection.
- **Native QEAPP** — `manifest.json` format version 2, `runtime = "native"`,
  and a `.qen` module built for `x86_64` or `arm64`. Templates and
  `qeaf create` default to **arm64** for the LinuxViolet phone; `x86_64` is
  used by the host `qeaf-sim`. `architecture` and `entry` must agree, and the
  real device architecture is `aarch64`. A manifest may set
  `"orientation": "landscape"` to request a 1560×720 canvas from the OS
  runtime (the host simulator stays portrait). See [docs/ARM64.md](docs/ARM64.md)
  and [docs/OS_ALIGNMENT.md](docs/OS_ALIGNMENT.md).
- **QEAF SDK** — `sdk/cli/qeaf.py` (create/build/inspect/validate/preview/
  simulate/sign, publisher keys, container writer and `.vqe` tools), the
  C/C++ and Rust compilers, `qenlink` and the host simulator `qeaf-sim.exe`.
  The SDK lives in this repository under `sdk/`; ABI headers live in
  `framework/application_api/`.
- **Rust tooling** — the `crates/` workspace (std) ports the `.qen`/`.vqg`
  desktop tools to Rust and builds the `vqeaf` binary. It is a validation and
  packaging tool, not a runtime; `qeaf-sim` remains the host runtime.
- **QEAF OS** — device shell, launcher and application runtime (LinuxViolet).
- **`.vqg`** — the only installable package format: signed ZIP with manifest,
  `.qen` module, icon, HMAC and optional Ed25519 publisher signature. See
  [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md).

## Requirements

- Windows x64 (the IDE and the `run_windows.bat` launcher target Windows).
- Python 3.11+ and PySide6 in `.venv` (created automatically by
  `run_windows.bat`).
- **C/C++ native builds:** Zig 0.13.0 installed through `qeaf toolchain install`
  (or `ZIG` / `PATH`).
- **Rust native builds:** Rust with `aarch64-unknown-none` and
  `x86_64-unknown-none` targets installed; `cargo` and `rustc` are only needed
  for Rust projects and the Rust tooling workspace.
- **MSI packaging:** WiX Toolset 3.14 (or a local extraction set through
  `WIX314_BIN`).

## Quick start

```bat
run_windows.bat
```

The launcher creates/repairs `.venv`, installs missing dependencies and opens
the branded IDE (`product\vqeafengine\build\app\main.py`). You can also run the
source IDE directly:

```powershell
& ".venv\Scripts\python.exe" app\main.py
```

## QEAPP projects

Scaffolds live in `template_qeapp_native/` (C) and `template_qeapp_rust/`
(Rust `no_std`, using `sdk/rust/`). A minimal project looks like:

```text
<project>/
  manifest.json
  src/main.c              # or src/main.rs for Rust
  native/arm64/app.qen    # built module
  assets/icon.png
  assets/icon.rgba        # 64x64 BGRA, 16384 bytes
  packaging/package.json
  build/releases/<name>.vqg
  build/debug/<name>.vqg
```

New projects default to **arm64 for QEAF OS (violet)**. In the IDE, use
**Create project → QEAPP native**, then the build toolbar:

- **Build .vqg** — compile and package the arm64 release as `<name>.vqg` for
  installation on QEAF OS.
- **Run QEAPP VM** — build the `x86_64` variant from the same sources and open
  the VQEAF VM.
- **Validate .vqg** — check the manifest, `.qen` module, signature and
  installation rules for violet (`validate --device violet`).

The same project builds for both architectures from the CLI:

```powershell
python sdk\cli\qeaf.py build <project> --config release
python sdk\cli\qeaf.py build <project> --target x86_64 --config release
python sdk\cli\qeaf.py validate <project>\build\releases\<name>.vqg --device violet
python sdk\cli\qeaf.py inspect <project>\build\releases\<name>.vqg
```

### Build from scratch

```powershell
# 1. Check the toolchain (Zig 0.13.0 for C, Rust bare-metal targets for Rust)
python sdk\cli\qeaf.py doctor
python sdk\cli\qeaf.py toolchain install
# Rust: rustup target add aarch64-unknown-none x86_64-unknown-none

# 2. Create a project — default is native C, ABI v6, arm64, output .vqg
python sdk\cli\qeaf.py create MyApp --id org.example.myapp --package-name my-app
#    or a native Rust no_std project:
python sdk\cli\qeaf.py create MyRustApp --rust --id org.example.myrust --package-name my-rust

# 3. Edit src/main.c or src/main.rs, then build:
python sdk\cli\qeaf.py build MyApp --config release
#    Output: MyApp\build\releases\my-app.vqg

# 4. Validate and inspect before copying to a device:
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
python sdk\cli\qeaf.py inspect MyApp\build\releases\my-app.vqg
```

Useful `build` / `package` options:

- `--config release|debug|all` (default: `release`): debug packages include
  `debug/source-map.json` and source copies under `build/debug/<name>.vqg`.
- `--target arm64|aarch64|x86_64`: build for another architecture without
  editing `manifest.json`; non-default targets add a `-x86_64.vqg` /
  `-arm64.vqg` suffix.
- `-o <path>` / `--output <path>`: write the package to an exact path
  (creates parent directories and replaces the file atomically). `--config`
  must be a single value (`release` or `debug`, not `all`) and native output
  must end in `.vqg`. Example:
  `python sdk\cli\qeaf.py build MyApp -o D:\dist\my-app-1.0.0.vqg`.
- `--protect` / `--no-protect`: enable or disable `.qen` code/data sealing
  (can also be set with `packaging/package.json` `"protect": true` or
  `VQEAF_PROTECT=1`).

**Legacy `.qe` script v1 (`--script`):** kept only for older tools; it builds a
`.qeapp` and prints a migration notice. For QEAF OS (`nova-package`, Nova Files,
`qeaf-install`), create a native project (default) or use `--rust`.

### Publisher signing and installation

```powershell
# Create the developer's Ed25519 publisher key pair (keep publisher.key private)
python sdk\cli\qeaf.py publisher init --name "YourName" --out keys

# Build with the publisher key and validate:
$env:VQEAF_PUBLISHER_KEY = "keys\publisher.key"
python sdk\cli\qeaf.py build MyApp --config release
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
# Optional: add the public key to the local trust store and require trust:
# python sdk\cli\qeaf.py trust add keys\publisher.pub
```

Copy the `.vqg` file to the phone and install it with **Nova Files** (tap the
`.vqg`) or `qeaf-install` on QEAF OS. If the device requires trusted
publishers, add the publisher's public key to its trust list first. For a quick
PC preview, build the `x86_64` variant and run
`python sdk\cli\qeaf.py simulate <file>-x86_64.vqg`.

The **UI Designer** tab previews layouts live in the IDE and, while the VQEAF
VM is running the same project, rebuilds and reloads the `.vqg` after each
design save. See [docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

The IDE locates the SDK in this order: `VQEAF_SDK`, `sdk/cli/qeaf.py` in the
project tree, then `sdk/cli/qeaf.py` in this repository. The SDK, ABI headers
and game engines are first-class repository components (`sdk/`,
`framework/application_api/`), not an external OS checkout. Installed builds
use `C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py`.

### `.vqg` package contract

A `.vqg` accepted by QEAF OS's `nova-package` is a **signed ZIP** (not the
VQFA binary container) with these rules:

- `manifest.json` has `"format": "qeapp"`, `"format_version": 2`,
  `"runtime": "native"` and an `abi_version` accepted by the SDK/installer;
- `entry` is a relative path to a `.qen` module (for example
  `native/arm64/app.qen`) and `architecture` is an array with exactly one
  element (`["arm64"]` for the phone);
- `assets/icon.rgba` is exactly **64×64 BGRA = 16,384 bytes**;
- `SIGNATURE` is a valid HMAC-SHA256 signature (development key);
- installing on a real device through Nova Files / `qeaf-install` additionally
  requires a trusted Ed25519 publisher signature (`PUBLISHER.SIG`).

See [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md) for the complete ZIP layout,
manifest fields, size limits and signature rules.

## SDK CLI

`python sdk\cli\qeaf.py <command>` provides:

| Command | Purpose |
|---|---|
| `create` | Create a native C or `--rust` QEAPP project. |
| `build`, `package` | Compile and package a `.vqg` (`--config`, `--target`, `-o`, `--protect`). |
| `validate`, `inspect`, `preview` | Check a package/module signature and rules; inspect manifest and header; preview without executing. |
| `simulate` | Run an `x86_64` `.vqg` on the host simulator (`qeaf-sim`). |
| `vqg` | Convert a legacy signed `.qeapp` into a `.vqg`. |
| `publisher`, `trust`, `sign` | Manage Ed25519 publisher keys, trust list and signatures. |
| `container` | Write a VQEAF Container Format v1.0 file from a `.vqg`/`.qeapp` (optional). |
| `vqe` | Pack, list, verify, extract and resolve `.vqe` library packages. |
| `net` | HTTP/HTTPS client and host framework services. |
| `doctor`, `toolchain` | Check the toolchain; install/status/path for Zig. |
| `version` | Print the SDK version. |

The SDK can also be driven from the `qeaf` command installed by an MSI or from
`& ".venv\Scripts\python.exe" sdk\cli\qeaf.py ...`.

## Zig toolchain

`zig.exe` is the only C compiler in the native pipeline and is **not stored in
this repository** (~321 MB). On first use, install the pinned `0.13.0` build:

```powershell
python sdk\cli\qeaf.py toolchain install   # download, verify SHA-256, extract
python sdk\cli\qeaf.py toolchain status
python sdk\cli\qeaf.py toolchain path      # print the path for scripts
```

It installs under `%LOCALAPPDATA%\VQEAFEngine\toolchain\zig-0.13.0`. Lookup
order: `ZIG` → `sdk/toolchain/zig` → user cache → `QEAFDROPOS` → `zig` on
`PATH`. `qeaf doctor` reports a missing toolchain without downloading it
automatically.

## Rust tooling — `vqeaf`

The `crates/` workspace is the std Rust port of the desktop tools, separate
from `sdk/rust/` (the `no_std` API running inside `.qen`). It contains six
crates: `qeaf-format` (`.qen` + manifest), `qeaf-zip`, `qeaf-sign`,
`qeaf-pack` (`.vqg`), `qeaf-vqea` (legacy bundle) and `qeaf-cli` (the `vqeaf`
binary).

```powershell
cargo test --locked
cargo run --locked -p qeaf-cli -- version
cargo run --locked -p qeaf-cli -- package  "D:\Projects\MyApp" --config release
cargo run --locked -p qeaf-cli -- inspect  "D:\Projects\MyApp\build\releases\my-app.vqg" --json
cargo run --locked -p qeaf-cli -- validate "D:\Projects\MyApp\build\releases\my-app.vqg"
```

`vqeaf package` packages an existing project whose `.qen` module is already at
`manifest.json`'s `entry` into `build/releases/<name>.vqg` (`--config debug` →
`build/debug/`); it does not compile C/Rust and does not replace `qeaf.py build`
when sources changed. Add `--unlimited` for large packages or many entries.
Golden fixtures are generated by the Python SDK, so Python remains the oracle
until byte-equal parity is proven. `cargo test --offline` may fail if the
registry cache lacks a locked crate version; use `--locked` or `cargo fetch`
first. See [crates/README.md](crates/README.md).

## VQEAF Virtual Machine

**Run QEAPP VM** builds a release `.vqg` and opens the `qeaf-sim` simulator in a
**Redmi Note 7 Pro** frame (profile `violet`, 720×1560 canvas). The device
frame is borderless and has no bezel: the simulator framebuffer is embedded in
the device frame and touches/drags are forwarded as left-mouse input to the
running app. The right toolbar starts/stops the app, loads another `.vqg`,
captures screenshots, records video (10 FPS, requires ffmpeg) and toggles
fullscreen; images and videos are saved under `Pictures\Máy ảo VQEAF`. Before a
framebuffer is available, the window shows the QEAF OS shell screens (boot →
lock → home/apps/control/settings) and can run bundled sample `.vqg` files.
See [docs/VM.md](docs/VM.md).

## UI Designer

Every QEAPP project has a **UI Designer** tab (`Ctrl+Shift+D`): drag-and-drop
components, change the screen ratio with presets (9:19.5, 9:16, 3:4, 16:9, 1:1,
iPad 5:3, …), scale the layout to the new ratio, and generate `design/ui.json`
plus `src/ui_design.c/h`. The component palette includes a **MOBILE** group
(Status Bar, Nav Bar, Search, Section, List Row, Tab Bar, Home Bar) and a
**Mobile template** button that creates a Settings screen quickly. Designs are
zoomed uniformly and centred on the 720×1560 runtime canvas so other ratios do
not distort them. The IDE uses a single dark theme; app colours in the canvas
and runtime preview follow the developer's `design/ui.json`. This is a UI
layer only and does not change the QEAF core/API/SDK. See
[docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

## Graphics and game engines

- **2D game layer** — header-only `framework/application_api/qeaf_game.h`:
  Q16.16 fixed point, rect/circle collision, tile maps and pixel movement,
  sprite atlases and flipping, `dt_ms` animation, entities/scenes, clamped
  cameras, virtual D-pad and deterministic RNG.

  ```c
  qeaf_g_begin(&game, api, 720, 1560);
  qeaf_g_set_viewport(&game, qeaf_g_rect(0, 140, 720, 1160));
  qeaf_g_tick(&game, 16);          /* 16 ms per input step */
  ```

  > **Runtime constraint:** ABI v6 has no clock and no per-frame callback —
  > only `on_input` — so the engine advances by a `dt_ms` value counted by the
  > app. **ABI v7** adds `now_ms` and an `on_tick` export (LinuxViolet calls it
  > at roughly 60 Hz; `qeaf-sim.exe` remains v6). Games that must animate on
  > the v6 simulator still need periodic input events; see
  > [docs/ABI_V7.md](docs/ABI_V7.md).

- **2.5D/3D layer** — `qeaf_game3d.h`: camera, depth buffer, meshes,
  billboards, isometric helpers, SFX hooks; see
  [docs/GAME_3D.md](docs/GAME_3D.md) and [docs/GRAPHICS_LIBRARY.md](docs/GRAPHICS_LIBRARY.md).
- **VQG3D** — Rust and C ports of core algorithms from three.js, PlayCanvas,
  Babylon.js, LittleJS, q1k3 and WaveFunctionCollapse in `crates/vqg3d` and
  `framework/application_api/qeaf_gfx.h`; see [docs/VQG3D.md](docs/VQG3D.md).
- **Gamepad UI** — `qeaf_gamepad_ui.h`: polished multi-touch joystick and
  A/B/X/Y pad with glow/ripple effects; used by the DOOM port and gamepad samples.
- **Other graphics helpers** — `qeaf_aa.h` (anti-aliased RGB565 primitives),
  `qeaf_render.h` + software/GPU render backends, `qeaf_fps.h` (frame-time
  metrics) and `qeaf_sfx.h` (visual/audio-effect synthesis model). See
  [docs/AA_GRAPHICS.md](docs/AA_GRAPHICS.md), [docs/RENDER_BACKEND.md](docs/RENDER_BACKEND.md),
  [docs/FPS.md](docs/FPS.md) and [docs/SFX.md](docs/SFX.md).
- **Samples** — `examples/` includes `game-qeapp-native`,
  `game3d-qeapp-native`, `fps-shooter-qeapp-native`, `flappy-bird-qeapp-native`,
  `gamepad-*`, `doom-qeapp-native`, `multitouch-qeapp-native`,
  `vqg-forge-game`, `vqg-city-drive`, `design-materials` demos, ABI probes and
  many library showcases. See [docs/README.md](docs/README.md) for the full index.

## Runtime libraries (`.vqe`)

`.vqe` is the standard library package format for the QEAF family (VQE format
1, defined by VQGraphies) — the equivalent of Android's `.aar`/`.jar`. A
package carries its manifest, public headers, optional prebuilt static archive,
source, assets and documentation. `dist/vqe/` is generated by `vqe.py pack`
(do not edit or commit generated files there):

```powershell
python sdk\tools\vqe.py pack
python sdk\cli\qeaf.py vqe list    dist\vqe\vqeafengine-libraries-0.1.0.vqe
python sdk\cli\qeaf.py vqe verify  dist\vqe\vqeafengine-libraries-0.1.0.vqe
python sdk\cli\qeaf.py vqe resolve dist\vqe\vqeafengine-libraries-0.1.0.vqe build\libs --repo dist\vqe
```

Library groups:

- **VQGraphies 0.2.0** — `org.vqgraphies.{engine,vqg,qeaf,amber,vqeabi}`:
  engine `libvqe.a`, UI toolkit, QEAF bridge, Amber widgets and the VQEABI
  application runtime.
- **Framework header libraries** — `org.vqeafengine.*` (C11 header-only +
  Rust `no_std` sources), including `qeaf` ABI, `material`, `button-effects`,
  `box-shadow`, `popup-notify`, `radio`, `design-materials`, `responsive`,
  `floating-view`, `plyr`, `flubber`, `http`, `dynamic-components`, `game2d`,
  `game3d`, `render`, `gamepad-ui`, `media`, `audiofy`, `cellular`, `net`,
  `os-services`, `permissions`, `json`, `volume`, `fonts`, `visual-feedback`,
  `haptic`, `download-pill`, `moments`, `motion`, `date-picker`, `time-picker`,
  `menus`, `shore-ui`, `sfx`, `fps`, `anti-aliasing` and others registered in
  `sdk/tools/vqe.py`.
- **NovaLinux OS components** — `org.novalinux.{home-indicator,clipboard,gesture,volume,alert,media-volume,ui,statusbar,keyboard,scrolling,flashlight}`
  with arm64 static archives, sources, headers and the `org.novalinux.osui`
  bundle.
- **Bundle** — `vqeafengine-libraries-0.1.0.vqe` carries every framework layer
  and library as `payload/*.vqe`, plus `examples/smoke.c`, `README.md` and
  `docs/VQE.md`.

See [docs/VQE.md](docs/VQE.md) for VQE format details, commands and verification
rules. `docs/RUST_LIBRARIES.md` documents how to add or update a library.

## VQEAF Container Format v1.0

In addition to the ZIP `.vqg` package, the SDK can write a **binary v1.0
container** for `.vqg`/`.vqe`: a 64-byte header, JSON/CBOR manifest, payload and
a 64-byte trailer holding `archive_sha256`, plus an **Ed25519** signature over
that digest, `copy-range/1` delta patches built from a verified base, and
`profile`/`stream` assets.

```powershell
# Write a v1.0 container from a built package (with a publisher signature)
python sdk\cli\qeaf.py container build\releases\demo.vqg --sign-key keys\dev.json -o demo-vq1.vqg
# Delta from a previous build (4 KB instead of sending the whole package)
python sdk\cli\qeaf.py container build\releases\demo.vqg --delta-from old\demo.vqg --sign-key keys\dev.json -o demo-delta.vqg
python sdk\cli\qeaf.py inspect demo-vq1.vqg
```

- Rust: `crates/qeaf-format` (`Container::parse`, `signature()`, `delta()`,
  `apply_delta()`), `crates/qeaf-sign` (`sha256`, `hmac_sha256`, `ed25519`).
- Python: `sdk/qeapp/container.py` (writer/reader/validator and patch builder),
  `sdk/qeapp/publisher.py` (Ed25519 and key store).
- Shared layout constants: `framework/application_api/qeaf_container.h`,
  byte-identical mirror in LinuxViolet `tools/qeaf/include/`; the
  `cargo test -p qeaf-format --test header_parity` test keeps both copies in
  sync.
- The writer remains **opt-in** (`--container v1`, `qeaf container`): ZIP
  packaging stays the default for devices without an updated loader.

## Fonts and typography

The IDE bundles 15 outline font families in `fonts/font_catalog.json`:
Google Sans Flex, Roboto, Ubuntu, Kanit, Prompt, Bitcount Single, Montserrat,
TikTok Sans, Noto Sans Cuneiform, Be Vietnam Pro, Inter, Open Sans, Noto Sans,
Oswald and Playfair Display. The project default is Ubuntu with Roboto as the
full Vietnamese fallback; `manifest.font` selects the design/IDE preview
family and is validated by the SDK.

> **Font rule:** UI designs must use **outline/TrueType fonts** (Roboto,
> Be Vietnam Pro, Inter, Ubuntu, Google Sans Flex, …). Do not design with
> pixel/bitmap/dot-matrix/8×8/8×16 fonts (including `bitcount-single` and the
> runtime's 8×8 fallback) unless the developer explicitly requests it.
> `manifest.font` is design/SDK metadata only: both `qeaf-sim` and LinuxViolet
> ignore it at runtime, so an app that needs real text must ship/render an
> outline font itself via `org.vqeafengine.fonts` (`qeaf_fonts.h`) or
> VQGraphies. On LinuxViolet, UI text must also follow the OS font settings;
> QEAF apps receive the OS font scale through `qeaf_font_scale_percent()`
> (ABI v8, 85–150%).

See [docs/FONTS.md](docs/FONTS.md),
[docs/FONTS_LIBRARY.md](docs/FONTS_LIBRARY.md) and
[ai/prompts/font-no-pixel-prompt.md](ai/prompts/font-no-pixel-prompt.md).

## Repository layout

```text
sdk/cli/                     qeaf.py (create/build/validate/preview/simulate/sign, vqe, container)
sdk/compiler/                qecompile.py, qen.py, qenlink.py, qenrust.py, toolchain.py
sdk/qeapp/                   .vqg reader/validator, HMAC, publisher/container helpers
sdk/simulator/, sdk/rust/    Windows host simulator sources, no_std Rust SDK
sdk/tools/                   vqe.py (.vqe pack/list/verify/extract/resolve) and smoke
sdk/toolchain/               zig 0.13.0 (downloaded by `qeaf toolchain install`; not committed)
crates/                      Rust tooling: qeaf-format/zip/sign/pack/vqea/cli + vqg3d
framework/application_api/   ABI headers and header-only libraries (game/graphics/UI/net/OS services)
framework/render/            render backend headers
libs/                        library sources (VQGraphies, fonts, UI libraries, vqg3d, webgl in progress)
app/                         upstream PySide6 shell and font manager
product/vqeafengine/         branded overlay, MSI build/verify scripts, probes
template_qeapp_native/       native C QEAPP scaffold (ABI v6)
template_qeapp_rust/         native Rust no_std QEAPP scaffold
examples/                    native/QEAPP examples, ABI probes, game and library showcases
simulator/                   standalone frame simulator
fonts/                       font families and licenses
docs/                        technical documentation (see docs/README.md)
dist-vqeafengine/            released MSI, checksum and build receipt
dist/vqe/                    generated .vqe packages and SHA256SUMS.txt
ai/, .agents/                AI agent instructions, prompts and skills
```

## Tests and packaging

```powershell
# Run the full test suite used by `run_windows.bat test`
& ".\run_windows.bat" test

# Rust app API (no_std) and Rust tooling workspace
cargo test --manifest-path sdk\rust\Cargo.toml
cargo test --locked

# SDK contract suite
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_sdk.py

# .vqe package suite (bundle smoke included)
& ".venv\Scripts\python.exe" product\vqeafengine\test_vqe_packages.py

# Responsive, multi-touch and game engine suites
& ".venv\Scripts\python.exe" product\vqeafengine\test_responsive.py
& ".venv\Scripts\python.exe" product\vqeafengine\test_multitouch.py
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_game.py

# Container Format v1.0
cargo test -p qeaf-format && cargo test -p qeaf-sign
python crates/qeaf-format/tests/test_container_writer.py

# Overlay preparation (branding, fonts, build targets)
& ".venv\Scripts\python.exe" product\vqeafengine\prepare_app.py

# MSI packaging (requires WiX 3.14, QEAF SDK and Zig)
powershell -ExecutionPolicy Bypass -File product\vqeafengine\build_release.ps1
```

## Documentation

- [Change log](CHANGELOG.md) — ABI/SDK history and recent releases.
- [Documentation index](docs/README.md) — complete list of guides.
- [VQEAF Virtual Machine](docs/VM.md).
- [Multi-touch API](docs/MULTITOUCH.md) — `qeaf_multitouch.h`: pan, pinch,
  rotation and multi-finger tap.
- [Responsive UI](docs/RESPONSIVE.md) — `qeaf_responsive.h` and `responsive.rs`.
- [Design Materials](docs/DESIGN_MATERIALS.md) — tokens, components and
  responsive policy from the UI reference sheets.
- [ABI v8: shared OS services](docs/ABI_V8.md) — clipboard, system keyboard,
  font scale.
- [ABI v7: timer + storage](docs/ABI_V7.md).
- [ABI v13: HTTP/HTTPS, REST, gRPC](docs/ABI_V13.md) and
  [ABI v14: Bluetooth](docs/ABI_V14.md).
- [System overlay ABI v10](docs/OVERLAY.md).
- [System keyboard](docs/KEYBOARD.md) and [OS services](docs/OS_SERVICES.md).
- [QEAPP UI Designer](docs/UI_DESIGNER.md).
- [2D game engine](docs/GAME_ENGINE.md), [2.5D/3D engine](docs/GAME_3D.md),
  [graphics library](docs/GRAPHICS_LIBRARY.md) and [VQG3D](docs/VQG3D.md).
- [`.vqg` format](docs/VQG_FORMAT.md), [`.vqe` format](docs/VQE.md) and
  [Rust libraries](docs/RUST_LIBRARIES.md).
- [Fonts](docs/FONTS.md) and [font library](docs/FONTS_LIBRARY.md).
- [Rust tooling `crates/`](crates/README.md) and [Python SDK](sdk/cli/README.md).
- [LinuxViolet alignment](docs/OS_ALIGNMENT.md) and
  [arm64 build constraints](docs/ARM64.md).
- [Native QEAPP template](template_qeapp_native/README.md) and
  [Rust QEAPP template](template_qeapp_rust/README.md).

This repository no longer contains `engine/coremre`, `template_blank`,
`third_party`, VXP core packages, `.vxp` tools or VXP documentation. Only the
components and documents linked above are current VQEAFEngine specifications.
