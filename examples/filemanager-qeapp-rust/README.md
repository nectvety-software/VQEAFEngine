# neon-files — Rust UI file manager (QEAF / VQGraphies)

A file manager written in **Rust UI**, matching the "modern purple neon file
manager" reference mock, with the behaviour model of `nova-files` from
`D:\os-system\LinuxViolet` (`tools/files/main.c`), drawn with the component
library at `D:\os-system\LibraryS\VQGraphies`.

```
src/main.rs    app: model (Mode + entries), navigation, layout
src/theme.rs   neon violet qeaf_theme_t, mirrored in Rust
```

## Build and run

The QEAF component library is reached through its own Rust crate, whose
`build.rs` compiles the C sources with `gcc`/`ar` and links them statically.
So `gcc` must be on `PATH`.

```sh
# MSYS2 UCRT64 provides gcc on Windows
export PATH="/c/msys64/ucrt64/bin:$PATH"
cd examples/filemanager-qeapp-rust
cargo run --quiet
# -> writes filemanager.ppm (720x1560) and prints the nav probe
```

Convert the render to PNG:

```sh
python ppm2png.py filemanager.ppm filemanager.png
```

## What it reproduces from the reference

The mock is 941x1672 (a 9:16 phone). Measurements were taken from the pixels,
not estimated:

| Element        | Reference                            | Here |
| -------------- | ------------------------------------ | ---- |
| Canvas         | `#0c0a28` flat dark indigo           | `#0c0a28` |
| Search card    | `#1b1542`, x 32..910, y 208..280      | `#1b1542` via `surface` |
| Zebra row      | `#141133`                             | `#141133` via `surface_lo` |
| Violet ramp    | `#9132fd` -> `#2e00f9` (avatar)       | `accent` = `#9132fd` |
| Gold glyph     | `#ffcc4b` -> `#fdb535` (folders)      | `caution` = `#fdb535` |
| Row pitch      | 122px, glyph 92px                     | 60px + gap (QEAF's row) |
| Screen order   | status -> nav -> search -> list       | same |

## Structure ported from nova-files

`nova-files` is 764 lines of direct DRM/KMS drawing. The parts worth keeping
are the model and the rules, and those are what this port carries over:

- **Four modes** — `M_LIST`, `M_TEXT`, `M_IMAGE`, `M_INFO` -> `Mode`.
- **Sort order** — folders first, then case-insensitive by name
  (`ent_cmp` -> `Entry::sort_key`).
- **Start directory** `/opt`, and `up_dir` refuses to climb above it
  (`START_DIR`, `parent_of`).
- **Open rules** — folders push a directory; text/markdown open the reader;
  images open the viewer; anything else opens the info sheet (`App::enter`).
- **Back** — from a sub-screen returns to the list, else up one level
  (`App::back`).
- **Size formatting** — `human_size` with the same KB/MB/GB thresholds.
- **Row content** — name, secondary line ("Thư mục" or `EXT · size`), trail.

The run prints a nav probe (`into=/opt/Documents back=/opt`) so the
enter/back round-trip is checked on every build rather than assumed.

## Why this is a desktop binary, and what changed

**Corrected.** Two of the three blockers originally listed here were wrong, and
the app now ships as a real `.qeapp` — see `../filemanager-qeapp-native`, which
runs in the device VM.

1. **No directory enumeration — still true.** ABI v6 has exactly 15 entries and
   none of them lists a directory: there is no `list_dir`. A file browser
   therefore cannot enumerate real files inside the sandbox, so the entry table
   is fixed data in both builds.
2. **"`qenlink` needs ELF64 but MSYS2 gcc emits COFF" — wrong.** Zig 0.13.0 is
   installed, and `qecompile.NATIVE_TARGETS` maps `x86_64` to
   `x86_64-linux-gnu`. That target supplies libc *headers* (so `<stdio.h>`
   resolves) while emitting ELF64 relocatable objects, which is exactly what
   `qenlink` accepts. MSYS2 gcc was simply the wrong toolchain.
3. **"VQGraphies' Rust crate is `std`, so it cannot compose with `no_std`" —
   true but irrelevant.** The crate is not needed: the flat **`qeaf_rs.h` C
   ABI** is callable straight from a C module, and VQGraphies compiles
   freestanding against it.

So the desktop build is now a reference implementation, not the deliverable.
The `.qeapp` version is the one to run.

## Remaining work for the `.qeapp` build

1. Replace the fixture listing with `list_dir` once a future ABI exposes it.
2. Give VQGraphies a way to load its TTF — the simulator refuses every
   `read_file` path for a module, so the native build currently draws text with
   the runtime's 8×8 ASCII face instead of Montserrat.

## Theme note

`qeaf_rs_theme()` installs a preset, and `Engine::new()` bakes that preset's
canvas colour into the page node at creation (`qeaf_rs_page` copies
`qeaf_theme()->canvas` into `style.bg`). Installing a custom theme afterwards
restyles every component but leaves the page light, so `apply_neon_theme()`
also repaints the page. `theme.rs` asserts `size_of::<QeafTheme>() == 50` so a
future field added to the C struct fails loudly instead of misaligning.
