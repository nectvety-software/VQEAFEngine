# RenderBackend: từ software rasterizer lên pipeline 3D GPU

## 1. Audit hiện trạng (VQEAFEngine)

| Thành phần | Hiện tại |
| --- | --- |
| Ngôn ngữ | C11 freestanding (header-only), Rust `no_std` cho thư viện `.vqe`, Python cho SDK/IDE/test |
| Build | `sdk/cli/qeaf.py build` (gói `.qeapp`), `zig cc` cho native, `rustc` cho Rust, `sdk/tools/vqe.py pack` cho `.vqe`; test qua `unittest` trong `run_windows.bat test` |
| Nền tảng | LinuxViolet/Redmi Note 7 Pro (arm64), simulator Windows x86_64 (`qeaf-run-host.exe`, `qeaf-sim.exe`) |
| Game loop | Host gọi `on_input`/`on_tick` (ABI v7+ `on_tick`, `now_ms`); app tự giữ state, `render()` mỗi tick |
| Render | `blit_pixels` RGB565 là primitive duy nhất của ABI. Rasterizer phần mềm nằm trong `framework/application_api/qeaf_game3d.h` (mesh, billboard, depth Q16.16), `qeaf_game.h` (2D/fixed-point), và VQGraphies (`libs/vqgraphies`, vector 2D). Demo `examples/game3d-qeapp-native`, `examples/fps-shooter-qeapp-native` |
| Input | `qeaf_input_event_t` (touch/key), app tự hit-test HUD |
| Audio | **Chưa có entry audio** trong ABI v6–v8 (demo dùng SFX hình ảnh) |
| Asset | `read_file`/`read_file_part` (package root), `qeaf_storage.h` cho data riêng (ABI v7), quyền `storage.read` |
| GPU | **Không có**: ABI không expose OpenGL/Vulkan/EGL; module QEN không có libc/syscall |

### Nút thắt cần tách lớp
1. Không có ranh giới renderer: mỗi demo gọi thẳng `blit_pixels` và tự viết rasterizer.
2. Không có scene graph / asset pipeline / material.
3. Không có GPU surface trong ABI → đây là quyết định kiến trúc lớn nhất, không phải việc của riêng engine C.

## 2. Quyết định kiến trúc quan trọng

An app QEN **không thể** tự gọi `gl*`/`vk*`: module chạy sandbox, không libc, không syscall, không dlopen.
Vì vậy backend GPU phải là **dịch vụ của OS/runtime**, giống `blit_pixels`:

```c
/* đề xuất ABI v10 (hoặc mở rộng v9): qeaf_gpu.h */
typedef struct qeaf_gpu_api_v10 {
    uint32_t size, abi_version;
    int (*create_surface)(uint32_t w, uint32_t h, void **out);
    int (*create_buffer)(const void *data, size_t size, int kind, void **out);
    int (*draw_indexed)(void *surface, const qeaf_draw_params_t *p);
    int (*present)(void *surface, int x, int y);
    /* ... */
} qeaf_gpu_api_v10;
```

Trong repo này có thể làm ngay: **lớp trừu tượng** `RenderBackend` + backend software hiện có, còn backend GPU là stub khai báo lỗi `QEAF_RENDER_UNSUPPORTED` cho tới khi OS có API.

## 3. Thiết kế `RenderBackend`

```text
framework/render/
  qeaf_render.h        # interface chung (header-only, ABI-agnostic)
  backend_soft.h       # bọc qeaf_game3d.h / blit_pixels (fallback, giữ nguyên hành vi)
  backend_gpu.h        # stub → gọi qeaf_gpu_api khi OS hỗ trợ
  scene.h              # camera, node, material, light, mesh instance
  gltf.h               # parser glTF 2.0 / .glb (vertex, index, UV, normal, skin)
  asset_cache.h        # texture/mesh stream từ assets/ qua read_file_part
```

Toàn bộ framework là header-only (C11 freestanding), nên các backend là header
`backend_soft.h` / `backend_gpu.h` được app include trực tiếp; app native không
cần thêm translation unit hay thay đổi qenlink.

```c
typedef struct qeaf_render_backend {
    const char *name;
    int (*init)(void *ctx, int32_t w, int32_t h);
    void (*shutdown)(void *ctx);
    int (*create_mesh)(void *ctx, const qeaf_mesh_desc *desc, qeaf_mesh *out);
    int (*create_texture)(void *ctx, const qeaf_texture_desc *desc, qeaf_texture *out);
    int (*begin_frame)(void *ctx, const qeaf_render_camera *cam);
    qeaf_render_target *(*target)(void *ctx);
    int (*draw_mesh)(void *ctx, qeaf_mesh mesh, const qeaf_material *mat,
                     const qeaf_mat4 *model);
    int (*end_frame)(void *ctx, int32_t present_x, int32_t present_y);
} qeaf_render_backend;
```

`qeaf_render_target` là bề mặt RGB565 + depth (`u16` hoặc Q16.16) do app sở
hữu; backend không cấp phát.

- `backend_soft` giữ **nguyên** rasterizer của `qeaf_game3d.h`, buffer `g_color/g_depth` của app, upscale 2× và kết quả test hiện tại → mọi test cũ phải pass không đổi.
- `backend_gpu` là adapter mỏng; không có `qeaf_gpu_api` thì mọi entry trả `QEAF_RENDER_UNSUPPORTED`, `target` là NULL, không crash và không cấp phát.
- Scene dùng fixed-point Q16.16 (`qeaf_game.h`) ở đường soft; GPU dùng float ma trận ở biên backend.

## 4. Lộ trình

1. **Phase 1a**: interface + bọc software backend, di trú `fps-shooter` sang `qeaf_render.h`, test parity snapshot.
2. **Phase 1b**: loader glTF nội bộ (không phụ thuộc lib ngoài), FPS camera, frustum culling, state sorting; render static mesh bằng backend soft.
3. **Phase 2**: material/texture/mipmap, fog, skybox, shadow map (chỉ có nghĩa với GPU).
4. **Phase 3**: skinning, viewmodel pass, particle/billboard, decal.
5. **Phase 4**: raycast, audio (cần ABI mới), HUD vector đa chạm.

## 5. Kiểm thử

- Giữ toàn bộ test hiện có (fonts, game3d, fps-shooter, vqe packages).
- Thêm `product/vqeafengine/test_render_backend.py`: backend soft so khớp từng byte (màu + depth) với `qeaf_game3d`, present khớp tham chiếu nearest-neighbour, backend GPU stub trả lỗi sạch.
- Snapshot parity: cùng scene/inputs → hash PPM giống trước khi tách lớp (test `fps-shooter` giữ SHA-256 cố định).
- GPU thật chỉ kiểm được trên image LinuxViolet có `qeaf_gpu_api`; ghi rõ skip khi thiếu.

## 6. Kết luận

Hạ tầng hiện tại là software 3D + RGB565, không có GPU trong ABI. Việc nâng cấp đúng đắn là tách `RenderBackend` trước, giữ backend soft làm chuẩn hồi quy, và chỉ thêm backend GPU khi OS expose surface/buffer/draw. Phần lớn công việc nằm ở phía LinuxViolet (ABI + driver), không phải ở app.
