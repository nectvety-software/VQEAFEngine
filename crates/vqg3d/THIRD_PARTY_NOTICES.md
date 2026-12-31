# Third-party notices

`vqg3d` ports the **core algorithms** (not the full JS/WebGL codebases) of six
open-source graphics projects into Rust (`crates/vqg3d`) and a freestanding C
runtime header (`framework/application_api/qeaf_gfx.h`) for QEAF Os. Full
upstream license texts are in `licenses/`.

| Upstream project | Ported into vqg3d | License |
|---|---|---|
| [mrdoob/three.js](https://github.com/mrdoob/three.js) | scene graph, Mesh/Material/Camera, TRS, perspective projection (`math.rs`, `scene.rs`) | MIT, © 2010-2026 three.js authors — `licenses/three.js-MIT.txt` |
| [playcanvas/engine](https://github.com/playcanvas/engine) | Entity/Component nodes, resource tables, hierarchy (`scene.rs`) | MIT, © PlayCanvas Ltd — `licenses/playcanvas-MIT.txt` |
| [BabylonJS/Babylon.js](https://github.com/BabylonJS/Babylon.js) | PBR-lite material (roughness/metallic/emissive), keyframe animation clips (`scene.rs`, `raster.rs`) | Apache-2.0, © Babylon.js contributors — `licenses/Babylon.js-Apache-2.0.txt` |
| [KilledByAPixel/LittleJS](https://github.com/KilledByAPixel/LittleJS) | immediate 2D canvas, keyed sprite blit, tilemap, deterministic particles (`immediate2d.rs`, `qeaf_gfx.h`) | MIT, © LittleJS contributors — `licenses/LittleJS-MIT.txt` |
| [phoboslab/q1k3](https://github.com/phoboslab/q1k3) | perspective-correct software triangle rasterizer + `1/w` z-buffer (`raster.rs`, `qeaf_gfx.h`) | MIT, © Dominic Szablewski — `licenses/q1k3-MIT.txt` |
| [mxgmn/WaveFunctionCollapse](https://github.com/mxgmn/WaveFunctionCollapse) | tiled + overlapping constraint solver with entropy heuristic, seeded PRNG and backtracking (`wfc.rs`, `qeaf_gfx.h`) | MIT, © Maxim Gumin — `licenses/WaveFunctionCollapse-MIT.txt` |

The Rust implementation, QEAF RGB565/PNG/C-header writers and CLI are written
for this repository under the MIT license.
