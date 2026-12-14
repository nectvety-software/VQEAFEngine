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
| Architectures | arm64 primary | x86_64 primary (manifest entry), arm64 built too |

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

## ABI v6 surface used

`draw_text_ex` (through the `qeaf_md_text` / `qeaf_md_text_centered`
helpers), `fill_rounded_rect`, `measure_text`, `log_utf8`. Nothing else — no
images, no sockets, no files. `create()` refuses a table whose
`abi_version`, `draw_text_ex`, `fill_rounded_rect` or `measure_text` is
missing, so a v5 host fails at load instead of drawing nothing.

Two details of the text call that cost time:

* `draw_text_ex` takes the **top-left of the glyph cell**, not a baseline.
  Passing `y = 0` for the status percentage drew it over the Wi-Fi wedge.
* `size_px` is rounded **down to a whole 8 px cell**, so 11 renders as 8 and
  16 renders as 16.

## Why the keyboard exists

The device forwards only `EV_KEY`, and a phone has no letter keys, so
`on_input` alone cannot type. The on-screen keyboard is therefore the primary
input path, and the hardware map is the secondary one. Both feed the same
`ed_insert` / `ed_backspace` / … calls, so there is one editing behaviour.

`kb_layout` and `kb_hit` read the same geometry function; the renderer and the
touch test cannot drift apart. The host test pins that by hit-testing the
centre of every key and expecting that key back.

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

The manifest keeps `native/x86_64/app.qen` as its default because this example
is the host-simulator demo. The arm64 module is produced from the same source
without editing the manifest:

```bat
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --target arm64 --config release
python sdk\cli\qeaf.py inspect examples\codeeditor-qeapp\build\releases\codeeditor-qeapp-arm64.qeapp
```

The committed `native/arm64/app.qen` was produced that way.

## Verification

* `tests/host_test.c` — 2000+ assertions on the freestanding core.
* `tests/test_project.py` — manifest, module, both architectures, archives.
* Simulator, by pixels rather than by claim:

```powershell
build\qeapp-simulator\qeaf-sim.exe examples\codeeditor-qeapp\build\releases\codeeditor-qeapp.qeapp --fb out.raw
```

Decode `out.raw` as `720×1560`, `"BGRX"`. `--keys 42,3,11,30,16` types `@0aq`;
`--touches "60,1490,1;60,1490,0"` switches the keyboard to the symbols layer.
Touch coordinates are **canvas** pixels.

## Not ported, and why

| Feature | Why not |
| --- | --- |
| Save / save-as | ABI v6 has no write call |
| File browser, folders | no directory listing in the ABI |
| Pen-drag range selection | replaced by tap-to-place-caret; the buffer still supports selections, the UI does not expose them |
| Preference persistence | nothing to write to |
| Find, symbol palette, name entry | dropped with the multi-screen UI; `qeaf_buffer_find` still exists and is tested |
| Encodings, localization | the raster is ASCII-only |
