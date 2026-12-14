# Hello Native QEAPP project

This is the native QEAPP ABI v6 scaffold. `src/main.c` is a real freestanding
Hello app that talks to the OS only through the framework API v6 table.
`qeaf build` compiles it to a `.qen` module; `qeaf build --target x86_64`
packages the same source for the host simulator.

From the repository root (the folder containing `sdk/` and `framework/`), create a new project:

```text
python sdk/cli/qeaf.py create my-app --native --id org.example.hello --package-name hello-native
```

`create` defaults to `arm64`, the architecture the NovaLinux violet device
installs. Build the host-simulator package with
`qeaf build --target x86_64` (an `-<arch>` suffix is added when the target
differs from the manifest; the manifest on disk stays arm64). The host
simulator executes `x86_64` modules only; arm64 packages are validated for the
device and installed by `qeaf-install`.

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
mismatch, oversized modules, section overruns, and hash mismatches. A
scaffolded project starts with a compiler-written stub; `qeaf build` fails
loudly if both the sources and the module at the entry path are missing,
rather than shipping a valid-but-empty module.

## Status

- Declarative `.qeapp` v1 apps still build and run.
- Native `.qeapp` v6 packages compile to a real `.qen` module. The default
  project manifest is arm64 for the device; `--target x86_64` builds the same
  source for the host simulator (`qeaf simulate`).
- The SDK still validates and runs frozen v2/v3/v4/v5 packages for older apps.
