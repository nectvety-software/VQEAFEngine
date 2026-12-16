# Gamepad UI — `qeaf_gamepad_ui.h`

A reusable, header-only virtual gamepad for QEAF apps: a glossy analog stick
and a diamond of A/B/X/Y face buttons with multi-touch, press animation and
edge masks. No libc, no allocation, no assets.

![preview](docs/preview.png)

## API

```c
#include "qeaf_gamepad_ui.h"

qeaf_gamepad_t gp;
qeaf_gamepad_init(&gp);
qeaf_gamepad_layout_landscape(&gp, 1560, 720); // or _portrait / custom layout

/* on every qeaf_input_event_t */
qeaf_gamepad_feed(&gp, event);

/* once per tick */
qeaf_gamepad_tick(&gp, dt_ms);
if (qeaf_gamepad_axis_x(&gp) < -250) turn_left();
if (qeaf_gamepad_pressed(&gp, QEAF_GP_A)) fire();
qeaf_gamepad_clear_edges(&gp);

/* once per frame, after the game */
qeaf_gamepad_draw(api, &gp);
```

- Multi-touch: one finger can hold the stick while another presses a face
  button; buttons and the stick have independent pointer ownership.
- `axis_x/y` return -1000..1000 with a dead zone; the stick is clamped to its
  radius and the knob follows at half speed.
- Button bits: `QEAF_GP_A`, `B`, `X`, `Y`; `held`, `pressed` and `released`
  masks. `clear_edges` clears only the one-frame edge bits.
- Layout presets for 1560×720 landscape and portrait, plus a custom
  `qeaf_gamepad_layout()`.

## Visual language

- Deep navy base, cyan analog glow, breathing ring while the stick is held.
- Four cardinal ticks light up with the axis; dotted trail from centre to knob.
- Face buttons use the Xbox colour order: A green, B red, X blue, Y yellow.
- Pressed buttons sink 3 px, shrink 2 px, show a coloured halo ripple, and
  switch their glyph to white. Each button has a soft elevation and specular
  highlight.
- Labels are drawn with a tiny 5×7 vector font, so there is no font/asset
  dependency.

## Demo QEAPP

`src/main.c` is a portrait 720x1560 demo (the prebuilt qeaf-sim is portrait):
it draws a dark canvas, the library and a title; input is touch, no assets,
no audio. The library also ships the 1560x720 landscape preset used by DOOM.
Build:

```sh
python sdk/cli/qeaf.py build examples/gamepad-ui-qeapp-native --config release
```

Output: `build/releases/vqeaf-gamepad-ui.qeapp` (arm64) and
`vqeaf-gamepad-ui-x86_64.qeapp` for the VM.

Host preview (fake v6 API → RGB565 PPM):

```sh
gcc -O2 -I framework/application_api \
    examples/gamepad-ui-qeapp-native/tests/preview.c -o /tmp/gamepad-preview
/tmp/gamepad-preview /tmp/gamepad-ui.ppm
```

The test injects a dragged stick plus held A and X, then verifies axes and
button edges (`axis=-877,188 A=1 X=1`). The VM can run the x86 package. Note: the prebuilt qeaf-sim scanout swaps the
R/B channels of RGB565, so its screenshots show red where the device shows
blue; the host preview and the device use RGB565 order.

```sh
python sdk/cli/qeaf.py simulate examples/gamepad-ui-qeapp-native/build/releases/vqeaf-gamepad-ui-x86_64.qeapp --device violet --screenshot out.png
```

## DOOM integration

`examples/doom-qeapp-native/src/nova_platform.c` uses this library instead of
its own circles. The mapping is app-defined:

| Face button | DOOM key |
|---|---|
| A (green, bottom) | fire (Ctrl) |
| B (red, right) | use (Space) + menu confirm (Y/Enter) |
| X (blue, left) | run (Shift) |
| Y (yellow, top) | menu forward (Enter) |

The stick emits the four arrow keys with a 250-unit threshold.
