# DOOM — native QEAPP (doomgeneric port)

DOOM shareware (`doom1.wad`) running inside a `.qeapp` module. Doom keeps its
native 320×200 palette framebuffer; the QEAF platform layer expands it to
RGB565 and blits it at 3× into the 1560×720 landscape canvas (960×600,
centred).

- Engine: [doomgeneric](https://github.com/ozkl/doomgeneric) (GPL-2.0), see
  `LICENSE-DOOM.txt`.
- IWAD: DOOM shareware 1.9, see `LICENSE-DOOM-WAD.txt`.
- No audio: QEAPP ABI v7 has no audio output, and Doom's `FEATURE_SOUND` is
  disabled. The game is silent.
- No libc: `src/nova_libc.c` provides malloc/free/printf/string/math and a
  read-only WAD file backend; `src/include` headers are freestanding subsets.

## Build

The package contains a 4.2 MiB WAD. Development builds have no package size
ceiling, so no environment override is needed:

```sh
python sdk/cli/qeaf.py build examples/doom-qeapp-native --config release
```

Output: `build/releases/vqeaf-doom.qeapp` (~4.8 MiB).

## Icon

`assets/icon.rgba` (64×64 BGRA, straight alpha, 16384 bytes) is redrawn from
the Play Store key art kept at `design/icon-512.png`:

```sh
python examples/doom-qeapp-native/tools/make_icon.py
```

The script premultiplies the 512×512 source, Lanczos-resamples every channel
to 64×64 in float32, applies a mild unsharp mask clamped to alpha (no halo
past the squircle edge), then unpremultiplies back to BGRA.
`assets/icon-64.png` is decoded from the exact bytes written to `icon.rgba`,
so the preview cannot drift from what the launcher shows. The source's
continuous rounded-square mask is preserved: only the corners are
transparent.

### Runtime prerequisite (important)

Doom has global pointer tables (`states[]`, `mobjinfo[]`, `weaponinfo[]`,
string tables). A `.qen` module has no load-time relocations, so the module is
linked for a fixed image base and the loader must map it there. This tree's
`qenlink.py` accepts data `R_AARCH64_ABS64`/`R_X86_64_64` relocations and
LinuxViolet's `qen_loader.c` maps modules at `0x40000000`. A stock older
`qeaf-run` will reject or mis-execute this module. The runtime also needs the
`read_file` ceiling raised from 1 MiB to 32 MiB for the WAD (done in
`qeaf_host.c`). Build/flash the matching LinuxViolet image or deploy the new
`/usr/bin/qeaf-run` before launching.

## Install

```sh
/usr/bin/qeaf-install /opt/storage/doom.qeapp
# restart nova-shell so it rescans /opt/apps, then tap DOOM
```

## Controls

- Keyboard: arrows move/turn, Ctrl fire, Space use, Shift run, Alt strafe,
  Enter menu forward, Y menu confirm, Esc menu.
- Touch gamepad (painted in the black side bars by `qeaf_gamepad_ui.h`):
  - left analog stick: dead zone, emits the four arrow keys (diagonals press
    two);
  - right diamond: **Y** top / yellow = menu forward (Enter), **X** left /
    blue = run (Shift), **B** right / red = use (Space + Y/Enter for menu
    confirmation), **A** bottom / green = fire (Ctrl).
- OS Home gesture (swipe up from the bottom) exits; the app is landscape.

## Verification

- Live launch on violet: DOOM title screen rendered in the 1560×720 canvas.
- Headless `QEAF_TEST_TICKS=20` and `30`: WAD read, `start()=0`, ticks and
  snapshot succeeded (`/tmp/d20.ppm`, `/tmp/d30.ppm`).
- Headless touch injection (`QEAF_TEST_TOUCHES`) on the virtual gamepad opened
  the Doom menu, confirmed **New Game** with B, chose a skill level and started
  E1M1 (`doom-menu.ppm` / `gp-game.ppm`). The HUD, level geometry, joystick and
  A/B/X/Y overlay are visible in the snapshot.
- In-level movement/shooting with the stick and A button was not measured; it
  is the next check.
- The E1M1 capture used the earlier inline pad. The current build links the
  shared `qeaf_gamepad_ui.h`; its host preview is `examples/gamepad-ui-qeapp-native/docs/preview.png`,
  and a device retest of the rebuilt package is pending.

## Known limits

- Fixed-base QEN modules are a runtime contract: the loader must map at
  0x40000000. Two modules cannot share that address in one process.
- The package is >512 KiB (4.2 MiB WAD). The SDK build no longer caps package
  size; only an older SDK or an installer that still enforces the retired
  512 KiB ceiling would reject it.
- Doom software-renders 320×200 and the host blits 600 rows/frame; 1080p is not
  involved, but long demos still cost CPU.
- No audio, no save-game writes (stdio writes are stubbed), no network.
