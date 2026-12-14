# VQEAF Gamepad Landscape demo (ABI v6 + OS orientation)

Full-screen **1560×720 landscape** platformer with an analog joystick, no app
bar/title bar, animation and visual SFX.

The manifest opts into the OS display mode:

```json
"orientation": "landscape"
```

LinuxViolet's `qeaf-run` sets the display rotation and gives the module a
1560×720 logical canvas. The ABI v6 table is unchanged; a runtime without this
extension still sees the default 720×1560 canvas, so this sample needs a
`qeaf-run` build that understands `orientation`.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\gamepad-landscape-qeapp-native --target arm64 --config release
```

`qeaf-sim` is fixed to the portrait canvas and **cannot** prove this sample.
Use the LinuxViolet host runtime or the phone:

```bat
QEAF_HEADLESS=1 QEAF_TEST_TOUCHES="260,590,1;260,590,1;260,590,0" ^
  QEAF_SNAPSHOT=land.ppm D:\os-system\LinuxViolet\tools\qeaf\qeaf-run-host ^
  examples\gamepad-landscape-qeapp-native\build\releases\vqeaf-gamepad-landscape-x86_64.qeapp
```

The snapshot header must be `P6 1560 720`.

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\gamepad-landscape-qeapp-native\tests\test_project.py -v
```

Tests check the manifest orientation, arm64 module, joystick movement,
animation frames, rendered graphics, and dust SFX. They skip the runtime part
if the LinuxViolet `qeaf-run-host`/WSL is unavailable.

## Audio limit

ABI v6 has no audio entry. The sample's SFX are **visual** dust/sparkle
particles; real audio requires an ABI v7 and an OS mixer.
