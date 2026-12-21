# Anti-aliasing: canvas 2D và rasterizer 3D

Thư viện `.vqe` `org.vqeafengine.anti-aliasing`:
`framework/application_api/qeaf_aa.h`, header-only C11 freestanding.

## Vì sao hình bị răng cưa

- ABI chỉ có `fill_rounded_rect` (cạnh cứng) và `blit_pixels` (chỉ ghi).
- Không đọc lại được framebuffer nên không thể blend mép bằng cách đọc nền.
- Kết quả: vòng tròn là bậc thang, chữ vector có thể mượt nhưng hình khối thì không.

## Cách sửa: canvas riêng

`qeaf_aa_canvas_t` giữ một buffer RGB565 do app cấp:

```c
static uint16_t g_pixels[W * H];
qeaf_aa_canvas_t canvas = qeaf_aa_canvas(g_pixels, W, H, W);
qeaf_aa_clear(&canvas, bg);
qeaf_aa_round_rect(&canvas, 16, 16, 200, 80, 24, fg);
qeaf_aa_disc(&canvas, 120, 120, 48, accent);
qeaf_aa_line(&canvas, 10, 10, 210, 90, ink);
qeaf_aa_blit(api, &canvas, 0, 0);     /* một blit_pixels */
```

Vì buffer là của app, thư viện được phép đọc nền và blend từng pixel.

## Coverage giải tích

- **Disc**: khoảng cách Q8 từ tâm pixel tới tâm hình tròn trừ bán kính.
- **Rounded rect**: signed distance tới hộp bo góc:
  `length(max(q,0)) + min(max(qx,qy),0) - radius`.
- **Coverage**: `clamp(0.5 px - distance, 0..1)` → alpha 0..255, làm mềm đúng
  dải nửa pixel quanh mép.
- **Line**: thuật toán Wu, hai pixel mỗi bước với trọng số theo phần lẻ.

Không cần libm: căn bậc hai là `qeaf_aa_isqrt` kiểu bit-by-bit.

## 3D

`qeaf_game3d.h` có thêm `qeaf_g3_fill_triangle_aa()`:

- 4 mẫu mỗi pixel (2×2 ở vị trí 1/4 và 3/4);
- edge function tính trong không gian 1/4 pixel;
- depth test **từng mẫu**, màu blend theo `count/4`;
- depth ghi giá trị gần nhất trong các mẫu đã pass;
- cùng quy tắc cull, swap, bounding box và near-clip như bản cũ.

`qeaf_g3_renderer_t.aa` bật/tắt; `qeaf_g3_begin()` mặc định bật. Đường mesh dùng
bản AA khi cờ bật. Tam giác phẳng (không AA) vẫn giữ nguyên để so sánh.

Chi phí: 4 mẫu/pixel, chỉ trong bounding box của tam giác.

## Giới hạn

- Không phải MSAA đầy đủ: một depth/pixel, không resolve từng sample.
- Không hỗ trợ path tuỳ ý; chỉ disc, rounded rect, line và tam giác.
- RGB565 không có alpha; blend xảy ra trong buffer của app.
- Buffer canvas do app cấp và phải sống trong suốt lúc vẽ.
- Không thay đổi `fill_rounded_rect` của OS.

## Kiểm thử

`product/vqeafengine/test_aa.py`: probe C render disc/rounded rect/Wu line và
tam giác 3D; kiểm pixel tâm đặc, mép có giá trị trung gian (không chỉ bật/tắt),
ngoài bounding box không bị ghi, canvas tất định, blit một lần, tam giác AA có
nhiều màu blend còn bản phẳng chỉ 1 màu, depth test vẫn đúng khi có tam giác
gần hơn. Header compile freestanding cho `x86_64-linux-gnu` và
`aarch64-linux-musl` với `-Werror`.
