# VQGraphies Demo — VQEABI on QEAF ABI v9

A VQGraphies page running as a native QEAPP module. The app only declares a
`vqeabi_app_t` descriptor and builds a QEAF page; the **bundled VQGraphies**
library (`libs/vqgraphies`) does the layout, text and drawing through VQE, and
the VQEABI bridge converts the framebuffer into RGB565 bands for the host.

```
manifest.json              ABI 9, permissions include net.internet
packaging/package.json     "libraries": ["vqgraphies"]  <- SDK links the library
src/main.c                 descriptor + build() page + v9 net probe
native/{arm64,x86_64}/     compiled .qen modules
tests/test_project.py      build, inspect, validate and (with WSL) host run
```

## What the SDK links

`packaging/package.json` opts in with `"libraries": ["vqgraphies"]`. On
`qeaf build` the compiler (`sdk/compiler/vqg.py`) compiles, for the target
architecture and with the SDK's freestanding zig flags:

- VQE engine (`engine/vqe*.c`) and QEAF components (`src/qeaf*.c`);
- the VQEABI bridge (`src/vqeabi.c`, `src/vqeabi_io.c`) and default lifecycle
  (`src/vqeabi_app.c` → `create/start/pause/resume/stop/destroy/on_input/on_tick`);
- the freestanding libc runtime (`src/vqeabi_rt.c`), so the app needs no
  `libc.c` shim;
- the Montserrat TTF embedded as `vqeabi_font_bytes` / `vqeabi_font_size`
  (the symbols `src/main.c` puts in its descriptor).

The app's own `src/*.c` is compiled with `-Wall -Wextra -Werror` and gets the
VQGraphies include paths (`include/`, `engine/`, root). Do not add a second
`libc.c` or your own `create()` in this mode: the runtime and default
lifecycle already define them.

## Build

```sh
.venv/Scripts/python.exe sdk/cli/qeaf.py build examples/vqeabi-demo-qeapp-native --target x86_64
.venv/Scripts/python.exe sdk/cli/qeaf.py build examples/vqeabi-demo-qeapp-native --target arm64
```

Observed x86_64 module: code ~154 KB, rodata ~245 KB (includes the 243 KB
TTF), bss ~7.35 MiB (bound 256 MiB), exports 8, package ~417 KB (limit 512 KiB).

## Run

The prebuilt `qeaf-sim.exe` is ABI v6 and refuses this package. Run it on the
LinuxViolet host runtime:

```bash
cd /mnt/d/os-system/LinuxViolet/tools/qeaf
QEAF_HEADLESS=1 ./qeaf-run-host /mnt/d/desktop-webapps/VQEAFEngine/examples/vqeabi-demo-qeapp-native/build/releases/vqgraphies-demo-x86_64.qeapp
```

Expected log lines (the page's own lines are prefixed `vqg-demo:`):

```
vqg demo: create
vqg demo: font mounted: Montserrat-Medium.ttf (243180 bytes)
vqg demo: started
vqg-demo: ui card@...,... ...x... button@...,... ...x... arena=...
vqg-demo: localhost -> 127.0.0.1 (ABI v9)
```

`localhost -> 127.0.0.1` comes from `vqeabi_net_resolve()` (ABI v9, permission
`net.internet`); without the permission the host answers `-2` and the card
shows `net unavailable (-2)`. Tapping the button logs `vqg-demo: taps N`.
