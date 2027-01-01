# PixelFX cho VQEAFEngine

Bản port [patch-gg/pixelfx](https://github.com/patch-gg/pixelfx) (0.3.1, commit 5294518).

| Phần | File | Nội dung |
|---|---|---|
| Lõi vẽ C | `framework/application_api/qeaf_pixelfx.h` | RNG, noise, 30 bảng màu, painter (pixel, line, circle, ellipse, ring, arc, rect, glow, sprite), `fly`, `bolt`, composite ra RGB565 |
| Trình phát | `framework/application_api/qeaf_pixelfx_player.h` | Phát clip `.pfx`: chỉ số nguyên, không heap, kiểm tra biên |
| Bake | `tools/pixelfx/bake.mjs` | Chạy mã JS gốc, xuất `.pfx` / header C |
| App mẫu | `examples/pixelfx-qeapp-native` | ABI v7, chạm để nổ hiệu ứng |

## Dùng hiệu ứng có sẵn

```sh
git clone https://github.com/patch-gg/pixelfx
node tools/pixelfx/bake.mjs --src pixelfx --c --fps 15 --out src/fx impacts/hit-spark
```

```c
#include "qeaf_pixelfx_player.h"
#include "pfx_impacts_hit_spark.h"

qeaf_pfx_clip_t clip;
qeaf_pfx_open(&clip, pfx_impacts_hit_spark, sizeof pfx_impacts_hit_spark);
int32_t f = qeaf_pfx_frame_at(&clip, elapsed_ms);     /* -1: đã hết */
if(f >= 0) qeaf_pfx_draw(&clip, f, fb, W, H, x, y, 0); /* vẽ nền trước */
```

## Giới hạn so với bản gốc

- Chỉ phần lõi vẽ được viết lại bằng C. 244 hiệu ứng dùng qua **bake**, nên
  palette, seed và tuỳ chọn được chốt lúc bake; lúc chạy chỉ đổi vị trí, lật và thời gian.
  Muốn đổi các thứ đó, sửa `meta.options` của hiệu ứng rồi bake lại.
- Chưa port: rig/act (nhân vật diễn đòn), `chain`, `sim`, text/font, gallery,
  Claude skill. `--actor` chỉ chèn hình nhân đứng mẫu.
- Trong C, màu và alpha của shape là hằng số (bản JS nhận cả hàm).
- Clip lượng tử hoá còn tối đa 255 màu + 255 mức sáng, đích RGB565: có sai lệch
  nhỏ so với bản gốc (xem số đo bằng `tests/pixelfx/run.sh`).
- Dung lượng: bake cả 244 ở fps gốc khoảng 180 MiB; một số hiệu ứng toàn màn
  hình hơn 10 MiB. Chỉ bake cái cần dùng, cân nhắc `--fps 15`.
- Module `.qen` không có libc: app cần tự cung cấp `memset`/`memcpy`
  (xem `src/libc.c` của app mẫu).
- Lõi vẽ tính bằng `double` từng pixel: hợp với canvas nhỏ (64-128 px) rồi phóng
  to. Chưa đo hiệu năng trên thiết bị thật.

## Kiểm thử

`tests/pixelfx/run.sh <thư mục pixelfx>` — so lõi C với JS từng byte, so trình
phát với composite gốc, và fuzz dữ liệu hỏng dưới ASan/UBSan.

## Giấy phép

pixelfx theo giấy phép MIT. `sim.js` và một số hiệu ứng phỏng theo mã của Hugo
Duprez (Sprite Fusion); `act.js` phỏng theo Hollow Crown (rehan-remade), phần này
không được port. Giữ thông báo dưới đây khi phân phối thư viện hoặc clip đã bake.

```
MIT License

Copyright (c) 2026 Patch
Copyright (c) 2026 Hugo Duprez

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
