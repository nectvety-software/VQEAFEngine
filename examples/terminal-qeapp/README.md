# Terminal QEAPP

Native QEAPP for VQEAF OS: a terminal screen drawn straight into the 720x1560
app canvas with the only drawing primitive the app ABI has (`draw_text`, plus
`draw_text_weighted` on ABI v4). It is not a shell: the runtime forwards no
input, so this is an honest terminal *view* of what the app can measure.

```powershell
python sdk\cli\qeaf.py build examples\terminal-qeapp --config release
python sdk\cli\qeaf.py validate examples\terminal-qeapp\build\releases\terminal-qeapp.qeapp
python -m unittest discover -s examples\terminal-qeapp\tests -v
```

Copy the package to the QEAFRESCUE volume, install it (Trình cài đặt or
`install TERMINAL.QEAPP`), then open **Terminal** in Ứng dụng → Đã cài and press
**Chạy trên thiết bị**. The rescue verb `qeapp TERMINAL.QEAPP` runs the same
package without the UI.

## What is on screen

Every line is measured at run time through the API table:

- `api table size` and `api abi_version`, read from the table passed to `create()`;
- one `request_permission()` call per declared permission (granted/denied);
- a `read_file()` probe that reports the runtime's real refusal (the device
  runtime grants no storage yet).

Nothing is a hardcoded status, and no file list is invented.

## Limits, stated plainly

- **No keyboard.** `qeaf-run` does call `on_input`, but only from raw touch
  events on `/dev/input` (`input_open()` + `handle_events()`); there is no key
  path into a running app. So the prompt cannot be typed into on the phone. The
  app draws a boot report and a prompt; it does not pretend to accept keys.
- **Small glyphs.** `draw_text` is an 8x8 ASCII face with no scaling, so 90
  columns fit the 720-wide canvas and the phone upscales them 1.5x to the panel.
- **ASCII only.** The device raster maps every byte >= 128 to `?`, so the UI
  text is ASCII on purpose.

## arm64 build notes (learned on hardware)

- `qenlink` resolves PC-relative references and now also handles aarch64 GOT
  pairs (`R_AARCH64_ADR_GOT_PAGE` / `LD64_GOT_LO12_NC`), which it relaxes into a
  direct `adrp` + `add` — a module has no run-time relocation, so a real GOT
  entry could never be filled in. What is still rejected: absolute addresses and
  pointer tables that need a load-time relocation, so `static const` arrays of
  pointers remain unsupported and decimal output is built by repeated
  subtraction instead of `%`/`/`. See `docs/ARM64.md`.
- The AArch64 QEMU gate boots with the MMU off, where memory is Device type and
  an **unaligned access faults**. clang vectorises byte fills into 8-byte
  stores, so the buffer loops here write through `volatile` and the string
  buffer is `aligned(16)`; without that the module dies with an alignment Data
  Abort mid-`start()` (the failure looked layout-dependent because it depended
  on where the buffer landed in `.bss`).
