# Rust toolchain (`crates/`)

Desktop tools for the QEAF ecosystem. This workspace is **std** and separate from
`sdk/rust/` (the `no_std` SDK that runs inside a `.qen`).

| Crate | Role |
|---|---|
| `qeaf-format` | `.qen` header/builder/validator, QEAPP manifest parsing and validation |
| `qeaf-zip` | Bounds-checked ZIP reader (stored + deflated), raw inflate, deterministic stored writer |
| `qeaf-sign` | SHA-256, HMAC-SHA256, hex |
| `qeaf-pack` | `.vqg` assembly, HMAC signing, read-only verification |
| `qeaf-vqea` | gói `.vqea` đời cũ: assembly, signature, validation, extraction (tương thích) |
| `qeaf-cli` | `vqeaf` binary: `version`, `doctor`, `inspect`, `validate`, `package`, `vqea …`, `forge …` |
| `vqg-forge` | Rust port of the `codeart2d` core from `agent-sprite-forge` (MIT): `pixelspec.v1` sprites, `rig_anim.v1` motion, `layout_spec.v1` maps, `fx.v1` effects → PNG/BGRA/RGB565 atlases and C headers for `qeaf_game.h` |
| `vqg3d` | Unified 2D/3D graphics core porting algorithms from three.js, PlayCanvas, Babylon.js, LittleJS, q1k3 and WaveFunctionCollapse; C runtime `framework/application_api/qeaf_gfx.h` |

Build/test (offline-capable when the registry cache contains the locked
versions):

```sh
cargo test --locked
cargo build --locked -p qeaf-cli
./target/debug/vqeaf doctor
```

On Windows the binary is `target\debug\vqeaf.exe`. If `cargo test --offline`
fails to resolve a locked dependency, run `cargo fetch` once or use
`cargo test --locked`; do not edit `Cargo.lock` to match a stale local cache.

Main commands:

```sh
vqeaf version
vqeaf doctor
vqeaf inspect  <package.vqg> --json
vqeaf validate <package.vqg>
vqeaf package  <project-dir> --config release
vqeaf vqea build|validate|inspect|extract|library ...   # gói .vqea cũ (tương thích)
```

`vqeaf package` packages a project that already has a compiled `.qen`; it does
not invoke `rustc`/Zig and does not replace `qeaf.py build`.

Golden data comes from the Python SDK, which stays the oracle until a Rust
implementation is proven byte-equal:

- `crates/qeaf-format/tests/fixtures/` from `sdk/compiler/qen.py`;
- `crates/qeaf-zip/tests/fixtures/` from Python `zlib`/`zipfile`;
- `crates/qeaf-pack/tests/fixtures/golden.vqg` from `qeaf.py build`;
- `crates/qeaf-vqea/tests/fixtures/golden.vqea` from `vqea.py build` (legacy).

Regeneration scripts live next to each fixture set. Do not commit `target/`.
