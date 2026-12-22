# Game performance: trạng thái 10 mục tiêu

Tài liệu này ghi mục tiêu hiệu năng game và phần đã có trong repo. ABI v9 vẫn
là app sandbox: GPU thật chỉ khả dụng khi LinuxViolet expose `qeaf_gpu_api`.

| # | Mục tiêu | Trạng thái | Nơi triển khai |
| --- | --- | --- | --- |
| 1 | Xây dựng QEAF Render Backend | **Đã có** | `framework/render/qeaf_render.h`, `backend_soft.h`, `backend_gpu.h` |
| 2 | OpenGL ES 3.x trước, Vulkan sau khi xác minh | **Adapter sẵn sàng** | `backend_gpu.h`: báo `QEAF_RENDER_CAP_GLES3` khi có `qeaf_gpu.h`; Vulkan chỉ khi `QEAF_GPU_VULKAN_VERIFIED`; OS hiện chưa có API nên CPU fallback |
| 3 | Sprite batching + texture atlas | **Đã có (CPU)** | `qeaf_sprite_t`, `draw_sprites`, UV 0..256 trên `qeaf_texture_desc`; stats đếm batch |
| 4 | GPU tilemap rendering | **Đã có qua backend** | `qeaf_tilemap_t`, `draw_tilemap`; soft backend hiện thực, GPU backend chuyển tiếp khi có API |
| 5 | GPU depth buffer + triangle 3D | **Đã có qua backend** | `draw_mesh` + depth `Q16`/`u16`; soft dùng `qeaf_game3d.h` |
| 6 | Frustum culling, viewport clipping, object pooling | **Đã có** | `qeaf_g3_cull_sphere/_box`, `set_viewport`, `qeaf_g_pool_*` |
| 7 | Shader cache + texture cache | **Một phần** | Texture pool/handle trong backend; shader cache thuộc GPU backend khi OS mở API |
| 8 | Fixed timestep 60 FPS, render độc lập input | **Đã có** | `qeaf_g_loop_t` trong `qeaf_game.h` |
| 9 | Giảm độ phân giải khi GPU quá tải | **Đã có** | `qeaf_resp_dynamic_resolution_t` trong `qeaf_responsive.h` |
| 10 | CPU fallback | **Đã có** | `backend_soft.h` là fallback mặc định |

## Cách dùng nhanh

```c
/* Render backend */
qeaf_soft_backend soft;
qeaf_render_backend backend;
qeaf_soft_backend_make(&backend);
if(!qeaf_render_has_cap(&backend, &soft, QEAF_RENDER_CAP_TILEMAP)) { /* ... */ }

/* Sprite batch + atlas */
qeaf_sprite_t batch[16];
(void)backend.draw_sprites(&soft, batch, 16);
qeaf_render_stats_t stats = backend.stats(&soft);

/* Fixed timestep */
qeaf_g_loop_t loop = qeaf_g_loop(16, 100);   /* 60 Hz */
int32_t steps = qeaf_g_loop_begin(&loop, now_ms);
qeaf_g_fix alpha = qeaf_g_loop_alpha(&loop);

/* Dynamic resolution */
qeaf_resp_dynamic_resolution_t dynamic =
    qeaf_resp_dynamic_resolution(16, 50, 100);
int32_t scale = qeaf_resp_resolution_step(&dynamic, frame_ms);

/* Frustum culling */
if(!qeaf_g3_cull_sphere(&renderer, world_center, radius))
    qeaf_g3_draw_mesh(&renderer, &mesh, model);
```

## Giới hạn

- GPU thật cần OS/runtime (`qeaf_gpu_api`); app không tự gọi GL/VK.
- Sprite path CPU hiện là nearest-neighbor, tint 50%, không alpha thật (RGB565).
- Viewport áp cho sprite/tilemap; đường 3D dùng viewport riêng của renderer.
- Dynamic resolution chỉ trả mức scale khuyến nghị; app tự tạo target tương ứng.
- Object pool là free-list cố định 64 phần tử, không cấp phát.

## Kiểm thử

- `test_render_backend.py`: capabilities, sprite atlas, tilemap, viewport clip, stats, GPU stub.
- `test_game.py`: fixed timestep, alpha, clamp stall, pool.
- `test_game3d.py`: cull sphere/box và bộ đếm.
- `test_responsive.py`: presentation FIT/FILL/inset/fullscreen và dynamic resolution.
