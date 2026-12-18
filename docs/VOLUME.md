# Volume HUD

Thư viện điều khiển âm lượng của VQEAFEngine: mô hình âm lượng hệ thống và HUD
vẽ trên canvas, port từ LinuxViolet — state machine `nv_volume_*` trong
`tools/ui-kit/nova-ui.c` và script `rootfs-overlay/usr/bin/volume-set`. Đóng gói
chuẩn `.vqe` (`org.vqeafengine.volume`, `kind: header`, phiên bản `0.1.0`).

> LinuxViolet không có parser WebVTT/TTF nào cho âm lượng (WebVTT chỉ xuất hiện
> trong header FFmpeg vendored; TTF do `stb_truetype` xử lý ở phía UI kit). Vì
> vậy thư viện lấy đúng hệ volume của OS làm chuẩn: `nv_volume_*` + `volume-set`.
> Phần chữ trong HUD đi qua hook `text` của app — thư viện **không nhúng font**,
> app dùng typeface thật từ https://fonts.google.com/ (VQEAFEngine có sẵn Roboto,
> OFL). Không dùng font pixel.

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_volume.h` | C11 header-only | QEAPP native C |
| `src/volume.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/VOLUME.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`. Bản Rust tự chứa (chỉ `core::ffi::c_void`).

## Mô hình âm lượng

Ba luồng, mỗi luồng `0..100` (mặc định media 50, alarm 50, call lấy theo media):

| Luồng | Hằng C | Hằng Rust | File `/opt/state/` |
| --- | --- | --- | --- |
| Media | `QEAF_VOL_STREAM_MEDIA` (0) | `STREAM_MEDIA` | `volume` |
| Call / chuông | `QEAF_VOL_STREAM_CALL` (1) | `STREAM_CALL` | `volume_call` |
| Alarm | `QEAF_VOL_STREAM_ALARM` (2) | `STREAM_ALARM` | `volume_alarm` |

Khoá trạng thái (`QEAF_VOL_STATE_*` / `STATE_*`, 0..6):

| Khoá | Tên | File | Ý nghĩa |
| --- | --- | --- | --- |
| 0 | `VOLUME` | `volume` | mức media |
| 1 | `VOLUME_CALL` | `volume_call` | mức call |
| 2 | `VOLUME_ALARM` | `volume_alarm` | mức alarm |
| 3 | `MUTED` | `volume_muted` | đang tắt tiếng (0/1) |
| 4 | `DND` | `dnd` | không làm phiền (0/1) |
| 5 | `PREV_MEDIA` | `volume_prev` | mức media trước khi mute |
| 6 | `PREV_CALL` | `volume_call_prev` | mức call trước khi mute/DND |

Thêm file thăm dò `call_active` (`access("/opt/state/call_active", F_OK)`):
host trả 1 qua hook `call_active`. Giá trị đã lưu >100 bị kẹp còn 100 khi đọc.

Phím âm lượng (mã Linux input `KEY_VOLUMEDOWN` 114 / `KEY_VOLUMEUP` 115):

- nhấn: chọn luồng `call_active ? call : (expanded ? focus : media)`, đổi
  `±10`, **áp dụng ngay**; giữ phím → sau 400 ms lặp mỗi 80 ms, mỗi lần lặp chỉ
  ghi nhớ (không áp dụng); nhả phím → áp dụng một lần;
- mute: lưu `volume_prev` / `volume_call_prev` (nếu >0), ghi `volume_muted=1`,
  đặt media và call về 0 và áp dụng cả hai; bật lại thì khôi phục (thiếu thì
  media 50, call = mức media);
- DND: lưu `volume_call_prev`, ghi `dnd=1`, đặt call về 0 và áp dụng; tắt thì
  khôi phục call (thiếu thì = mức media);
- HUD tự ẩn sau 1600 ms (thu gọn) / 4000 ms (mở rộng) kể từ thay đổi cuối;
  `tick()` trả 1 khi cần vẽ lại.

## Hình học HUD

`u = max(1, min(w, h) / 360)` — giống `vol_unit()` của nova-ui.

| Phần | Công thức (`u`) |
| --- | --- |
| Pill thu gọn | `w=56u, h=212u, x=W-56u-12u, y=max(0,(H-(212u+14u+48u))/2)` |
| Nút mute tròn | `48u` ở giữa dưới pill (`+14u`) |
| Card mở rộng | `w=300u, h=232u, x=W-300u-12u, y=max(0,(H-232u-64u)/2)` |
| 3 thanh trượt | `w=30u, h=156u`, `slot=(300u-64u)/3`, cách `16u` |
| Hàng nút | `x=card.x, y=card.y+232u+12u, w=300u, h=52u` (trái: mute, phải: DND) |
| Đổi mức theo y | `clamp((t.y+t.h-y)*100/t.h, 0, 100)` |
| Vùng chạm thanh | nới `x±8u`, `y±6u` |

Vùng chạm: pill mở rộng; thanh trượt bắt đầu kéo (áp dụng ngay, kéo tiếp chỉ
ghi nhớ, thả mới áp dụng); nửa trái/nửa phải hàng nút → mute/DND; chạm card gia
hạn 4000 ms; chạm ngoài → thu gọn. Pill thu gọn: nút mute → đảo mute; thân pill
→ mở rộng.

Bảng màu RGB565 (theme tối của nova-ui, macro `QEAF_VOL_RGB565`):

| Màu | RGB 8-bit | Dùng cho |
| --- | --- | --- |
| `PANEL` | 23,28,34 | nền card/pill |
| `PANEL2` | 32,38,46 | rãnh thanh trượt |
| `BORDER` | 44,53,63 | viền |
| `DIVIDER` | 35,43,52 | vạch chia nút |
| `TEXT` | 242,245,247 | nhãn |
| `DIM` | 167,179,190 | dấu `...`, icon chưa đầy |
| `ACCENT` | 43,176,149 | phần đã đổ, focus, trạng thái bật |
| `ACCENT_SOFT` | 20,53,47 | nền nút đang nhấn |
| `ON_ACCENT` | 3,32,25 | icon/chữ trên nền accent |

Nhãn: `"Im lặng"`, `"Không làm phiền"` (cỡ 32 px), `"..."` (cỡ `16u`). Icon
(speaker, note, bell, alarm clock, moon) vẽ bằng chính primitive chữ nhật/tròn.

## C: `qeaf_volume.h`

```c
#include "qeaf_volume.h"

static qeaf_vol_host_t host;     /* ghi/đọc /opt/state, chạy volume-set, now_ms */
static qeaf_vol_renderer_t gfx;  /* rect/text/text_width trên canvas RGB565 */
static qeaf_vol_t vol;

qeaf_vol_init(&vol, &host);             /* level [] = -1, focus = media */
qeaf_vol_key(&vol, QEAF_VOL_KEY_VOLUME_UP, 1);   /* nhấn: +10 + áp dụng */
qeaf_vol_key(&vol, QEAF_VOL_KEY_VOLUME_UP, 0);   /* nhả: áp dụng lần nữa */

/* mỗi frame */
qeaf_vol_tick(&vol);
if (qeaf_vol_active(&vol)) qeaf_vol_draw(&vol, 720, 1560, &gfx);

/* cảm ứng */
if (qeaf_vol_tap(&vol, 720, 1560, x, y)) { /* đã xử lý */ }
if (qeaf_vol_drag(&vol, 720, 1560, x, y)) { /* đang kéo thanh */ }
qeaf_vol_drop(&vol);
```

Hook host (mọi con trỏ có thể `NULL` — khi đó thư viện giữ trạng thái trong bộ
nhớ và không đụng phần cứng):

```c
typedef struct {
    void *user;
    int32_t (*read_state)(void *user, int32_t key, int32_t fallback);
    void (*write_state)(void *user, int32_t key, int32_t value);
    void (*apply)(void *user, int32_t stream, int32_t level); /* volume-set */
    int32_t (*call_active)(void *user);
    uint32_t (*now_ms)(void *user);
} qeaf_vol_host_t;
```

`qeaf_vol_set_clock(v, ms)` dùng khi host không có `now_ms` (ABI v6 hoặc test).

Renderer:

```c
typedef struct {
    void *user;
    void (*rect)(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                 int32_t radius, uint16_t colour);
    void (*text)(void *user, int32_t x, int32_t y, const char *text,
                 uint32_t size, uint16_t colour);
    int32_t (*text_width)(void *user, const char *text, uint32_t size);
} qeaf_vol_renderer_t;
```

API chính: `qeaf_vol_init`, `qeaf_vol_level` / `_call_level` / `_alarm_level` /
`_stream_level`, `qeaf_vol_muted` / `_dnd`, `qeaf_vol_set_stream`,
`qeaf_vol_move_stream`, `qeaf_vol_step`, `qeaf_vol_key`, `qeaf_vol_tick`,
`qeaf_vol_toggle_mute`, `qeaf_vol_toggle_dnd`, `qeaf_vol_expand`,
`qeaf_vol_pill_rect`, `qeaf_vol_panel_rect`, `qeaf_vol_level_at`,
`qeaf_vol_hit_stream`, `qeaf_vol_tap`, `qeaf_vol_drag`, `qeaf_vol_drop`,
`qeaf_vol_draw`. Có sẵn `qeaf_vol_mem_read` / `qeaf_vol_mem_write` làm store
trong bộ nhớ.

## Rust: `src/volume.rs`

```rust
mod volume;
use volume::{Host, Renderer, Volume, STREAM_MEDIA, KEY_VOLUME_UP};

let mut vol = Volume::with_host(host);   // Host::none() = thuần bộ nhớ
vol.key(KEY_VOLUME_UP, true);
vol.key(KEY_VOLUME_UP, false);
if vol.tick() || vol.active() {
    vol.draw(720, 1560, &mut renderer);
}
if vol.tap(720, 1560, x, y) { /* đã xử lý */ }
vol.drag(720, 1560, x, y);
vol.drop_drag();
```

- `Host { ctx, read_state, write_state, apply, call_active, now_ms }` với các
  callback `Option<unsafe fn(..)>`; `Host::none()` / `Default`.
- `trait Renderer { fn rect(..); fn text(..); fn text_width(..) -> i32 { 0 } }`.
- `Volume`: `new`, `with_host`, `set_clock`, `call_active`, `level`,
  `call_level`, `alarm_level`, `stream_level`, `muted`, `dnd`, `set_stream`,
  `step`, `key`, `tick`, `holding`, `active`, `expanded`, `focus`, `dragging`,
  `toggle_mute`, `toggle_dnd`, `expand`, `tap`, `drag`, `drop_drag`, `draw`.
- Hàm tự do: `unit`, `pill_rect(w, h) -> (Rect, Rect)`,
  `panel_rect(w, h) -> (Rect, [Rect; 3], Rect)`, `level_at(&Rect, y)`,
  `hit_stream(w, h, x, y)`; `clamp_level`, `state_name`, `stream_name`,
  `stream_key`.

## Xấp xỉ và giới hạn

- Canvas RGB565 không có alpha: viền vẽ bằng chữ nhật nền + chữ nhật nền bên
  trong (bán kính `r - t`), nút đang nhấn dùng `ACCENT_SOFT`.
- Không đọc/ghi file, không fork: mọi I/O và phần cứng đi qua hook host; app
  ánh xạ `STATE_*` sang `/opt/state/*` và cài `apply` bằng `volume-set
  [call|alarm] N` (giống `system("/usr/bin/volume-set ...")` của nova-ui).
- Không nhúng font, không nhúng bitmap icon; `text_width` trả 0 thì icon được
  canh giữa theo bề rộng 0 (giống `nv_textw` khi thiếu font).
- Toạ độ và thời gian là số nguyên; không dấu phẩy động, không cấp phát động.
- Giới hạn phần cứng của `volume-set` (ví dụ `SoftMaster` tối đa 99) do host
  quyết định; thư viện chỉ giữ mức 0..100.

## Kiểm chứng

`product/vqeafengine/test_volume.py` dựng `volume_probe/probe.c` bằng
`zig cc -std=c11 -Wall -Wextra -Werror` và `volume_probe/harness.rs` bằng
`rustc --edition 2021 -O -D warnings`, chạy cùng một kịch bản:

- 147 kiểm tra `check ... ok` ở cả hai bản (hằng số, tên, hình học 720×1560 /
  360×640 / 1080×2340, phím, lặp giữ phím 400/80 ms, call_active, focus,
  tap/drag/drop, mute/DND, hẹn giờ ẩn, kịch bản chỉ bộ nhớ);
- trace C và Rust **giống nhau từng dòng** (chỉ khác CRLF/LF): log `apply` và
  hash vẽ FNV-1a khớp nhau:

| Cảnh | rect | text | hash |
| --- | --- | --- | --- |
| inactive | 0 | 0 | `14650fb0739d0383` |
| collapsed | 117 | 1 | `f646def80ab70f62` |
| collapsed_muted | 130 | 1 | `99b5909211b75ba7` |
| expanded | 109 | 2 | `b0613f68af84a1da` |
| expanded_muted_dnd | 109 | 2 | `657d0210a360333b` |
| collapsed_call | 106 | 1 | `129e7a60e398afc3` |

- kiểm tra tĩnh: header chỉ có `static inline` (không cần định nghĩa ngoài),
  Rust chỉ dùng `core::`, không `unwrap`/`panic!`/`expect`, không font nhúng.

Kết quả: C **ALL PASS**, Rust **ALL PASS**, trace trùng khớp.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-volume-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-volume-0.1.0.vqe
```
