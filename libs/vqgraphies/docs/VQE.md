# VQGraphies `.vqe` component packages

A `.vqe` is the library package format of the VQGraphies family — the
counterpart of Android's `.aar` / `.jar`. One `.vqe` carries one layer of the
library: a manifest, its public headers, a prebuilt static archive, the layer
sources, its assets and its documentation. A consumer unpacks the package (and
its dependencies) and builds against it without having the VQGraphies tree.

The format follows the naming of the other packages on the OS
(`.qeapp`, `.vqea`): a ZIP with a root `manifest.vqe.json` that starts with
`"format": "vqe"`.

## 1. How it maps to jar / aar

| Android | `.vqe` | What it is here |
| --- | --- | --- |
| `.jar` | `kind: "engine"` or `"component"` | compiled layer archive plus its public API records |
| `.aar` | same | manifest + `include/` headers + `lib/*.a` + `assets/` + `docs/` |
| `META-INF/MANIFEST.MF`, `AndroidManifest.xml` | `manifest.vqe.json` | identity, version, target, dependencies, components |
| `classes.jar` | `lib/lib<layer>.a` | prebuilt static archive for the layer |
| `R.txt` | `components[]` | exported components: name, symbol, header, summary |
| Maven POM dependencies | `dependencies[]` | package ids with version constraints |
| `assets/` | `assets/` + `assets[].install` | runtime files (the Montserrat font) |
| `.vqea` | `kind: "bundle"` | `payload/*.vqe` members, the whole suite in one file |

## 2. Container layout

```
manifest.vqe.json      identity, dependencies, components, every declared path
checksums.sha256       SHA-256 of every other entry, "<hash>  <path>" lines
include/               public headers (include/vqe.h, include/<layer>/*.h)
lib/                   prebuilt static archive for this layer
src/                   layer sources, for rebuilding from source
assets/                runtime assets; assets[].install says where to put them
docs/                  layer documentation
examples/              sample consumers shipped by the package
payload/               (bundle only) member .vqe files
```

`checksums.sha256` covers `manifest.vqe.json` and every other file except
itself; a single changed byte fails verification.

### Manifest

`manifest.vqe.json` of `org.vqgraphies.amber` (excerpt):

```json
{
  "format": "vqe",
  "format_version": 1,
  "id": "org.vqgraphies.amber",
  "name": "VQGraphies AMBER",
  "version": "0.2.0",
  "kind": "component",
  "description": "AMBER: 14 instrument-style components in charcoal and cream...",
  "architecture": ["x86_64"],
  "target": "x86_64-w64-mingw32",
  "dependencies": [
    { "id": "org.vqgraphies.engine", "version": "=0.2.0" },
    { "id": "org.vqgraphies.qeaf", "version": "=0.2.0" }
  ],
  "components": [
    { "name": "card", "symbol": "amber_card",
      "header": "include/amber/amber.h", "summary": "Framed instrument card" }
  ],
  "include_dirs": ["include"],
  "headers": ["include/amber/amber.h"],
  "libs": [
    { "group": "amber", "path": "lib/libamber.a",
      "type": "static", "system": [] }
  ],
  "assets": [],
  "docs": ["docs/AMBER.md"],
  "examples": ["examples/demo.c"]
}
```

| Field | Meaning |
| --- | --- |
| `format`, `format_version` | `"vqe"`, `1`. Required. |
| `id` | reverse-DNS package id; dependencies refer to it |
| `name`, `version` | display name and `X.Y.Z` version |
| `kind` | `engine` (base runtime), `component` (a component layer), `bundle` (payload of `.vqe` members) |
| `description` | one-line summary |
| `architecture`, `target` | architectures the prebuilt archive runs on, and the compiler triple that built it |
| `dependencies` | ordered list of `{id, version}`; constraint is exact `=X.Y.Z`, `>=X.Y.Z` or bare `X.Y.Z` |
| `components` | exported components: `name`, `symbol` (function or `prefix_*` pattern), `header`, `summary` |
| `include_dirs` | directories to put on the include path |
| `headers` | public headers (each must exist in the archive) |
| `libs` | static archives: `group`, `path`, `type` (`static`), `system` linker flags (only the engine adds `-lm`) |
| `assets` | runtime files: `path` in the package, `role`, `install` destination in a consumer tree |
| `docs`, `examples` | documentation and sample files carried by the package |
| `members` | bundle only: `{id, version, path}` of each `payload/*.vqe`; the member must be a valid non-bundle `.vqe` with that id and version |

What `verify` enforces:

- every entry is named safely (no absolute path, `..`, `\` or drive letter),
  the ZIP has no duplicates and no corrupt entries;
- `checksums.sha256` lists exactly the other entries, each hash matching;
- all required manifest fields have the right type and shape; ids are
  reverse-DNS, versions are `X.Y.Z`, kinds are known;
- every path named in `components[].header`, `headers`, `libs`, `assets`,
  `docs`, `examples` and `members` exists in the package;
- every `include_dirs` entry holds at least one file; asset install paths are
  relative and safe;
- a non-bundle package has at least one header and one lib and no `members`; a
  bundle has members, no headers, libs or components, and every member package
  passes the same checks.

## 3. Packages built

`python tools/vqe.py pack` (or `./build.sh vqe`) compiles each layer with the
same flags as `build.sh lib` and writes six files to `dist/vqe/`.
`tools/package.sh` (`./build.sh package`) runs it as its last step, so
`dist/vqe/` is refreshed together with the tarball and zip:

| File | id | kind | depends on | lib | components | entries |
| --- | --- | --- | --- | --- | --- | --- |
| `vqgraphies-engine-0.2.0.vqe` | `org.vqgraphies.engine` | `engine` | — | `libvqe.a` | 5 | 14 |
| `vqgraphies-vqg-0.2.0.vqe` | `org.vqgraphies.vqg` | `component` | engine | `libvqg.a` | 19 | 22 |
| `vqgraphies-qeaf-0.2.0.vqe` | `org.vqgraphies.qeaf` | `component` | engine | `libqeaf.a` | 18 | 11 |
| `vqgraphies-amber-0.2.0.vqe` | `org.vqgraphies.amber` | `component` | engine, qeaf | `libamber.a` | 14 | 9 |
| `vqgraphies-vqeabi-0.2.0.vqe` | `org.vqgraphies.vqeabi` | `component` | engine, qeaf | `libvqeabi.a` | 5 | 14 |
| `vqgraphies-0.2.0.vqe` | `org.vqgraphies` | `bundle` | the five above | — | 0 | 21 |

Dependency order: `amber → qeaf → engine`, `vqeabi → qeaf → engine`, `vqg → engine`.

| Package | Components declared in the manifest |
| --- | --- |
| engine (5) | `runtime` (`vqe_node_*`), `draw` (`vqe__draw_node`), `font` (`vqe_font_*`), `display` (`vqe_display_*`), `path` (`vqe_path_*`) |
| vqg (19) | `skin`, `paint`, `node`, `kit`, then 15 view widgets: `view_card`, `view_dialog`, `view_list`, `view_filelist`, `view_button`, `view_textbox`, `view_picker`, `view_toggle`, `view_check`, `view_slide`, `view_meter`, `view_badge`, `view_avatar`, `view_divider`, `view_spacer` |
| qeaf (18) | button, icon_button, card, panel, dialog, bottom_sheet, navigation_bar, status_bar, slider, switch, checkbox, progress, notification, widget, app_icon, search_bar, list_item, context_menu |
| amber (14) | card, ring, rings, dial, bars, trend, slider, meter, toggle, pill, blob, tile, row, icon |
| vqeabi (5) | `bridge` (`vqeabi_init`), `lifecycle` (`vqeabi_app_descriptor`), `runtime` (`vqeabi_rt_reset`), `app_api` (`qeaf_app_api_v6`), `module_abi` (`qeaf_input_event_t`) |

What each package carries:

- **engine** — `include/vqe.h`, `lib/libvqe.a`, `src/vqe*.c`, `vqe_internal.h`,
  `src/vendor/stb_truetype.h`, `assets/fonts/Montserrat-Medium.ttf` and
  `NOTICE.md` (installed to `engine/fonts/`), `docs/ENGINE.md`.
- **vqg** — `include/vqg/*.h` (7 headers), `lib/libvqg.a`, `src/vqg*.c`,
  `src/vqg_look.h`, `docs/GUIDE.md`, `API.md`, `LAYOUT.md`, `NAMING.md`,
  `examples/hello.c`.
- **qeaf** — `include/qeaf/qeaf.h`, `qeaf_rs.h`, `lib/libqeaf.a`,
  `src/qeaf*.c`, `src/qeaf_internal.h`, `docs/QEAF.md`.
- **amber** — `include/amber/amber.h`, `lib/libamber.a`, `src/amber*.c`,
  `src/amber_internal.h`, `docs/AMBER.md`, `examples/demo.c` (the headless
  420×420 AMBER page that writes a PPM).
- **vqeabi** — `include/vqeabi/*.h` (5 headers, including the vendored
  `qeaf_api.h` and `qeaf_native_abi.h`), `lib/libvqeabi.a`, `src/vqeabi*.c`
  (including `vqeabi_rt.c`, the freestanding runtime that is deliberately not
  linked into the host archive), `docs/VQEABI.md`, `examples/qeaf_native/main.c`.
  See [`VQEABI.md`](VQEABI.md) for the bridge, ABI mapping and `.qeapp`
  build.
- **bundle** — `README.md`, all `docs/*.md`, `examples/smoke.c` and
  `payload/*.vqe`. It is self-contained: resolving it needs no sibling files.

The release archives of `tools/package.sh` still ship one combined
`libvqg.a`; the `.vqe` packages split the same objects per layer
(`libvqe.a`, `libvqg.a`, `libqeaf.a`, `libamber.a`, `libvqeabi.a`).

## 4. Consuming

`resolve` unpacks a package and its dependencies into one consumer tree. It
looks for dependency `.vqe` files next to the root package, or in the
directory given with `--repo`; a bundle's members are read straight from its
`payload/`.

```sh
python tools/vqe.py resolve dist/vqe/vqgraphies-amber-0.2.0.vqe build/amber
python tools/vqe.py resolve dist/vqe/vqgraphies-0.2.0.vqe       build/suite
```

The tree is a build-ready directory:

```
build/suite/
  include/           merged public headers of every resolved package
  lib/               libamber.a libqeaf.a libvqg.a libvqe.a libvqeabi.a
  src/               merged layer sources (rebuild from source on any target)
  engine/fonts/      assets installed where the manifest says
  docs/, examples/, README.md
  vqe-resolve.json   resolved ids and versions, include dirs, libs, link order
```

Link dependents before their providers — `resolve` prints the order and writes
it to `vqe-resolve.json`:

```sh
cd build/suite
gcc -std=c99 -O2 -Iinclude ../app.c \
    lib/libvqeabi.a lib/libamber.a lib/libqeaf.a lib/libvqg.a lib/libvqe.a -lm -o app
./app            # run from build/suite so engine/fonts is found
```

`examples/smoke.c` (bundle), `examples/demo.c` (amber) and
`examples/qeaf_native/main.c` (vqeabi, the demo app; the `.qeapp` build
script lives in the repository) are shipped in the resolved tree. A consumer
of a single layer resolves only what it needs: `vqgraphies-qeaf-0.2.0.vqe`
gives `libqeaf.a` + `libvqe.a` and the `vqe.h` and `qeaf/` headers, with no
VQGraphies core; `vqgraphies-vqeabi-0.2.0.vqe` adds `libvqeabi.a` and the
`vqeabi/` headers on top of qeaf + engine.

Rebuilding from source in a resolved tree needs only a C compiler:

```sh
gcc -std=c99 -O2 -Iinclude src/*.c app.c -lm -o app
```

Assets are installed by `assets[].install`, so the default font directory
`engine/fonts` is already populated relative to the resolved root.

## 5. Commands

| Command | Use |
| --- | --- |
| `python tools/vqe.py pack` | compile layers, write `dist/vqe/*.vqe` and `SHA256SUMS.txt`, verify everything |
| `python tools/vqe.py list <file.vqe>` | manifest summary + entries, like `jar tf` |
| `python tools/vqe.py verify <file.vqe>...` | validate container, manifest, checksums and declared paths |
| `python tools/vqe.py extract <file.vqe> <dir>` | raw unpack of one package into an empty directory |
| `python tools/vqe.py resolve <file.vqe> <dir> [--repo DIR]` | unpack package + dependencies into one consumer tree |
| `./build.sh vqe` | same as `pack` |

`pack` needs `gcc` and `ar`. When they are not on `PATH` the tool looks in the
MSYS2 locations (`C:\msys64\ucrt64\bin`, `mingw64`, ...), or uses the directory
in `VQE_TOOLCHAIN`. Python 3 standard library only.

## 6. What packing verifies

Every `pack` run checks the result from the outside before it returns:

1. **Container** — each `.vqe` (including every bundle member) is re-read and
   passes `verify`: manifest schema, checksum coverage, declared paths, safe
   entry names.
2. **Whole-archive links** — each layer is resolved into a fresh tree and a
   consumer is linked with `-Wl,--whole-archive` over the resolved archives,
   so every object of every layer must resolve against the libraries its
   manifest declares:
   - `org.vqgraphies.engine` + `tools/package/vqe_smoke_engine.c` (paints a
     32×32 page and checks the framebuffer);
   - `org.vqgraphies.vqg` + `vqe_smoke_vqg.c` (version, default skin, metrics);
   - `org.vqgraphies.qeaf` + `vqe_smoke_qeaf.c` (dark theme, button, card);
   - `org.vqgraphies.vqeabi` + `vqeabi_smoke.c` (bridge against mock ABI
     v6/v7/v8 tables: bands, touch, keys, storage, clipboard, IME, lifecycle);
   - `org.vqgraphies.amber` + its own `examples/demo.c` → PPM checked for size
     420×420, colour count and amber tones;
   - bundle `org.vqgraphies` + its own `examples/smoke.c` → `vqg 0.2.0` and
     amber pixels.

The last pack on `x86_64-w64-mingw32` reported:

```
org.vqgraphies.vqeabi: vqeabi smoke: 137 checks, 0 failures
amber packaged examples/demo.c -> 420x420, 1658 colours, 496 amber tones
bundle  bundled examples/smoke.c -> smoke: vqg 0.2.0, 6377 amber pixels, vqeabi v6 bands ok
link order: libvqeabi.a libamber.a libqeaf.a libvqg.a libvqe.a -lm
```

`verify` rejects a package with a changed byte, an entry not listed in
`checksums.sha256`, a `../` entry name, a wrong `format_version`, or a
dependency that is neither a bundle member nor present next to the package.

## 7. Limits

- Format version 1 has static archives only (`"type": "static"`). There is no
  shared-object package and no per-function object split.
- One architecture and one `target` per package; the prebuilt archives here
  are `x86_64` built by MSYS2 GCC. Other targets rebuild from `src/`.
- `checksums.sha256` detects corruption, not a forged package: there is no
  `SIGNATURE` yet (the `.vqea` installer has one).
- Version constraints are exact or `>=`; there are no ranges, and a resolved
  tree holds one version per id (two different packages with the same id are
  a conflict error).
- Dependencies are resolved only from the bundle payload and from `.vqe`
  files beside the root package or in `--repo`; there is no remote registry.
