# VQEAF Flappy Bird (native QEAPP v6)

A complete full-screen Flappy Bird sample for the QEAPP canvas **720×1560**.
It uses only the ABI v6 table and the header-only `qeaf_game.h` helpers:

- bird gravity and tap-to-flap physics in Q16.16 fixed point;
- three scrolling pipe pairs with a deterministic random gap;
- score, best score, retry, pause/resume and lifecycle logging;
- procedural bird, pipes, clouds, sky, ground and icon;
- visual SFX particles for flaps, scoring and crashes (ABI v6 has no audio).

There is no app bar, title bar or control shelf: the game owns the whole
canvas. Tap anywhere to start, flap and retry.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\flappy-bird-qeapp-native --target arm64 --config release
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\flappy-bird-qeapp-native --target x86_64 --config release
```

Outputs:

```text
build/releases/vqeaf-flappy-bird.qeapp          # arm64
build/releases/vqeaf-flappy-bird-x86_64.qeapp   # host simulator
```

## Run

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py simulate ^
  examples\flappy-bird-qeapp-native\build\releases\vqeaf-flappy-bird-x86_64.qeapp ^
  --device violet --screenshot build\releases\flappy.png
```

The simulator uses **panel** touch coordinates: canvas `(x,y)` becomes panel
`(x*1.5, y*1.5)`. Tap the middle of the screen (`540,1170`) to flap.

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\flappy-bird-qeapp-native\tests\test_project.py -v
```

The tests build both architectures, validate the arm64 package, start the
game, score a pipe, hit a pipe and the ground, retry, and inspect rendered
frames. They skip the simulator half if `qeaf-sim.exe` is unavailable.

## Runtime clock limitation

ABI v6 has no `now_ms()` and LinuxViolet calls `on_input()` only for input
events. The game therefore advances **three 16 ms physics steps per touch
event**; release events keep the world moving after a tap. This is a real
constraint of the current runtime, not a fake clock. A future ABI with a
frame/timer callback can replace `on_input` stepping without changing the
physics or rendering code.

Best score lives in the module's `.bss` for the current process only. ABI v6
has no write API, so this sample does not claim persistent high scores; that
needs the ABI v7 storage draft to be implemented end-to-end.

Audio is not available in ABI v6. The flap, score and crash sounds are visual
particle bursts for now; real SFX need an ABI v7 audio mixer.
