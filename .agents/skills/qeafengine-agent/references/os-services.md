# OS services rules — system keyboard, shared clipboard, system font size

Hard rules for any agent writing or reviewing QEAPP apps and the QEAF runtime.
Usage guide: `docs/KEYBOARD.md`, `docs/OS_SERVICES.md`. Canonical prompts:
`docs/KEYBOARD_PROMPT.md` (IME) and `docs/OS_SERVICES_PROMPT.md` (clipboard +
font scale). Status: **implemented in ABI v8** (`qeaf_app_api_v8`,
`framework/application_api/qeaf_os_services.h`, Rust `ApiV8`); ABI v6/v7
signatures and tables stay frozen.

## Keyboard (never draw your own)

- NEVER define a key layout table, draw letter/digit keys, keep a
  `*keyboard.c/.h` input layer, or implement Telex in an app. Text entry goes
  through the system keyboard via `qeaf_ime_request(api, kind, initial)` +
  per-frame/`on_tick` `qeaf_ime_poll(api, out, cap)` (1 = done, -1 =
  cancelled, 0 = waiting), `qeaf_ime_cancel(api)` to abort.
- Kinds: `QEAF_IME_TEXT` (letters page, Telex VI), `QEAF_IME_NUMERIC`
  (digits page, PIN/IP), `QEAF_IME_PASSWORD` (letters, NO Telex, never
  logged, no clipboard). Exactly one field owns the keyboard at a time.
- App-owned edit toolbars (arrows, Tab, Undo, Delete, Return, Run) are
  allowed — they sit ABOVE the system keyboard band (last ~564 px of the
  720×1560 canvas); they are not an input keyboard.
- Host preview headless has no system IME: `qeaf_ime_request` returns -1 and
  the app degrades quietly. Never silently draw a fake keyboard instead.
- The OS keyboard toolbar has a Clipboard button fed by the shared history
  (TEXT only, not for PASSWORD/NUMERIC); its drawing/hit-test lives in
  `tools/ui-kit/nova-kb.c` (`kb_clip_*`) and the QEAF runtime overlay.
- Reference implementation: `examples/codeeditor-qeapp` (ABI v8). Its old
  `qeaf_keyboard.*` is retired to `legacy/` and tests ban it from `src/`.
- Any other example still drawing a keyboard is a legacy offender: convert it
  before extending its input UI; do not copy its key grid.

## Clipboard (one shared history, never per-app)

- NEVER keep a private RAM clipboard as the source of truth, and never invent
  a per-app copy/paste file. Remove buffer clip fields/functions when
  converting an app. All copy/paste goes through
  `qeaf_clip_set_text/uri/file`, `qeaf_clip_peek(want_kind, out, cap)`,
  `qeaf_clip_count()`, `qeaf_clip_clear()`.
- On device and Linux host `qeaf-run-host` the store is the OS-wide
  `/opt/state/clipboard.d` (or `NOVA_STATE_DIR` for tests; kinds
  TEXT/FILE/IMAGE/URI, newest-first, max 24, dedup-to-front, legacy
  `/opt/state/clipboard` mirrored) — the same store Files, browsers and the
  OS keyboard history use, so content copies across apps and survives
  reboots. The prebuilt v6 `qeaf-sim` cannot run v8 modules at all.
- Long-press context menus drawn by the app are fine and encouraged. Required
  UX: long press highlights a word/line, draws two draggable handles at the
  selection start/end, and opens a menu at the touch point with
  Cut/Copy/Paste/Select All. Copy/Cut calls `qeaf_clip_set_text`; Paste calls
  `qeaf_clip_peek` and replaces the selection/caret. Paste targets: text
  fields take TEXT/URI (or IME paste); file views take FILE/IMAGE paths.
- NEVER put secrets on the clipboard: password/PIN field content must never
  reach `qeaf_clip_set_*` or the history, and there is no Copy affordance
  for such fields. The history persists on disk by design.
- `clip_set_file` requires `storage.read` in the manifest and rejects paths
  that are not existing regular files.

## Font size (respect the OS setting)

- Read `qeaf_font_scale_percent(api)` once at startup (85–150, default 100;
  missing v8 table = 100) and multiply the app's text sizes by it before
  calling the stock text drawing APIs. The QEAF raster rounds down to whole
  8 px cells, so scale in cell units (base/8 → nearest scaled cell → ×8);
  never hard-code a different zoom factor and never bake text into bitmaps at
  a fixed size to dodge scaling.
- On LinuxViolet the same `/opt/state/font_scale` percent drives nova-ui
  (`nv_text`) and the VQE shell (`shell_font`); apps restart to pick up a
  changed value — do not poll it mid-session expecting a live reflow.

## Review checklist for generated app code

1. No key-grid drawing, no private `*_keyboard.h` input layer, no
   hand-written Telex in app code; only `qeaf_ime_*` for text entry.
2. Every copy/cut calls `qeaf_clip_set_*`; every paste calls `qeaf_clip_peek`
   or uses the OS keyboard paste button.
3. Long press shows selection highlight + draggable handles + Copy/Paste
   menu (Checklist for any text view/field).
4. Text sizes derive from `qeaf_font_scale_percent()`.
5. Password/PIN paths never touch clipboard or logs.
6. Module manifest `abi_version: 8`, imports `qeaf_app_api_v8`, and tests
   cover the v8 behavior; runtime/host changes keep v6/v7 frozen.
