# QEAF WebGL (org.vqeafengine.webgl)

Bộ dựng hình 3D bằng CPU với kiểu gọi gần giống WebGL. **Không phải WebGL**:
không GPU, không GLSL, không texture, không alpha, không chạy mã JavaScript WebGL.

- Rust (`src/webgl.rs`): `Context::new/clear/draw_elements`, ma trận Q16.16,
  `perspective`, `rotate_x/y`, `translate`, z-buffer, loại mặt sau, ánh sáng phẳng.
- C (`qeaf_webgl.h`): chỉ `qeaf_webgl_clear` và `qeaf_webgl_triangle`.
- Cần ABI v7 trở lên (hoặc v3+ cho `blit_pixels`). Ứng dụng tự cấp bộ đệm.
- Tam giác cắt mặt phẳng gần bị bỏ. Nên dựng ở 240×240 rồi phóng 3 lần.

Ví dụ: `examples/webgl-qeapp-rust` (chép `webgl.rs` vào `src/`).
