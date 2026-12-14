# VQEAF Gamepad demo (portrait, ABI v6)

Full-screen platformer sample with an **analog joystick** and **no app bar,
title bar or control shelf**. The world uses the whole 720×1560 canvas; the
joystick, jump button and visual SFX are overlays.

```
src/main.c        level, joystick policy, animation, visual FX
qeaf_game.h       fixed-point physics, tiles, sprites, animation, camera
```

## Build

```bat
:: arm64 for the phone (manifest default)
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\gamepad-qeapp-native --config release

:: x86_64 for qeaf-sim
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\gamepad-qeapp-native --target x86_64 --config release
```

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\gamepad-qeapp-native\tests\test_project.py -v
```

The tests prove:

- the joystick moves the player (`joystick 677`, `px` increases);
- the walk animation advances (`anim 2`/`3`);
- the world is drawn across the canvas and there is no `VQEAF Game Engine`
  title/app bar in the draw list;
- a jump spawns the visual dust SFX and increments the counter;
- the arm64 package has `arch=1`, ABI v6, and validates for violet.

## Audio limit

**ABI v6 has no audio entry.** There is no `play_sound`, PCM buffer or mixer in
the v6 table, so this sample cannot play real sound effects. The SFX here are
visual dust/sparkle particles and their log counter. Real audio needs an ABI v7
and an OS mixer; do not describe visual particles as audio.
