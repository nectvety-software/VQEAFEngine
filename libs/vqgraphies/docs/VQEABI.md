# VQEABI: VQGraphies on the QEAF native ABI

VQEABI is the layer that lets a VQGraphies page run inside a **VQEAFEngine**
native application module (`.qen`, packaged as `.qeapp`). QEAF runs native
apps as freestanding position-independent modules that talk to the host
through an immediate-mode call table (`qeaf_api.h`, ABI v2..v9). VQGraphies
draws a retained-mode node tree into its own ARGB8888 framebuffer through VQE.
VQEABI is the seam between the two:

```
host RGB565  <-  vqeabi_present()  <-  vqe_display_refresh()  <-  VQE node tree
host touch   ->  vqeabi_input()    ->  vqe_input_pointer() / vqe_input_move()
host keys    ->  vqeabi_input()    ->  vqe_input_key() / focus / cursor
host tick    ->  vqeabi_tick()     ->  vqe_tick() + refresh when dirty
```

The layer ships as the `.vqe` package `org.vqgraphies.vqeabi` (`libvqeabi.a`
plus the freestanding runtime source), depends on `org.vqgraphies.engine` and
`org.vqgraphies.qeaf`, and carries its own vendored copy of the QEAF ABI
headers so a consumer does not need the VQEAFEngine checkout to compile
against it.

## 1. Package contents

| Path in the package | What it is |
| --- | --- |
| `include/vqeabi/vqeabi.h` | bridge API: `vqeabi_bridge_t`, init/shutdown, render, input, time, host services |
| `include/vqeabi/vqeabi_app.h` | `vqeabi_app_t` descriptor, default lifecycle, font mounting |
| `include/vqeabi/vqeabi_rt.h` | freestanding runtime hooks: arena stats, file table, clock |
| `include/vqeabi/qeaf_api.h` | vendored QEAF native call tables (v1..v9) and inline helpers |
| `include/vqeabi/qeaf_native_abi.h` | vendored QEAF module ABI: permissions, `qeaf_input_event_t`, exports |
| `src/vqeabi.c` | the bridge |
| `src/vqeabi_app.c` | default `create/start/pause/resume/stop/destroy/on_input/on_tick` |
| `src/vqeabi_io.c` | host-safe file table + clock shared with the runtime |
| `src/vqeabi_rt.c` | freestanding libc for `.qen` builds (not in `libvqeabi.a`) |
| `lib/libvqeabi.a` | prebuilt host archive of the first three sources |
| `examples/qeaf_native/main.c` | the demo app (QEAF page + echo of touch and keys) |
| `docs/VQEABI.md` | this document |

Manifest components: `bridge` (`vqeabi_init`), `lifecycle`
(`vqeabi_app_descriptor`), `runtime` (`vqeabi_rt_reset`), `app_api`
(`qeaf_app_api_v6`), `module_abi` (`qeaf_input_event_t`).

`vqeabi_rt.c` is deliberately **not** part of `libvqeabi.a`: it defines libc
symbols (`malloc`, `fopen`, `snprintf`, `clock`, ...) and would collide with
the host C runtime. Compile it only for a freestanding module.

## 2. ABI table acceptance

`vqeabi_init(&b, api, width, height)` takes the pointer the host passes to
`create()` and validates it before allocating anything:

- `api` non-NULL, `width`/`height` in `1..4096`;
- the table's `abi_version` in `VQEABI_ABI_MIN..VQEABI_ABI_MAX` (6..9) — v6 is
  the first revision with `blit_pixels`, the framebuffer handoff;
- the table's `size` covers the struct of that revision
  (`qeaf_app_api_v6` / `_v7` / `_v8` / `_v9`);
- `blit_pixels` is non-NULL.

| Revision | Added by the host | How VQEABI uses it |
| --- | --- | --- |
| v6 (minimum) | `log_utf8`, `read_file`, `free`, `blit_pixels`, `request_permission` | framebuffer blit, logs, reading package fonts |
| v7 | `write_file`, `list_dir`, `remove_file`, `now_ms`, and `on_tick` delivery | storage helpers, `on_tick` for animation frames and the UI clock |
| v8 | clipboard, `ime_request`/`ime_poll`/`ime_cancel`, `font_scale_percent` | clipboard helpers, system IME polling on tick, font scale |
| v9 | `net_resolve`, `net_open`, `net_state`, `net_send`, `net_recv`, `net_close` | `vqeabi_net_*` helpers; host-brokered non-blocking TCP/UDP, permission `net.internet` |

The bridge checks both the version number and the table size on every call
(`vqeabi_has_v7`, `vqeabi_has_v8`, `vqeabi_has_v9`), so a truncated or older table never reads
past its end. On a v6 host an app can still call `vqeabi_write_file()` etc.:
it returns `-1` instead of dereferencing a missing slot. `on_tick` exists in
the export table for every revision, but a v6 host does not deliver it, so an
app must not depend on frames arriving; input refreshes the surface.

## 3. Lifecycle

### Raw bridge

```c
vqeabi_bridge_t b;
if (vqeabi_init(&b, api, 720, 1560) != 0) return NULL;
vqeabi_set_root(&b, page);              /* eg. qeaf_rs_page(720, 1560) */
vqeabi_touch(&b, x, y, true);           /* or feed raw events with         */
vqeabi_touch(&b, x, y, false);          /* vqeabi_input(&b, event)         */
vqeabi_tick(&b, now_ms, dt_ms);         /* v7+: animates, refreshes dirty  */
vqeabi_shutdown(&b);
```

`vqeabi_init()` allocates the ARGB framebuffer (`width*height*4`), the RGB565
band staging buffer (`width*VQEABI_BAND_ROWS*2`) and the VQE display; any
failure frees what was taken and leaves the struct zeroed. The struct is
private to the bridge apart from the documented accessors
(`vqeabi_width`, `vqeabi_height`, `vqeabi_display`, `vqeabi_abi_version`,
`vqeabi_has_v7`, `vqeabi_has_v8`, `vqeabi_has_v9`, `vqeabi_now_ms`).

### Default lifecycle

An app that is happy with the standard exports implements one function:

```c
const vqeabi_app_t *vqeabi_app_descriptor(void);   /* static descriptor */
```

and `vqeabi_app.c` supplies the eight exported entry points:

| Export | Behaviour |
| --- | --- |
| `create(api)` | `vqeabi_app_descriptor()`, `vqeabi_init()`, logs `<name>: create` |
| `start(h)` | mounts the font, calls `build(b)`, first refresh, `frame(b, 0)`, logs `<name>: started` |
| `pause(h)` | no-op (returns 0); the surface is kept |
| `resume(h)` | invalidates and refreshes when started |
| `stop(h)` | logs `<name>: stop`, clears started (input is ignored afterwards) |
| `destroy(h)` | logs `<name>: destroy`, `vqeabi_shutdown()` |
| `on_input(h, ev)` | `vqeabi_input()`, then the descriptor's `event`, then refresh if dirty |
| `on_tick(h, now, dt)` | sets the runtime clock, calls `frame(b, dt)`, `vqeabi_tick()`, returns 0 |

Descriptor fields:

| Field | Meaning |
| --- | --- |
| `name` | prefix of the log lines (`"<name>: create"`) |
| `width`, `height` | canvas size; 0 means `VQEABI_DEFAULT_W/H` (720×1560) |
| `font_data`, `font_size` | embedded TTF bytes registered before `build()` |
| `font_name` | basename the VQE font loader sees; default `Montserrat-Medium.ttf` |
| `font_package_path` | alternative: a package path fetched with `read_file()` |
| `build(b)` | build the tree and call `vqeabi_set_root()`; return 0 on success |
| `event(b, ev)` | optional hook after the bridge handled a raw event |
| `frame(b, dt_ms)` | optional per-tick update (called once with `dt_ms == 0` after start) |

A `.qen` is mapped at an arbitrary address, so the descriptor is filled at
runtime inside `vqeabi_app_descriptor()` instead of using a static initialiser
with pointers — absolute relocations in `.data` are rejected by `qenlink`.

## 4. Rendering

VQGraphies draws into the bridge's ARGB8888 framebuffer through the VQE
display. `vqeabi_refresh()` lays the root tree out for the canvas size, draws
it through the normal VQE painter (including glass skins, which sample the
framebuffer itself), and then calls `vqeabi_present()`.

`vqeabi_present()` converts the frame to RGB565 in horizontal bands of
`VQEABI_BAND_ROWS` rows (default 8) and hands each band to
`blit_pixels(x=0, y, w, h, stride=w, pixels)`. The staging buffer is
`720*8*2 = 11.5 KiB` instead of a second full framebuffer (2.25 MiB in
RGB565). The last band may be shorter; bands are contiguous and cover every
row exactly once.

Dirty bookkeeping: touch, key, move, `set_root`, `on_change` callbacks via
`vqeabi_invalidate()` set `VQEABI_FLAG_DIRTY`; `vqeabi_needs_redraw()` reports
it; `vqeabi_tick()` redraws when the flag is set or `vqe_anim_active()`, and
clears the flag after a refresh. `vqeabi_refresh()` always draws and presents,
whether or not the flag was set.

## 5. Input

- `vqeabi_touch(b, x, y, down)` — press routes through the engine's normal
  pointer hit test and focus handling, release fires taps and drag ends.
- `vqeabi_move(b, x, y)` — drag while pressed (sliders, scroll views).
- `vqeabi_input(b, event)` — raw `qeaf_input_event_t`:
  `QEAF_INPUT_TOUCH` becomes touch/move based on `b->pointer_down`;
  `QEAF_INPUT_KEY` goes through the key decoder.
- `vqeabi_key(b, codepoint)` types one ASCII code point into the focused
  textarea (`32..126`; focus must be a textarea). `vqeabi_type(b, utf8)`
  loops a UTF-8 string and returns how many code points were accepted.
- `vqeabi_backspace(b)`, `vqeabi_blur(b)`.

Key events carry Linux input-event codes. The decoder is a compact 48-entry US
layout table in `.rodata` (letters, digits, punctuation, space) with shift
tracked from `LEFTSHIFT`/`RIGHTSHIFT` press/release, plus these special codes:

| Code | Linux name | Action |
| --- | --- | --- |
| 1 | `KEY_ESC` | blur focus |
| 14 | `KEY_BACKSPACE` | delete before cursor |
| 15 | `KEY_TAB` | focus next focusable node |
| 103 | `KEY_UP` | focus previous |
| 108 | `KEY_DOWN` | focus next |
| 28 | `KEY_ENTER` | activate focused node (buttons, toggles, etc.) |
| 105 / 106 | `KEY_LEFT` / `KEY_RIGHT` | move text cursor |
| 111 | `KEY_DELETE` | delete (same as backspace in VQE) |
| 158 | `KEY_BACK` | blur focus |
| 42 / 54 | `KEY_LEFTSHIFT` / `KEY_RIGHTSHIFT` | shift state |

Key releases are ignored except for shift. Typing needs a focused
`VQE_NODE_TEXTAREA`: hosts that deliver keys before touches (the simulator
does `--keys` first) need the field focused from `build()` — the demo lays
the page out with `vqe_layout()` and sends a synthetic tap on the search
field's centre for exactly that reason. `vqe_input_focus_next()` alone is not
enough there, because the navigation bar's back glyph is the first focusable
node.

## 6. Time and frames

`vqeabi_tick(b, now_ms, dt_ms)` stores `now_ms` (read back with
`vqeabi_now_ms()`), advances VQE by `dt_ms` when non-zero, polls an active
IME, and refreshes if the surface is dirty or an animation is running. It
returns true when a frame was drawn.

- v7+: `on_tick` drives it at roughly 60 Hz.
- v6: no ticks. Redraws happen from `on_input` when the bridge marked the
  surface dirty; animations still advance only if the app calls
  `vqeabi_tick()` itself.

## 7. Host services

Thin, version-checked wrappers over the call table; all return `-1` (or 0/100
for the documented getters) when the slot is unavailable:

| Function | ABI | Notes |
| --- | --- | --- |
| `vqeabi_log` | v6 | `log_utf8` |
| `vqeabi_read_file` / `vqeabi_free` | v6 | returned buffer released with host `free` |
| `vqeabi_write_file` | v7 | app data directory, returns bytes or -1 |
| `vqeabi_list_dir`, `vqeabi_remove_file` | v7 | |
| `vqeabi_clipboard_set_text`, `vqeabi_clipboard_peek_text` | v8 | text clipboard (`VQEABI_CLIP_TEXT`) |
| `vqeabi_ime_request`, `vqeabi_ime_poll`, `vqeabi_ime_cancel` | v8 | `VQEABI_IME_TEXT/NUMERIC/PASSWORD` |
| `vqeabi_font_scale_percent` | v8 | 50..200, else 100 |
| `vqeabi_net_resolve`, `vqeabi_net_open`, `vqeabi_net_state`, `vqeabi_net_send`, `vqeabi_net_recv`, `vqeabi_net_close` | v9 | `VQEABI_NET_TCP/UDP`; poll `net_state` from `frame()`/`on_tick`; `-2` without `net.internet`, `-1` on hosts older than v9 |

While an IME request is active (`VQEABI_FLAG_IME`), every `vqeabi_tick()`
polls `ime_poll`; a `done` result types the returned UTF-8 into the focused
textarea, and cancel/error ends the request. `ime_request` returns a positive
id on success.

## 8. Fonts and memory

VQE's font cache opens the TTF with plain stdio (`fopen`/`fread`/`fclose`)
per pixel size and keeps one copy of the file bytes per open size (243180
bytes for Montserrat-Medium). A QEAF page asks for several sizes, so a full
page costs about 1.8–2 MiB in font copies on top of the 4.5 MiB framebuffer.

In a `.qen` those `fopen()` calls are served by the runtime file table in
`vqeabi_io.c`: files are registered by **basename** (`vqeabi_rt_add_file`,
max 8 files, name < 64 chars, re-registering replaces), so
`fopen("engine/fonts/Montserrat-Medium.ttf")` finds the mounted bytes no
matter which directory prefix the loader builds.

Two ways to provide the font:

- **Embedded** — `font_data`/`font_size` in the descriptor. The demo compiles
  the TTF into `.rodata` with a generated `font.S` (`.incbin
  "Montserrat-Medium.ttf"` plus a `.quad` holding the size) and exports
  `vqeabi_font_bytes` / `vqeabi_font_size`. Mounted in `start()` before
  `build()`.
- **Package asset** — `font_package_path`, fetched through `vqeabi_read_file()`
  and kept in `bridge->font_data` until shutdown.

Mount before the first refresh: `vqe_font_open` caches a failed open.

Arena sizing (`VQEABI_RT_ARENA_BYTES`, default 7 MiB in `.bss`): a 720×1560
bridge uses about 6.76 MiB at peak (fb 4.5 MiB, band 11.5 KiB, font copies,
glyph caches, node tree). 6 MiB exhausts the arena and the font allocation
fails silently as "font missing". 7 MiB still fits the module `.bss` bound of
8 MiB (`sdk/tools/sim_arena_bound.py --show` → 8388608): the demo's x86_64
`.bss` is about 7.35 MiB. A smaller surface (e.g. 360×780) fits in 4 MiB;
override with `-DVQEABI_RT_ARENA_BYTES=...`.

## 9. Freestanding runtime

A `.qen` has no OS and `qenlink` rejects undefined symbols. `src/vqeabi_rt.c`
supplies every libc entry VQGraphies + QEAF + AMBER actually reference:

| Group | Symbols |
| --- | --- |
| memory | `memset memcpy memmove memcmp malloc calloc realloc free` |
| string | `strlen strcmp strncmp strcpy strncpy strchr` |
| format | `snprintf vsnprintf` |
| sort / convert | `qsort strtod strtof` |
| math | `sqrtf sqrt fabsf fabs floorf floor ceilf ceil fmodf fmod expf powf pow logf atan2f atan2 cosf cos sinf sin tanf acos` |
| ctype | `__ctype_b_loc` |
| stdio | `fopen fread fseek ftell rewind fclose` (read-only, in-memory) |
| time | `clock` (driven by `vqeabi_rt_set_clock_ms`) |

The allocator is a first-fit free list with coalescing over one static `.bss`
arena (`s_arena`), so freeing really reclaims space; `vqeabi_rt_arena_used()`
and `_peak()` report it, `vqeabi_rt_reset()` resets arena, file table and
clock. Host builds link `src/vqeabi_io.c` (file table, clock, hooks) with the
system libc and leave `vqeabi_rt.c` out; only freestanding builds add it.

## 10. Building and running the demo

`examples/qeaf_native/build.py` is the full pipeline, using the SDK's own
zig flags and linker:

1. compile engine + QEAF + `vqeabi.c`/`vqeabi_app.c`/`vqeabi_io.c`/`vqeabi_rt.c`
   freestanding (`-target x86_64-linux-gnu` or `aarch64-linux-musl`, `-fPIC
   -ffreestanding -fno-stack-protector -fno-jump-tables -O2 -std=c11`, arm64
   adds `-mstrict-align`);
2. compile the embedded font (`font.S`) and the demo `main.c`;
3. `qenlink.link_objects()` → `qen.build_module(code, rodata, data, bss_size,
   exports, arch=, min_api=abi, abi_version=abi, entry_offset=exports["create"])`
   → `qen.validate_module()`;
4. zip `manifest.json`, `native/<arch>/app.qen` and `assets/icon.rgba`
   (64×64 RGBA, 16384 bytes) and sign with
   `sdk.qeapp.package.package_signature`.

```sh
python examples/qeaf_native/build.py --target x86_64 --sim
python examples/qeaf_native/build.py --target arm64
python examples/qeaf_native/build.py --target x86_64 --abi 7
python examples/qeaf_native/build.py --target x86_64 --sim \
    --keys "30,48,46" --touches "360,560,1;360,560,0"
```

`--engine` (or `VQEAF_ENGINE`) points at the VQEAFEngine checkout (default
`D:\desktop-webapps\VQEAFEngine`). Outputs: `examples/qeaf_native/native/<arch>/app.qen`
and `examples/qeaf_native/build/releases/vqeabi-demo-x86_64.qeapp` (arm64:
`vqeabi-demo.qeapp`). Observed sizes for x86_64: code 155072 bytes, rodata
245488 bytes (includes the 243180-byte TTF), data 560, bss 7349761 (bound
8388608), 8 exports, module 401288 bytes, package 418741 bytes. arm64 builds
identically with `bss 7349709`.

The package manifest is format 2: `runtime: "native"`, `abi_version` equal to
the module's `min_api`, `architecture: [arch]`, `entry: "native/<arch>/app.qen"`,
`icon: "assets/icon.rgba"`, `permissions: ["ui.display", "input.receive",
"storage.read"]`, `signature: null` (the signature lives in the `SIGNATURE`
zip entry).

Simulator (`qeaf-sim.exe package.qeapp [--fb out.raw] [--keys ...]
[--touches ...]`; `--keys` are delivered before `--touches`). A run with
`--keys "30,48,46" --touches "360,560,1;360,560,0"` reports
`lifecycle: create start pause resume stop destroy`, `permissions: 0x0000000b`,
`outstanding allocs: 0`, and the demo log:

```
vqeabi demo: create
vqeabi demo: font mounted: Montserrat-Medium.ttf (243180 bytes)
demo: ABI v6  frames 0
demo: font loaded
demo: v6 services: draw, blit, read_file
demo: ui search@58,144 644x15 slider@24,309 672x20 switch@642,349 52x30 tap@24,554 672x44 clear@24,610 672x44 arena=6758000/6784512
vqeabi demo: started
demo: search "a"
demo: search "ab"
demo: search "abc"
demo: taps 1
vqeabi demo: stop
vqeabi demo: destroy
```

and a 720×1560 BGRX framebuffer (`--fb`, 4492800 bytes) whose hash changes
with input; `draws` counts immediate draw calls, not band blits.

The simulator is v6, so `--abi 7`, `--abi 8` and `--abi 9` packages build and
validate but run only on a v7/v8/v9 host (v9: LinuxViolet `qeaf-run`, the
`--abi 9` manifest also requests `net.internet`).

## 11. Testing

- `tools/package/vqeabi_smoke.c` — 164 host checks against mock
  `qeaf_app_api_v6/v7/v8/v9` tables: init validation (including v9 table size
  and v9 rejection of truncated tables), band rendering (8+8+4 rows for 120
  rows, RGB565 conversion, dirty logic), lifecycle logs, touch tap/drag,
  keymap and focus/cursor editing, storage, clipboard, IME pending→done/cancel,
  font scale, v9 net resolve/open/state/send/recv/close and the `-1`
  degradation on older hosts, clock, stop/destroy. `tools/vqe.py pack`
  resolves `vqgraphies-vqeabi-<v>.vqe` and links the smoke with
  `--whole-archive` over `libvqeabi.a libqeaf.a libvqe.a`.
- `examples/qeaf_native/build.py --sim` — the end-to-end proof: real
  freestanding compile, link, module validation, signed `.qeapp`, simulator
  run.

## 12. Limits

- The bridge targets single-screen retained pages at up to 4096×4096; the
  default 7 MiB arena is sized for 720×1560.
- The key decoder is US layout only, and typing is ASCII (`32..126`) because
  the VQE text engine is ASCII; non-ASCII IME output is typed code point by
  code point and rejected by the engine.
- `on_tick` frames arrive on v7+; on v6 the bridge only redraws in response
  to input.
- One `vqeabi_app_t` (the default lifecycle is a single static bridge); apps
  that need several surfaces use `vqeabi.h` directly.
- `vqeabi_rt.c` is single-arena and not thread-safe; it is meant for the
  single-threaded module model.
