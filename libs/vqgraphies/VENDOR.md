# VQGraphies (vendored)

This directory is a copy of the VQGraphies graphics library used by
VQEAFEngine native QEAPP apps through the VQEABI bridge.

- Upstream: `D:\os-system\LibraryS\VQGraphies`
- Upstream commit: `56868378c26fb7c10d2f9e060c45c5cc3867d026 2026-12-16 21:50:32 +0700`
- Version: VQGraphies 0.2.0 / VQEABI 1.0.0 (ABI v6..v9)
- Vendored: 2026-12-17, including the ABI v9 (internet sockets) VQEABI
  update applied upstream on the same day.

## What is included

| Path | Contents |
| --- | --- |
| `include/` | public headers: `vqg/`, `qeaf/`, `amber/`, `vqeabi/` (vendored QEAF ABI v1..v9 headers) |
| `src/` | VQGraphies + QEAF + AMBER + VQEABI bridge/lifecycle/runtime sources |
| `engine/` | VQE engine, `fonts/Montserrat-Medium.ttf` (+ notice), `vendor/stb_truetype.h` |
| `docs/` | library documentation (`VQEABI.md`, `VQE.md`, `API.md`, ...) |
| `rust/qeaf/` | safe Rust wrapper crate (builds the C sources from `src/` + `engine/`) |

Not included: host tools, examples, prebuilt archives and `.vqe` packages.
The SDK (`sdk/compiler/vqg.py`) compiles the needed C sources directly from
this copy for freestanding `.qen` builds; set `VQEAF_VQGRAPHIES` to point at
another checkout instead. The `.vqe` packages of this copy are generated from
it by `sdk/tools/vqe.py pack` into `dist/vqe/` (see `docs/VQE.md`).
