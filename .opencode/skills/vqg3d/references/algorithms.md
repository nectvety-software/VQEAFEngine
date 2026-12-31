# Thuật toán đã port

## three.js + PlayCanvas → `math.rs`, `scene.rs`
- Ma trận column-major 4×4: `trs`, `perspective`, `look_at`, `mul`, `transform`.
- Quaternion `from_axis_angle`, `slerp`, `rotate_vec3`, `to_mat4`.
- `Node` có `parent`, `position`, `rotation`, `scale`, `mesh`, `material`,
  `components` (Entity/Component của PlayCanvas); `world_matrix()` nhân chuỗi.
- `Mesh` (vertices + normals + UV + indices), `Texture`, `Camera`, `Light`.

## Babylon.js → `scene.rs`, `raster.rs`
- `Material`: `base_color`, `roughness`, `metallic`, `emissive`, `texture`, `double_sided`.
- Shading: Lambert + Blinn-Phong đặc trưng theo roughness/metallic + fog.
- `AnimationClip`: keyframe `position`/`rotation` nội suy tuyến tính + `slerp`.

## q1k3 → `raster.rs`, `qeaf_gfx.h`
- Clip 5 mặt phẳng (near, trái, phải, trên, dưới) trong clip-space + fan triangulation.
- Raster hóa barycentric với `1/w` (z-buffer), nội suy đúng phối cảnh cho UV/normal.
- Backface cull, đệm `uint16_t` RGB565, không cấp phát trong runtime C.

## LittleJS → `immediate2d.rs`, `qeaf_gfx.h`
- `pixel`, `rect`, `line` (Bresenham), `circle`, `sprite` (lọc `0xF81F`), `tilemap`.
- `Particles` có giới hạn số hạt, gravity, PRNG xác định.

## WaveFunctionCollapse → `wfc.rs`, `qeaf_gfx.h`
- `TiledModel` (luật kề từ mẫu), `OverlappingModel` (mẫu N×N chồng lên nhau).
- Entropy tối thiểu + PRNG xác định + arc-consistency + backtracking khi mâu thuẫn.
- Phiên bản C trên thiết bị: ≤ 8 tile, ≤ 8×8 ô, domain `uint8_t`, periodic.
