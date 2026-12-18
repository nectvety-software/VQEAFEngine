# CodeEditor QEAPP — port notes

This project began as a port of the MRE VXP CodeEditor app (a 240×320
plain-text editor) and was rewritten for **ABI v6** when the runtime grew
scaled text, rounded rectangles and elevation. The portable half — buffer,
tokeniser — survived the rewrite unchanged; the presentation half did not,
because a 240×320 pen UI and a 720×1560 touch UI share almost nothing.

## What changed in the v6 rewrite

| Area | ABI v2 port (retired) | Current |
| --- | --- | --- |
| Canvas | 240×320 logical, 8×8 text only | 720×1560, scaled text, rounded rects, elevation |
| Screens | 13: splash, list, options, view, edit, menu, confirm, settings, name entry, palette, find, details, about | one editor screen with tabs |
| Input | multi-tap keypad, pen events, `handle_keyevt` | on-screen QWERTY + `QEAF_INPUT_KEY` (Linux codes) |
| Key codes | treated `on_input.code` as ASCII 32..126 | mapped from Linux `KEY_*` (`qeaf_keymap.c`) |
| Storage | 14 × 1280-byte FAT-style documents, read-only | six starter files in rodata, edited in RAM |
| Highlighting | text-only roles, one draw call per run | same roles, colour runs with per-role palette |
| Status bar | none | ROM-style bar (clock, signal, Wi-Fi, battery) |
| Architectures | arm64 primary | arm64 primary (manifest entry); x86_64 for the host simulator |

The old files are in `legacy/` and are not compiled. `tests/test_project.py`
asserts they never reappear under `src/`, because a stray `qeaf_code_app.c`
would be picked up by the build's `src/*.c` glob and break the link.

## Mapping from the MRE original

| MRE original | Here |
| --- | --- |
| `src/code_input.h` (editing half) | `src/qeaf_code_buffer.c/.h` |
| `src/code_hl.h` | `src/qeaf_code_hl.c/.h` |
| `src/code_store.h` | dropped; the six files are static |
| `src/code_ui.h` (state + painters) | `src/main.c` + `src/qeaf_editor.c` |
| `src/retro_ui.h` (drawing) | `qeaf_api.h` v6 calls |
| `vm_file_*` | `qeaf_sample_at()` (rodata) |
| `handle_keyevt` / `handle_penevt` | `on_input` → `hw_key()` / `on_touch()` |

The port keeps the original limits: `QEAF_CODE_LEN 1280`, undo depth 5, and
the syntax roles `PLAIN/KEY/STR/CMT/NUM/PRE/TAG/ATTR/PROP`.

## ABI v8 surface used

`qeaf_app_api_v8` (superset of the v7 timer/storage calls and v6 text/shape
surface). On top of `draw_text_ex`, `fill_rounded_rect`, `measure_text` and
`log_utf8`, the UI uses `qeaf_os_services.h`:

* `qeaf_ime_request/poll/cancel` — the OS keyboard overlay; no app key grid.
* `qeaf_clip_set_text` / `qeaf_clip_peek` — shared `/opt/state/clipboard.d`
  history (Copy/Cut/Paste in the long-press menu).
* `qeaf_font_scale_percent` — read once in `create()`; scales every text cell
  and the editor grid/gutter.
* v7 `write_file/list_dir/read_file/remove_file` — `.qep` projects under the
  app's private `apps/codeeditor/projects/` directory (read_file uses the
  reserved `data/` prefix to reach the same directory), with a RAM fallback
  when the manifest lacks storage permissions.

`create()` refuses a table without `qeaf_api_v8()`, `draw_text_ex`,
`fill_rounded_rect` or `measure_text`, so an old host fails at load instead
of drawing a partial screen.

Two details of the text call that cost time:

* `draw_text_ex` takes the **top-left of the glyph cell**, not a baseline.
  Passing `y = 0` for the status percentage drew it over the Wi-Fi wedge.
* `size_px` is rounded **down to a whole 8 px cell**, so 11 renders as 8 and
  16 renders as 16. Font-scale multiplication therefore works in cell units
  (`cells * percent`, rounded to nearest cell).

## Why the OS keyboard is requested

The device forwards only `EV_KEY`, and a phone has no letter keys, so
`on_input` alone cannot type. The old ABI v6 app drew its own keyboard
(`qeaf_keyboard.*`); that was renamed to a requirement violation: the OS owns
the only keyboard (`nova-kb` in LinuxViolet) and the QEAF runtime draws it as
an overlay on `qeaf_ime_request`. The app keeps only an editing toolbar
(`qeaf_toolbar.*`: Tab, arrows, Undo, Delete, Return, Run) above the overlay.

Tapping the code or name field opens the OS keyboard; on commit
`qeaf_ime_poll` returns the typed UTF-8 string and the editor inserts it at
the caret. Long press opens a context menu with highlighted selection,
draggable handles and shared-clipboard Cut/Copy/Paste/Select All.

## arm64 and relocations

`qenlink` applies no relocations, so a module that needs one cannot ship. Two
consequences are visible in the source:

* `qeaf_editor.c` stores the tab names as a `static const char[5][12]` and
  copies them, instead of `static const char *const names[5]`. On aarch64 clang
  materialises a pointer table as 32-bit PC-relative offsets in `.rodata`.
  `qenlink` now patches `PREL16/32/64` as `S + A - P` (using the image address,
  not the blob offset), so this form links; older linkers rejected type 261.
* `.eh_frame` and `.debug_*` are dropped by `qenlink`'s section filter, so
  unwind data is harmless even though it is not position-independent.

The manifest keeps `native/arm64/app.qen` as its default because the package is
the device app. The host simulator runs x86_64 modules only, so host testing
overrides the target without editing the manifest:

```bat
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --target x86_64 --config release
python sdk\cli\qeaf.py inspect examples\codeeditor-qeapp\build\releases\codeeditor-qeapp-x86_64.qeapp
```

The committed `native/arm64/app.qen` is the device module.

## Verification

* `tests/host_test.c` — 430+ assertions on the freestanding core (buffer,
  tokeniser, editor metrics/selection, toolbar geometry/hit test, key map).
* `tests/test_project.py` — manifest, ABI v8 module, both architectures,
  archives, and bans on private keyboard/clipboard code in `src/`.
* LinuxViolet runtime, by pixels rather than by claim (from
  `LinuxViolet/tools/qeaf`):

```bash
QEAF_HEADLESS=1 QEAF_SNAPSHOT=/tmp/ce.ppm \
  ./qeaf-run-host /mnt/d/desktop-webapps/VQEAFEngine/examples/codeeditor-qeapp
```

`QEAF_TEST_TOUCHES` uses **canvas** coordinates (`x,y,pressed;...`). Holding
a press while `QEAF_TEST_TICKS=40 QEAF_TICK_MS=16` runs triggers the
long-press selection menu; the OS keyboard overlay itself requires the
non-headless device runtime (headless `qeaf_ime_request` returns `-1`).

## Not ported, and why

| Feature | Why not |
| --- | --- |
| Save as / file browser UI | projects persist under app-private storage on v8, but exposing a folder browser is left for a future screen |
| Pre-v8 hosts | `create()` requires `qeaf_app_api_v8`; qeaf-sim v6 cannot load the module |
| Find, symbol palette | dropped with the multi-screen UI; `qeaf_buffer_find` still exists and is tested |
| Encodings, localization | the raster is ASCII-only |
