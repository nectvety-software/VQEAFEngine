# Hello Native QEAPP project

This is the native QEAPP **ABI v6** scaffold. `src/main.c` is a real
freestanding Material Design sample: it uses the `qeaf_app_api_v6` table for
large scalable text, measured layout, rounded surfaces and elevation. There is
no libc, no syscall and no widget tree. `qeaf build` compiles it to a `.qen`
module for the phone; `qeaf build --target x86_64` packages the same source for
the host simulator.

From the VQEAFEngine repository root, create a new project:

```text
python sdk/cli/qeaf.py create my-app --native --id org.example.hello --package-name hello-native
```

This IDE template targets **arm64** (the NovaLinux violet device), and
`qeaf create` now uses the same default: a freshly scaffolded project installs
on the phone with `qeaf validate --device`. Build the host-simulator package
with `--target x86_64`; the package gets an `-x86_64` suffix and the manifest
on disk stays arm64.

## Global variables across translation units

A module has no run-time relocation, and the loader maps it at an arbitrary
address. If you declare a global in one file and define it in another, keep both
sides **hidden**:

```c
/* shared.h */
__attribute__((visibility("hidden"))) extern int cart_count[5];

/* data.c */
__attribute__((visibility("hidden"))) int cart_count[5] = {2, 0, 5, 1, 4};
```

Otherwise clang cannot assume the symbol is non-preemptible and emits an arm64
GOT reference. `qenlink` **relaxes** that pair into a direct `adrp` + `add`
rather than rejecting it, so a build succeeds either way — but the hidden form
is what the linker aims for and needs no relaxation at all. `-fvisibility=hidden`
on the command line alone is not enough: the header's `extern` declaration is
still default-visible. See `docs/ARM64.md` for the full constraint.

## Project layout

```text
<project>/
  manifest.json              # format_version 2, runtime "native", abi_version 6
  src/main.c                 # freestanding PIC app (create/start/.../destroy)
  native/<arch>/app.qen      # QEAF native module (64-byte header + payload)
  assets/icon.png
  assets/icon.rgba
  packaging/package.json
  tests/test_project.py
  compiler/qecompile.py      # launcher that resolves the shared SDK compiler
  build.py
  README.md
  build/
    releases/<name>.qeapp
    debug/<name>.qeapp
```

## Advanced distribution bundle (`.vqea`)

`.qeapp` is the installable/runnable artifact. VQEAFEngine can additionally
wrap it in a `.vqea` container with optional fonts and advanced assets:

```text
python product/vqeafengine/vqea.py build <project> --config release
python product/vqeafengine/vqea.py validate <project>/build/releases/<name>.vqea
```

`.vqea` is a distribution wrapper, not a runtime replacement; QEAF OS still
installs the embedded `.qeapp`. See `docs/VQEA_FORMAT.md` for the exact layout,
signature and limits. It has no relationship to VXPEngine or `.vxp`.

## What v6 adds over v5

- `measure_text()`: width/height/advance before drawing, for centring and
  clipping without guessing glyph sizes.
- `draw_text_ex()`: explicit size, weight and RGB565 foreground/background.
  Whole 8px cells keep large type crisp; minimum is 16px, not 8px.
- `fill_rounded_rect()` and `draw_elevation()`: Material cards/buttons/chips
  with integer-math corners and layered shadows.
- `qeaf_material.h`: header-only M3 palette, 8px spacing scale, type roles,
  app bar, card and button helpers. All helpers are inline so they create no
  absolute relocations in a `.qen`.

ABI v2-v5 packages continue to build and run unchanged.

## Responsive layout for `.qeapp` and `.vqea`

The scaffold includes `qeaf_responsive.h` and computes its page-switch strip
from `qeaf_resp_metrics_t` instead of a second hard-coded threshold. Use the
same metrics for safe-area bounds, content columns, grids, dialogs and touch
targets:

```c
qeaf_resp_config_t config = {0};
config.output.width_px = output_width_px;
config.output.height_px = output_height_px;
config.output.physical_w_mm = output_width_mm;
config.output.physical_h_mm = output_height_mm;
config.output.transform = output_transform;
config.output.input = QEAF_RESP_INPUT_TOUCH;
config.status = (qeaf_resp_insets_t){0, status_height_px, 0, 0};
config.cutout = cutout_insets_px;
config.ime = ime_insets_px;
config.gesture = gesture_insets_px;
qeaf_resp_metrics_t metrics = qeaf_resp_update(&config);
qeaf_resp_rect_t content = qeaf_resp_content_rect(&metrics, 840);
qeaf_resp_grid_t grid = qeaf_resp_grid(&metrics, item_count, 160, 16, 72,
                                       content.y);
```

Keep the previous metrics and call `qeaf_resp_reflow()` when they change so an
app can retain its page, scroll offset and focused item. The Rust scaffold
exports the matching `qeapp_sdk::responsive` no-std module. A `.vqea` wraps the
same `.qeapp`; it does not change the app's layout code.

The current native app canvas is fixed at 720×1560 and ABI v2–v10 does not
provide physical display dimensions or system insets to a module. Apps can use
the helper with known host metrics today; automatic reflow for every app needs
the host to expose those values in a future ABI.

## Module header

`native/<arch>/app.qen` starts with the 64-byte header documented in
`sdk/compiler/qen.py` and the on-device loader (`qen_loader.c`):

- magic `QEAF-QEN1`
- module version 1, ABI version 6
- architecture id (1 = arm64, 2 = x86_64)
- section sizes (code, rodata, data, bss), entry offset
- FNV-1a 32 payload hash
- zeroed reserved bytes

The SDK and the on-device loader reject bad magic, wrong ABI, architecture
mismatch, oversized modules, section overruns, and hash mismatches. A project
with no C/Rust source and no prebuilt module is a hard build error; the
compiler no longer ships an empty stub.
