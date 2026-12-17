# Hello VQGraphies QEAPP project

This is the native QEAPP **VQGraphies** scaffold (ABI v9). `src/main.c` returns
a `vqeabi_app_t` descriptor whose `build()` creates a QEAF page; the bundled
VQEABI bridge draws it through VQE and blits RGB565 bands to the host.

Create a project from the repository root:

```text
python sdk/cli/qeaf.py create my-app --vqgraphies --id org.example.myapp
```

`packaging/package.json` carries `"libraries": ["vqgraphies"]`: `qeaf build`
then compiles the bundled copy in `libs/vqgraphies` (engine, QEAF, AMBER,
VQEABI bridge + default lifecycle, freestanding libc and the embedded
Montserrat TTF) into the same `.qen` as `src/main.c`. No system libc, no
external path and no manual font embedding is needed.

Build:

```text
python sdk/cli/qeaf.py build .                  # arm64 for the violet device
python sdk/cli/qeaf.py build . --target x86_64  # host simulator / LinuxViolet qeaf-run-host
```

ABI v9 modules run on `qeaf-sim.exe` (ABI v9, rebuilt from `sdk/simulator/win32`
for x86_64), LinuxViolet `qeaf-run` (device) and `qeaf-run-host` (x86_64).
Declare `net.internet` in `manifest.json` permissions to use
`vqeabi_net_resolve()` / `vqeabi_net_open()` and friends from `frame()` or a
tap handler.
