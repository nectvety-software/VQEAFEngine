# CodeEditor QEAPP

A touch-first source editor for **Python, C/C++, HTML, CSS, JavaScript and
Rust**, built as a native QEAPP on **ABI v8**. Six starter files ship in the
package (one per language) and syntax highlighting is live from the first
frame.

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config all
python sdk\cli\qeaf.py validate examples\codeeditor-qeapp\build\releases\codeeditor-qeapp.qeapp

# Host simulator (x86_64)
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config release --target x86_64
python sdk\cli\qeaf.py validate examples\codeeditor-qeapp\build\releases\codeeditor-qeapp-x86_64.qeapp

python examples\codeeditor-qeapp\tests\test_project.py
```

ABI v8 packages run on the LinuxViolet runtime (`qeaf-run` on the phone,
`qeaf-run-host` under WSL) and in the bundled simulator
(`build/qeapp-simulator/qeaf-sim.exe`, ABI v9).

## Look

A light Material 3 surface: white app bar / tab strip / editor on a soft
green-grey page (`TH_C_BG`), green accent (`TH_C_ACCENT`) for primary actions,
soft grey controls (`TH_C_KEY`/`TH_C_SOFT`), tonal pills for badges and the
language chip, and a light syntax palette readable on white and on the
soft-green selection highlight. Cards, the run sheet and the context menu use
a 1-px `TH_C_BORDER` outline drawn as a border-coloured rounded rect with the
white surface inset by one, plus `draw_elevation`. **There is no status bar**:
the ROM-style band (fake clock, signal, Wi-Fi, battery) is gone and the app bar
starts at `y = 0`.

## Fonts

The QEAF runtime rasterises every string with its fixed 8×8 ASCII bitmap face
(`qeaf_font8x8`) and ignores `manifest.font`, so the app ships its own
typefaces:

* **Roboto** (Regular and Bold) for all UI chrome, at 12/16/20/24/28 px.
* **Roboto Mono** (Regular) for the code grid and the project-name field, at
  16/20/24/28/30 px. At the default 20 px the code grid is 12 px advance,
  27 px line and 29 px row pitch → 24 rows × 53 columns in the 716 px editor.

Both are anti-aliased 4-bit-alpha bitmap faces baked offline by
`tools/gen_font.py` (Pillow + FreeType) into `src/qeaf_font_data.h`: 15 faces
× 95 glyphs (ASCII 32–126), 111,230 bitmap bytes of ASCII C. `src/qeaf_font.c`
composites each run into a 44×720 RGB565 band with a 16-entry fg-over-bg
blend LUT and commits it with a single `api->blit_pixels()` call (so
`draws (0)` in the simulator report is expected). If `blit_pixels` is absent it
falls back to `qeaf_md_text` / the runtime 8×8 face. `qeaf_font_scale_percent()`
picks the nearest shipped size for each base size, and the editor metrics
(`ed_set_metrics`) follow the mono face.

Regenerate after changing a face, size or the TTF:

```powershell
.venv\Scripts\python.exe examples\codeeditor-qeapp\tools\gen_font.py
```

Roboto comes from the repository's bundled `fonts/Roboto`; Roboto Mono Regular
and its SIL OFL 1.1 license live in `tools/fonts/` (`OFL.txt`).

## What it does

* **Six tabs**, one per language: `main.py`, `main.c`, `index.html`,
  `style.css`, `app.js`, `main.rs`. Tapping a tab (or the language pill) swaps
  the live buffer; each file keeps its own text.
* **Syntax highlighting** for keywords, strings, comments, numbers,
  preprocessor directives, HTML tags/attributes, CSS properties and hex
  colours, drawn as colour runs so a line costs a handful of text calls.
* **System OS keyboard**: tapping the code calls
  `qeaf_ime_request(QEAF_IME_TEXT, "")`; Enter/✓ returns the typed chunk via
  `qeaf_ime_poll` and inserts it at the caret. The app **never draws an input
  keyboard**; it has no key grid and no Telex code. On host preview without
  the system keyboard it shows a message and degrades instead of faking keys.
* **App-owned editing toolbar** above the system keyboard band:
  `TAB < > ^ v UND DEL RET RUN`. `RET` inserts a newline (with auto-indent),
  `DEL` backspaces, `RUN` runs the tokeniser/bracket check sheet.
* **Long-press selection**: holding on a word highlights it, draws two
  draggable selection handles at its ends, and opens a `CUT COPY PASTE ALL`
  menu at the touch point. Dragging a handle moves that end of the selection;
  `ALL` selects the whole file. The layout also supports long-press on the
  project name field (select-all + Copy/Cut/Paste filtered to valid name
  characters).
* **Shared OS clipboard**: Copy/Cut/Paste use `qeaf_clip_set_text` /
  `qeaf_clip_peek` against `/opt/state/clipboard.d` (24-entry history shared
  with Files, browsers and the OS keyboard toolbar). There is no private
  clipboard in the app. The keyboard's own Clipboard toolbar button also
  pastes history items into the active IME field.
* **System font scale**: `qeaf_font_scale_percent()` is read once in
  `create()`; every UI text size and the code grid cell/line pitch/gutter scale
  from it (100% reproduces the default sizes).
* **Touch editing**: tap to place the caret, drag vertically to scroll, and
  the viewport follows the caret when it moves off screen.
* **Hardware keys**: `QEAF_INPUT_KEY` carries Linux input-event codes, mapped
  by `qeaf_keymap.c` (`KEY_A = 30`, `KEY_2 + shift = '@'`); Back/Escape
  clears a selection/menu or leaves the screen.
* **Persistence**: on ABI v7/v8 with `storage.read` + `storage.write.app`
  projects are `.qep` files under the app's private data directory
  (`apps/codeeditor/projects`); without those permissions it falls back to
  RAM slots and says so.

## Layout

Canvas is the app's own 720×1560 surface. The OS keyboard is an overlay drawn
by `qeaf-run` over the bottom ~564 px; the app places its toolbar just above
that band and nothing interactive inside it.

| Band | Height | Content |
| --- | --- | --- |
| app bar | 112 | title, `file - Ln, Col`, language pill (starts at y = 0) |
| tabs | 88 | six file tabs with the active one underlined |
| editor | 716 | gutter, syntax runs, current-line highlight, caret, selection |
| key toolbar | 80 | `TAB < > ^ v UND DEL RET RUN` |
| OS keyboard band | ~564 | reserved for the `qeaf-run` overlay |

## Sources

| File | Role |
| --- | --- |
| `src/main.c` | v8 adapter: screens, selection handles/context menu, IME/clipboard calls, font scaling, input |
| `src/qeaf_editor.c/.h` | live file, caret, scroll, scaled metrics, tap→offset, selection/word helpers, role cache |
| `src/qeaf_toolbar.c/.h` | app-owned editing toolbar geometry + hit test (not an input keyboard) |
| `src/qeaf_keymap.c/.h` | Linux input-event code → character |
| `src/qeaf_samples.c/.h` | the six starter files (ASCII, in rodata) |
| `src/qeaf_font.c/.h` | embedded-face renderer: UI/mono faces, scale lookup, band compositing via `blit_pixels` |
| `src/qeaf_font_data.h` | generated glyph tables (Roboto / Roboto Mono, 15 faces × 95 glyphs, ASCII) |
| `src/qeaf_theme.h` | palette, band metrics, editor grid and keyboard reserve |
| `src/qeaf_store.c/.h` | `.qep` container, RAM and ABI v7 disk backends |
| `src/qeaf_code_buffer.c/.h` | text mutation, selection, undo (no clipboard) |
| `src/qeaf_code_hl.c/.h` | the tokeniser |
| `src/qeaf_code_libc.c` | freestanding `memset`/`memcpy`/`str*` (module only) |
| `tools/gen_font.py` | developer tool: bakes TTF faces into `src/qeaf_font_data.h` (needs Pillow) |
| `tools/fonts/` | Roboto Mono Regular + SIL OFL 1.1 `OFL.txt` |
| `legacy/` | the retired ABI v2 port and the old `qeaf_keyboard.*`; never compiled |

## Tests

* `tests/host_test.c` — 430+ assertions over the freestanding core: buffer
  ops, tokeniser roles for all six languages, tap/scroll clamping, scaled
  editor metrics (12 px cell, 29 px row, 24 rows fit the Python starter),
  word selection/text insert/delete, toolbar bounds and hit-test round trip,
  and the key map. Compiled with the same Zig the module build uses;
  `qeaf_code_libc.c` is excluded because host libc provides it.
* `tests/test_project.py` — manifest (ABI v8 permissions), module structure
  (imports `qeaf_app_api_v8`), both committed architectures, packaging,
  every `src/*.[ch]` is ASCII (the generated font header included), and
  checks that no private keyboard/clipboard sources return to `src/` and that
  no status-bar strings (`05:00`, `78%`, `9:41`, `5G`) ship in the module.

Rendering/IME are covered by the Linux runtime, not by qeaf-sim:

```bash
# WSL/Linux, from LinuxViolet/tools/qeaf
QEAF_HEADLESS=1 QEAF_APP_DATA=/tmp/ce-data \
  ./qeaf-run-host /mnt/d/desktop-webapps/VQEAFEngine/examples/codeeditor-qeapp
```

`QEAF_TEST_TOUCHES` takes canvas coordinates (`x,y,pressed;...`) and can open
the new-project screen, editor, or hold a press while `QEAF_TEST_TICKS=40
QEAF_TICK_MS=16` triggers the long-press selection menu. The keyboard overlay
itself requires the non-headless device runtime.

## Limits, stated plainly

* **No file browser.** The project list is the app's own `.qep` store; source
  files inside a project are the six fixed tabs.
* **ASCII only.** Both embedded faces cover ASCII 32–126 and nothing else;
  any byte ≥ 128 (accents, CJK) renders as `?`. Source files containing them
  would need glyphs baked into `qeaf_font_data.h` first.
* **No horizontal scrolling by drag.** Long lines are clipped to the grid
  columns; the view pans only when the caret moves past the edge.
* **IME commit closes the keyboard.** The OS keyboard returns the typed text
  when Enter/✓ is pressed; tap the code again for another chunk. Existing
  characters are edited with the toolbar (`DEL`, `TAB`, `RET`), selection
  handles and shared clipboard.
* **No status bar.** The ROM-style fake status band was removed: the app bar
  starts at y = 0 and the full height goes to content. Showing the clock,
  signal or battery is the OS shell's job, not the app's.
