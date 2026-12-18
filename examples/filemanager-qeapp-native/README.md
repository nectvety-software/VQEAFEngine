# neon-files — native `.qeapp` (ABI v6)

The file manager from `../filemanager-qeapp-rust`, rebuilt as a real QEAPP
module so it runs inside the device VM (`qeaf-sim.exe`) instead of as a desktop
binary. Layout, theme and the entry model are shared with the Rust build; what
changes is that **VQGraphies itself does the drawing** — the same C component
library, compiled freestanding and linked into the module.

```
native-src/main.c   app: entry table, neon theme, row states, input, present
native-src/libc.c   freestanding libc + a one-file stdio shim for the TTF
build.py            VQGraphies -> objects, app -> objects, qenlink -> .qen
probe/              bisection harness used to find the load-time crash
```

## Build

```sh
# arm64 for the NovaLinux violet phone (the manifest default)
.venv/Scripts/python.exe build.py

# x86_64 for the host simulator
.venv/Scripts/python.exe build.py --target x86_64
```

Three real steps:

1. **VQGraphies → ELF64 objects.** Nine C files compiled with the SDK's own
   zig flags (`-target aarch64-linux-musl` or `x86_64-linux-gnu`, `-fPIC`,
   `-ffreestanding`, `-O2`, `-std=c11`; arm64 also gets `-mstrict-align`).
   The target gives libc *headers* while still emitting ELF64, which is what
   `qenlink` accepts.
2. **Shim + app → objects.** `libc.c` supplies everything VQGraphies needs
   from a hosted libc (measured with `nm -u`, not guessed).
3. **`qenlink` → one position-independent blob → `qen.build_module`.**

Result for arm64: `code 126 KB, bss 6.6 MB, exports 5, module 129 KB`, package
390 KB, against the 256 MiB module bound. `qenlink` exports only the lifecycle
hooks; exporting every VQGraphies global produced 368 exports and the phone
rejected it with `load failed: too many exports` (limit 256).

## Run on the phone

```sh
qeaf-install build/releases/neon-files.qeapp
qeaf-run /opt/apps/org.vqeaf.neon-files
```

## Run in the VM

The host simulator executes x86_64 modules only; build the x86_64 package first:

```sh
.venv/Scripts/python.exe build.py --target x86_64
../build/qeapp-simulator/qeaf-sim.exe build/releases/neon-files-x86_64.qeapp \
    --fb frame.raw --touches "360,660,1;360,660,0"
```

`frame.raw` is 720x1560 **BGRX**; the simulator's `--screenshot` writes the
1080x2340 panel in a different channel order, so decode `(i+2, i+1, i)`.

Tapping row 6 changes the framebuffer hash and moves the violet highlight:

| frame | highlighted row |
| --- | --- |
| no tap | row 0 (`#29185a`, accent tint) |
| tap y=660 | row 6 |
| tap y=940 | row 10 |

`filemanager.png` is the tapped frame.

## Two real limits, both measured

**No directory enumeration.** ABI v6 has no `list_dir`, so the entry table is
fixed data. The rows are real QEAF list items, but the names are a fixture.

**No font.** VQGraphies loads its TTF through `fopen`/`fread`
(`engine/vqe_font.c`), and the simulator refuses every `read_file` path for a
module — including the only asset name baked into the binary,
`assets/icon.rgba`. So `vqe_font_open()` returns NULL, every label node gets
`font == NULL`, and the draw path short-circuits:

```c
if(!font || !text || !*text) return;
```

The component backgrounds, zebra rows, borders and the accent highlight all
draw; **the glyphs do not**. `redraw()` therefore paints text with the
runtime's own `draw_text()` on the laid-out node coordinates — the 8×8 ASCII
face, 216 draw calls per frame. That is why the copy is unaccented ASCII
(`Thu muc`, not `Thư mục`) even though the Rust build can show the real
string. `load_font()` + `qeaf_libc_register_file()` are the correct bridge for
when a runtime grows an asset API; they are inert here because there are no
bytes to serve.

## The crash this directory exists to explain

Every run of the first build died with `SIGSEGV`, zero stdout, at any
`--mem-bytes`. The cause was **not** in this app: `sdk/compiler/qenlink.py`
resolved `.bss` symbols to their *section* base instead of
`section base + st_value`, so every zero-initialised global in a module shared
one address:

```c
unsigned char *g_font_bytes;   /* .bss +0 */
size_t         g_font_size;    /* .bss +8  ->  also resolved to +0 */
```

Writing the font size overwrote the font pointer, and the app then
dereferenced a byte count. Fixed in `qenlink.py`, guarded by
`product/vqeafengine/test_qenlink_bss.py` (verified by reintroducing the bug:
the test fails with `resolved g_a and g_b to the same address`).

`probe/` holds the harness that isolated it — `probe.c` gates layers of the
stack behind `PROBE_LEVEL`, `main_gated.c` is the real app with `PROBE_CLIP`
checkpoints so every level exits cleanly and the simulator prints its log.
