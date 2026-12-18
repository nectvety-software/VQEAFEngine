# QEAF host runtime - Windows port

Source code for a Windows CLI build of the QEAF host runtime (`qeaf-run-host.exe`),
supporting **QEAPP native ABI 2-9** (v6 UI tables, v7 timer/storage, v8 OS
services, v9 host-brokered TCP/UDP sockets).

The original `qeaf-sim.exe` is a prebuilt binary whose sources
(`platform/violet/**`, `framework/simulator/**`) are no longer in VQEAFEngine,
so it cannot be updated. This port instead reuses the ABI-complete host
runtime maintained in `D:\os-system\LinuxViolet\tools\qeaf`, whose sources
support every ABI the device runtime does.

## Layout

```text
win32/
  build.ps1                zig cc build -> build\qeaf-run-host.exe
  include/
    win_compat.h           POSIX->Windows shims (sockets, mmap, clock, CRT names)
    qeaf_host.h            copied from LinuxViolet
    qen_loader.h           copied from LinuxViolet
    font8x8.h              copied from LinuxViolet
    nova-ui.h              ui-kit interfaces (headers only)
    nova-volume.h          central 4-stream volume state interface
    nova-alert.h           ringtone/alarm playback and control interface
    nova-media-volume.h    music/video live PCM volume interface
    nova-scroll.h          shared scrolling engine interface (header-only sync)
    nova-home-indicator.h  Home Indicator / safe-area interface (header sync)
    nova-clipboard.h
    nova-kb.h
    sys/*, arpa/*, netdb.h, poll.h, linux/input.h   POSIX-shaped include shims
  src/
    qeaf-run.c             copied from LinuxViolet; package extraction uses
                           bsdtar on Windows, exports use QEAF_APP_CALL
    qeaf_host.c            copied from LinuxViolet; socket section calls the
                           winsock helpers (qeaf_sock_t keeps SOCKET 64-bit)
    qen_loader.c           copied from LinuxViolet (mmap/mprotect shimmed)
    win_compat.c           winsock wrappers, VirtualAlloc mmap, clock, realpath
    nova_stubs.c           headless ui-kit: in-memory fb, status/clipboard/kb
  build/                   qeaf-run-host.exe
```

## Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1
# or a debug build
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -DebugBuild
```

Requirements: the VQEAFEngine Zig toolchain (`qeaf toolchain install`). The
script finds `zig.exe` at `%LOCALAPPDATA%\VQEAFEngine\toolchain\zig-0.13.0`
(or `-Zig`, `ZIG`, `PATH`).

## Run

The CLI mirrors the Linux host runtime (`qeaf-run-host`):

```powershell
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TOUCHES = "134,1428,1;134,1428,0"   # canvas 720x1560 coordinates
$env:QEAF_TEST_TICKS = "14000"                      # deterministic on_tick calls
$env:QEAF_TICK_MS = "1"
$env:QEAF_SNAPSHOT = "$env:TEMP\frame.ppm"
.\build\qeaf-run-host.exe "D:\os-system\web\VQEAFStore\build\releases\vqeaf-store-x86_64.qeapp"
```

The argument may be an extracted app directory, a `.qeapp`, a `.vqea`, or a
`.vqea-run` bundle. `QEAF_APP_DATA` overrides the app-private storage root.
The snapshot is a PPM of the 720x1560 canvas.

## What the port covers

| Feature | Status |
| --- | --- |
| ABI 2-6 (v6 table) | works (ABI 2 and 6 verified) |
| ABI 7 (timer, storage, on_tick) | works |
| ABI 8 (clipboard, IME, font scale) | works; clipboard in memory, IME headless |
| ABI 9 (TCP/UDP sockets, `net.internet`) | works (real HTTP fetch against a local server) |
| `.qeapp` / `.vqea` / bundle extraction | works via bsdtar (`tar.exe`) |
| Touches / ticks / snapshot | works |
| `--ui` window embedded in the IDE | ported in `qeaf_sim.c` (class `VQEAFSimWindow`) |
| evdev input, DRM/fbdev display | not applicable on Windows |

Verified against the Linux runtime: running the same ABI v9 store package with
the same touches/ticks produces a **byte-identical canvas snapshot** (P6 PPM)
on both.

## Two executables

`build.ps1` builds both from the same sources:

- `build/qeaf-run-host.exe` — headless runner with the `qeaf-run-host` CLI
  (`src/qeaf-run.c`), ABI 2-9.
- `build/qeaf-sim.exe` — the IDE/`qeaf simulate` simulator (`src/qeaf_sim.c`)
  with the `qeaf-sim` CLI contract: `--device`, `--fb`, `--panel-fb`,
  `--touches`, `--keys`, `--call-ms`, `--mem-bytes`, `--list-devices`, `--ui`.
  `sdk/simulator/qesim.py` compiles this exe with zig on demand (and raises the
  module arena bound to 256 MiB via `sdk/tools/sim_arena_bound.py`); the copy
  shipped at `build/qeapp-simulator/qeaf-sim.exe` is this ABI v2..v9 build.
  The IDE's Máy ảo VQEAF uses the rebuilt simulator now.

Report/framebuffer contract: `--fb` writes the canvas as B,G,R,X bytes and
`--panel-fb` the 1080x2340 panel as XRGB8888; the report prints device,
lifecycle, app log, text draws, input delivery, material shapes, framebuffer
hash, allocator use, broker denials and audit lines. Framebuffer colours and
the report structure match the old prebuilt simulator; text glyphs are drawn
with the 8x8 ABI font (slightly narrower than the old simulator's glyphs).

Maintenance notes: [PORTING.md](PORTING.md) (differences from the LinuxViolet
sources and how to re-sync) and [CHANGELOG.md](CHANGELOG.md).
