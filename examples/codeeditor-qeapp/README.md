# CodeEditor QEAPP

A touch-first source editor for **Python, C/C++, HTML, CSS and JavaScript**,
built as a native QEAPP on **ABI v6**. Five starter files ship in the package,
one per language, and the syntax highlighting is live from the first frame.

```powershell
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config all
python sdk\cli\qeaf.py validate examples\codeeditor-qeapp\build\releases\codeeditor-qeapp.qeapp
python examples\codeeditor-qeapp\tests\test_project.py
```

## What it does

* **Five tabs**, one per language: `main.py`, `main.c`, `index.html`,
  `style.css`, `app.js`. Tapping a tab (or the language pill) swaps the live
  buffer; each file keeps its own text.
* **Syntax highlighting** for keywords, strings, comments, numbers,
  preprocessor directives, HTML tags/attributes, CSS properties and hex
  colours, drawn as colour runs so a line costs a handful of text calls
  instead of one per character.
* **On-screen keyboard** with a letters layer, a symbols layer, shift, space,
  return, backspace and a key toolbar (tab, caret arrows, undo).
* **Touch editing**: tap to place the caret, drag to scroll, and the viewport
  follows the caret when it moves off screen.
* **Hardware keys** too: `QEAF_INPUT_KEY` carries a Linux input-event code, and
  the app maps it correctly (`KEY_A = 30`, `KEY_2 + shift = '@'`).

## Layout

Canvas is the app's own 720×1560 surface. Bands are stacked from both ends so
the editor absorbs whatever is left:

| Band | Height | Content |
| --- | --- | --- |
| status | 48 | ROM status bar (clock, signal, Wi-Fi, battery, percentage) |
| app bar | 112 | title, `file — Ln, Col`, language pill |
| tabs | 88 | six file tabs with the active one underlined |
| editor | remainder | gutter, syntax runs, current-line highlight, caret |
| key toolbar | 80 | `TAB < > ^ v UNDO` |
| keyboard | 466 | four rows, letters or symbols |

## Sources

| File | Role |
| --- | --- |
| `src/main.c` | the v6 adapter: status bar, app bar, tabs, editor, keyboard, input |
| `src/qeaf_editor.c/.h` | live file, caret, scroll, tap→offset mapping, role cache |
| `src/qeaf_keyboard.c/.h` | keyboard geometry and hit testing (one source for both) |
| `src/qeaf_keymap.c/.h` | Linux input-event code → character |
| `src/qeaf_samples.c/.h` | the six starter files (ASCII, in rodata) |
| `src/qeaf_theme.h` | palette and band metrics |
| `src/qeaf_code_buffer.c/.h` | text mutation, selection, undo, clipboard |
| `src/qeaf_code_hl.c/.h` | the tokeniser |
| `src/qeaf_code_libc.c` | freestanding `memset`/`memcpy`/`str*` (module only) |
| `legacy/` | the retired ABI v2 port, kept for reference and not compiled |

## Tests

* `tests/host_test.c` — ~2000 assertions over the freestanding core: buffer
  ops, tokeniser roles for all six languages, tap/scroll clamping, keyboard
  geometry (bounds, no overlap, hit-test round trip) and the key map. Compiled
  with the same zig the module build uses; `qeaf_code_libc.c` is excluded
  because the host libc already provides those symbols.
* `tests/test_project.py` — manifest, module structure (imports
  `qeaf_app_api_v6`), both architectures, and the release/debug archives.

Rendering is not covered by either: it needs an API table, which only the
simulator provides.

```powershell
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config release
build\qeapp-simulator\qeaf-sim.exe examples\codeeditor-qeapp\build\releases\codeeditor-qeapp.qeapp --fb out.raw
```

`--keys` takes Linux codes (`--keys 42,3` types `@`) and `--touches` takes
**canvas** coordinates (`x,y,pressed;…`), not panel coordinates.

## Limits, stated plainly

* **No save.** ABI v6 has no write call, so edits live in RAM and are lost on
  exit. The package carries the starter files; nothing is written back.
* **No file browser.** The ABI has no directory listing, so the six files are
  fixed at build time.
* **ASCII only.** The runtime's raster is an 8×8 ASCII face; any byte ≥ 128
  renders as `?`. Source files containing accents or CJK will look wrong.
* **No horizontal scrolling by drag.** Long lines are clipped at 40 columns;
  the view pans only when the caret moves past the edge.
* **The status bar is chrome, not a measurement.** The ABI exposes neither a
  clock nor a battery reading, so the values are the OS sample's.
