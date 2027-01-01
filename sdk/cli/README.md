# QEAF SDK CLI

## Create and build `.vqg` (QEAF OS installable)

Run from this repository root (the folder containing `sdk/` and `framework/`):

```text
python sdk/cli/qeaf.py create my-app --id org.example.hello --package-name hello-qeapp
python sdk/cli/qeaf.py build my-app --config release
python sdk/cli/qeaf.py validate my-app/build/releases/hello-qeapp.vqg --device violet
python sdk/cli/qeaf.py validate my-app/build/debug/hello-qeapp.vqg   # after --config all
```

`create <project-path> [--id org.example.app] [--package-name app-name]`
creates a new scaffold only; it refuses an existing directory. **By default it
scaffolds the native C project** (`hello-qeapp-native`, `format_version: 2`,
`abi_version: 6`, `arm64`) whose build output `<name>.vqg` is a signed ZIP that
QEAF OS's `nova-package` installer accepts. Explicit flags:

- `--native`: same native C scaffold as the default.
- `--rust`: freestanding Rust `no_std` native scaffold (needs `rustup target add
  aarch64-unknown-none x86_64-unknown-none`, **no Zig**).
- `--vqgraphies`: native VQGraphies/VQEABI scaffold on ABI v9.

Bundled libraries are enabled in `packaging/package.json`:
`"libraries": ["vqgraphies"]` or `"libraries": ["vqeaf-pixelfx"]` (or both).
`vqeaf-pixelfx` mirrors its ABI headers into
`framework/application_api/qeaf_pixelfx.h` and `qeaf_pixelfx_player.h`, and
`qeaf doctor` reports its location. Bake `.pfx` clips from an upstream pixelfx
checkout with `python sdk/cli/qeaf.py pixelfx bake --src <pixelfx> --c --fps 15
--out src/fx impacts/hit-spark` (forwards to `libs/vqeaf-pixelfx/tools/pixelfx/bake.mjs`;
requires Node.js). See `docs/PIXELFX.md`.
- `--script`: legacy `format_version: 1` declarative `.qe` script scaffold.
  Builds `<name>.qeapp` (with a note that it is **not** installable on QEAF OS
  `nova-package`), for legacy host tooling only.

ABI range for native `.vqg` on QEAF OS is **2..11**: `abi_version` in
`manifest.json` must equal the `.qen` header ABI (`qen` import string
`qeaf_app_api_v<abi>`). ABI 12 (and ABI <2) is rejected by `validate_manifest`,
`qecompile`, and `nova-package`.

`build <project-path>` and `package <project-path>` use the same signed
compiler pipeline. Both accept `--config release|debug|all`, defaulting to
`release`. Pass `-o` / `--output <path>` to write to an exact file path (must end
in `.vqg` for native projects; requires a single `--config`, not `all`).

```text
python sdk/cli/qeaf.py build my-app --config release -o D:\dist\hello-qeapp.vqg
```

Default outputs stay inside the project, never beside it:

- native format_version 2: `build/releases/<name>.vqg` and `build/debug/<name>.vqg`
  (`-x86_64` / `-arm64` suffix added when `--target` differs from manifest)
- legacy script format_version 1 (`--script`): `<name>.qeapp`

The `.vqg` file itself is a signed ZIP (`ZIP_STORED`, entries
`manifest.json`, `<entry>.qen`, `assets/icon.rgba` 64x64 BGRA, optional
`PUBLISHER.SIG`, `SIGNATURE`) — not a VQFA container, which is what the QEAF OS
`nova-package` installer verifies and extracts. To embed your Ed25519 publisher
signature during a build, set `VQEAF_PUBLISHER_KEY` to your `publisher.key`
(create one with `qeaf publisher init`).

The shared compiler is `sdk/compiler/qecompile.py`. Each generated project's
`compiler/qecompile.py` is an SDK launcher, not a compiler copy; `build.py`
delegates to it. Builds already use ZIP_STORED and add the development HMAC
signature. No separate `--stored` or `sign` step is needed.

## VQEAF Container Format v1.0

`.vqg` and `.vqe` share one container layout (64-byte header, JSON or CBOR
manifest, payload, optional 64-byte trailer) defined in
`docs/VQEAF_CONTAINER_FORMAT.md`. The SDK writes it on request and keeps the
plain ZIP layout as the default that QEAF OS's `nova-package` installs:

```text
python sdk/cli/qeaf.py container build/releases/hello-qeapp.vqg
python sdk/cli/qeaf.py container build/releases/hello-qeapp.vqg --legacy
python sdk/cli/qeaf.py inspect build/releases/hello-qeapp-vqeaf1.vqg
python sdk/cli/qeaf.py validate build/releases/hello-qeapp-vqeaf1.vqg
```

`container <pkg>` writes `<name>-vqeaf1<ext>` from a built package; `--legacy`
(or `--container legacy`) writes the pre-v1.0 ZIP unchanged, so a compatibility
test always has both files. `vqea build --container v1` writes the asset bundle
as a v1.0 container instead of a ZIP; the default stays `zip` and `--legacy` is
an alias for it. `validate`, `inspect` and `vqea validate`/`preview` detect the
`VQFA` magic, so both layouts are accepted by the same command.

## Rust native apps

Install a stable Rust toolchain and both bare-metal targets used by the native
compiler:

```text
rustup target add x86_64-unknown-none aarch64-unknown-none
python sdk/cli/qeaf.py doctor
```

`doctor` reports the selected `rustc`, the two Rust targets, and whether each is
installed. `RUSTC` may name an explicit compiler executable. Cargo is optional;
the package compiler invokes `rustc` directly and does not require crates.io.
The API's direct host tests can be run with
`cargo test --manifest-path sdk/rust/Cargo.toml`.

Create, build, inspect, and validate an arm64 Rust app from the repository root:

```text
python sdk/cli/qeaf.py create my-rust-app --rust --id org.example.rustapp --package-name hello-rust
python sdk/cli/qeaf.py build my-rust-app --config release
python sdk/cli/qeaf.py validate my-rust-app/build/releases/hello-rust.vqg --device
python sdk/cli/qeaf.py preview my-rust-app/build/releases/hello-rust.vqg
python sdk/cli/qeaf.py inspect my-rust-app/build/releases/hello-rust.vqg
```

The bundled host simulator executes x86_64 modules only, so viewing the same
project there takes one extra target (the manifest on disk is not modified):

```text
python sdk/cli/qeaf.py build my-rust-app --target x86_64 --config release
python sdk/cli/qeaf.py simulate my-rust-app/build/releases/hello-rust-x86_64.vqg
python sdk/cli/qeaf.py simulate my-rust-app/build/releases/hello-rust-x86_64.vqg --screenshot panel.png
```

`--screenshot` writes the device panel (1080×2340 on `violet`) as PNG or BMP,
headless, so a layout can be checked without opening the simulator window.

`create` defaults to `arm64`, the architecture NovaLinux Violet installs; pass
`--arch x86_64` only when the project is meant for the host simulator. The same
project can be built for either architecture with `build --target arm64|x86_64`;
when the target differs from the manifest, the output is
`build/<config>/<name>-<arch>.vqg`. Use `--config all` to produce both release
and debug packages for the selected target. From a generated project root,
`python build.py --config all` is equivalent.

A cross-translation-unit global (`extern` in one header, defined in another
file) makes clang emit an arm64 GOT reference, `R_AARCH64_ADR_GOT_PAGE`.
`qenlink` **relaxes** it into a direct `adrp` + `add` instead of failing: a
`.qen` module has no run-time relocation and the loader maps it at an arbitrary
address, so a real GOT entry could never be filled in. Marking the declaration
*and* the definition `__attribute__((visibility("hidden")))` avoids the GOT
entirely. See [docs/ARM64.md](../../docs/ARM64.md).

The generated project contains a private copy of the canonical
[`sdk/rust`](../rust/src/lib.rs) API, so external projects do not depend on the
repository at build time. `Cargo.toml` is valid metadata for editors and Cargo
tools, but `cargo build` is not the `.vqg` packaging path. The app entry is
`src/main.rs`; it uses `#![no_std]` outside the compiler's combined crate,
`panic = "abort"`, `QeappApp`, and `qeapp_app!(YourApp)` to export the C ABI
lifecycle functions.

The compiler in [`sdk/compiler/qenrust.py`](../compiler/qenrust.py) builds one
combined `no_std` binary crate: canonical SDK sources become a private `qeapp`
module and `src/main.rs` becomes a private `app` module. It emits one PIC ELF
object for `x86_64-unknown-none` or `aarch64-unknown-none`, checks the lifecycle
exports, and passes the object to [`qenlink.py`](../compiler/qenlink.py). The
result is the same validated `.qen` used by C apps; there is no Rust runtime,
dynamic loader, libc, allocator, threading, TLS, unwinding, or direct OS syscall
layer. Undefined native symbols and unsupported relocations are build errors.

The default template selects ABI v6 (`ApiV6`). ABI v2-v5 remain supported when
the application type and manifest agree. ABI v7 is opt-in: use `ApiV7` and
`abi_version: 7` to get `now_ms`, storage and the optional `on_tick` hook. A v6
module still receives the v6 table; a v7 module receives the v7 table. Frozen
table sizes are 48, 64, 72, 80, 112 and 144 bytes for v2-v7. All framework
calls remain unsafe C-ABI calls through the validated API table, and
permissions still come from `manifest.json`.

### Rust icon assets

Keep the manifest icon at `assets/icon.rgba`: exactly 64x64 BGRA bytes. To update
it from a PNG without introducing dark transparent-edge fringes, run the shipped
converter and rebuild:

```text
python scripts/png_to_qeapp_icon.py my-rust-app/assets/icon.png my-rust-app/assets/icon.rgba
python sdk/cli/qeaf.py build my-rust-app --config release
```

The converter preserves alpha and propagates color from opaque pixels into
transparent and partially transparent edge pixels. Package bytes remain the
source of app identity; display-only normalization happens in the launcher for
legacy packages.

## Inspect without installing

```text
python sdk/cli/qeaf.py preview my-app/build/releases/hello-qeapp.vqg
python sdk/cli/qeaf.py inspect my-app/build/releases/hello-qeapp.vqg --json
```

`inspect` prints the manifest and the 64-byte `.qen` header (architecture id/name,
ABI, section sizes, imports and lifecycle exports) without executing the module.
It is the quickest way to confirm that an arm64 build really contains
`arch=1`/`native/arm64/app.qen`, and that an x86_64 build contains `arch=2`.

`preview` validates a local signed `.vqg` and prints deterministic JSON.
It accepts declarative v1 and structurally validates native v2 modules without
executing them. Success includes `package_sha256` for the exact package bytes,
`signature_verified: true`,
`signature_scheme: "development-hmac-sha256"`, and
`publisher_authenticated: false`. Failure prints `ERROR [<CODE>]: <message>`
and exits 1.

The reusable API is:

```python
from sdk.qeapp import QEAPPError, preview_package

try:
    info = preview_package("my-app/build/releases/hello-qeapp.vqg")
except QEAPPError as error:
    print(error.code, error.message)
```

This SDK is inspection-only. It does not install packages, modify device
state, or provide a fake desktop package manager. On-device mutations use the
public C API in `system/core/include/vqeaf/qeapp_package.h`; `OK` means a
verified durable p77 save, while `OK_SESSION_ONLY` means RAM-only success.

## Library packages (`.vqe`)

Libraries ship as `.vqe` packages (VQE format 1, the VQGraphies library format):
one ZIP with `manifest.vqe.json`, `checksums.sha256`, `include/`, an optional
static `lib/*.a`, `src/`, `assets/`, `docs/`, `examples/` and, for a bundle,
`payload/*.vqe`. `sdk/tools/vqe.py` builds and checks them; `qeaf vqe` forwards
to it unchanged:

```text
python sdk/cli/qeaf.py vqe pack
python sdk/cli/qeaf.py vqe list dist/vqe/vqeafengine-libraries-0.1.0.vqe
python sdk/cli/qeaf.py vqe verify dist/vqe/*.vqe
python sdk/cli/qeaf.py vqe resolve dist/vqe/vqeafengine-libraries-0.1.0.vqe build/suite
python sdk/cli/qeaf.py vqe resolve dist/vqe/vqgraphies-amber-0.2.0.vqe build/amber --repo dist/vqe
```

`pack` compiles the five VQGraphies layers (engine, vqg, qeaf, amber, vqeabi)
from `libs/vqgraphies` with zig, wraps the thirty-seven header-only framework
libraries (`org.vqeafengine.*`) from `framework/application_api` and
`framework/render`, and writes 55 `.vqe` files plus `SHA256SUMS.txt` to
`dist/vqe/`; the bundle `vqeafengine-libraries-0.1.0.vqe` carries all
fifty-three as `payload/*.vqe`.
`resolve` writes a merged consumer tree with `vqe-resolve.json` (include dirs,
libs, link order — dependents first). The format, package table and limits are
in [docs/VQE.md](../../docs/VQE.md).

## Package name management

`packaging/package.json` contains only this versioned packaging metadata
(the example above selects `hello-qeapp`):

```json
{"format":"qeapp-packaging","format_version":1,"name":"hello-qeapp"}
```

- `manifest.id`: runtime identity, such as `org.example.hello`.
- `manifest.name`: display name.
- `packaging.name`: output basename, without `.vqg`.

Edit only `packaging/package.json` to rename future build outputs without
changing app identity. Names must match `[a-z0-9]+(?:[-_][a-z0-9]+)*`, be at
most 64 characters, and not be Windows reserved names (for example `con`
or `nul`). Uppercase, spaces, path separators, extensions, and empty names
are invalid. Renaming the project directory does not replace this metadata.

## App-local builds and tests

From the generated app root (for example `<repo>/my-app`):

```text
python build.py --config all
python -m unittest discover -s tests -v
```

App-local `build.py` defaults to `all`, unlike the CLI's `release` default.
Tests build in temporary directories and check manifests, scripts, release
and debug packages, signatures, package renaming, and invalid names.

For an external project, use Windows PowerShell (choose an existing parent
for the new project directory):

```powershell
Set-Location "<repo>"
python .\sdk\cli\qeaf.py create "D:\Apps\my-app" --id org.example.hello --package-name hello-qeapp
$env:VQEAF_SDK = "<repo>\sdk\cli\qeaf.py"
Set-Location "D:\Apps\my-app"
python .\build.py --config all
python -m unittest discover -s tests -v
```

For a build alone, an explicit SDK path is an alternative:

```powershell
python .\build.py --config all --sdk "<repo>\sdk\cli\qeaf.py"
```

Keep `VQEAF_SDK` set for external app tests. Without an explicit SDK path or
that variable, the launcher searches ancestor directories for the SDK repo.

## Package boundaries

Release packs the compiled entry, assets, manifest, and `SIGNATURE`, not
packaging metadata, tests, compiler launchers, or build scripts. Sorted
`.qe` sources under `libs/` are concatenated after the entry. Debug also includes
`debug/source-map.json` and original sources; it does not enable a debugger.
ZIP timestamps are deterministic. Development builds are not size-limited: the
package byte and entry ceilings default to the 4 GiB zip-bomb guard, and
`VQEAF_QEAPP_MAX_BYTES` / `VQEAF_QEAPP_MAX_ENTRIES` can impose a smaller budget
when a test needs one. Printed text is capped at 511 bytes including newlines.
A declared runtime icon must
be `assets/icon.rgba` with exactly 64×64×4 bytes. Native v2 manifests declare
exactly one architecture; the scaffold's `.qen` stub uses the manifest ABI and
defaults `min_api` to that ABI. Metadata/runtime ABI stays
v1. Signing uses a shared development HMAC key, not production trust.

LinuxViolet's `qeaf-install` calls `/usr/bin/qeaf-verify` before extraction,
which validates the ZIP hygiene, the mandatory HMAC-SHA256 `SIGNATURE`, the
optional Ed25519 `PUBLISHER.SIG`, manifest/id/version/entry/icon/architecture
(arm64) and the `.qen` module, and applies Android-like update rules (same
publisher fingerprint, no version downgrade unless `--allow-downgrade`). Package
size and entry count are not limited by the OS. `qeaf validate --device`
mirrors those checks on the PC. See
[docs/OS_ALIGNMENT.md](../../docs/OS_ALIGNMENT.md) and
[docs/SIGNING.md](../../docs/SIGNING.md).

An optional `"orientation": "landscape"` manifest field is an OS extension:
LinuxViolet's `qeaf-run` rotates the display and uses a 1560x720 canvas; the
bundled `qeaf-sim` is fixed to 720x1560. It does not change ABI v6.

ABI v7 adds `now_ms`, `on_tick` and app-private storage. The bundled
`qeaf-sim.exe` implements ABI v2..v9: its sources live in `sdk/simulator/win32`
and `qeaf simulate` rebuilds it with zig whenever the binary is missing or older
than the sources (arena bound raised to 256 MiB by `sdk/tools/sim_arena_bound.py`).
v7, v8 and v9 packages run headless on the host; see
[docs/ABI_V7.md](../../docs/ABI_V7.md), [docs/ABI_V8.md](../../docs/ABI_V8.md)
and [docs/ABI_V9.md](../../docs/ABI_V9.md).

The package layout is documented in [docs/README.md](../../docs/README.md)
(index), [docs/VQG_FORMAT.md](../../docs/VQG_FORMAT.md) and
[template_qeapp_native/README.md](../../template_qeapp_native/README.md)
(module header). These are host-side build and test instructions, not flashing
instructions or hardware-support claims.
