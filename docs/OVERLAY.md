# System overlay (ABI v10)

Lớp overlay do **hệ điều hành sở hữu** cho app QEAF gửi thông báo ngắn (tải
xuống, toast, tiến trình) mà không tự vẽ lên màn hình và không ngắt app bên
dưới.

## Z-order

Từ dưới lên:

```
0   app canvas
10  app overlay do app tự vẽ (qeaf_download_pill.h fallback)
20  system overlay  ← lớp này
30  system keyboard (IME)
40  system dialogs / permission / power menu
50  lockscreen / secure surfaces (không overlay nào được vẽ)
```

Overlay bị ẩn khi IME đang mở hoặc khi màn hình khoá chiếm quyền hiển thị.
Trên LinuxViolet runtime `qeaf-run` chạy một app mỗi tiến trình, nên overlay
được vẽ trong `qeaf_host_present()` sau canvas app và thanh trạng thái, trước
bàn phím hệ thống.

## API

`qeaf_app_api_v10` là superset byte-identical của v9 (prefix giữ nguyên
v1..v9), thêm 4 con trỏ:

```c
int (*overlay_show)(const qeaf_overlay_info_t *info, uint32_t *out_id);
int (*overlay_update)(uint32_t id, const qeaf_overlay_info_t *info);
int (*overlay_hide)(uint32_t id);
int (*overlay_poll)(uint32_t id, uint32_t *action_bits);
```

`qeaf_overlay_info_t`:

```c
typedef struct {
    uint32_t size;        /* sizeof(qeaf_overlay_info_t) */
    uint32_t id;          /* 0 = OS tự cấp */
    uint32_t progress;    /* 0..1000; 0xFFFFFFFF = indeterminate */
    uint32_t flags;       /* QEAF_OVERLAY_* */
    uint8_t  state;       /* running / done / failed / cancelled */
    char     title[64];
    char     detail[96];
} qeaf_overlay_info_t;
```

- Flags: `QEAF_OVERLAY_CANCELLABLE`, `QEAF_OVERLAY_TRANSIENT` (toast ngắn tự
  ẩn), `QEAF_OVERLAY_STICKY` (không auto-hide sau khi xong).
- `overlay_poll()` trả bit `QEAF_OVERLAY_ACTION_CANCEL/OPEN/DISMISS`; app tự
  xử lý trong `on_tick()`.
- Lỗi: `QEAF_OVERLAY_ERR_GENERIC/PERM/ARG/LIMIT/ID`.

App **không** nhận framebuffer của overlay và không vẽ được vào đó; chỉ gửi
metadata, OS giới hạn độ dài và tự vẽ pill bằng font/theme hệ thống.

## Quyền và tin cậy

- Quyền mới `ui.overlay` (`QEAF_PERM_UI_OVERLAY = 1u << 6`, khai báo trong
  manifest, cấp lúc cài đặt, không có hộp thoại).
- Không có quyền: mọi lời gọi overlay trả `QEAF_OVERLAY_ERR_PERM`; app quay
  về renderer hiện tại.
- Tối đa 3 overlay toàn hệ thống; runtime LinuxViolet hiện mỗi tiến trình app
  nên giới hạn theo app là 3.

## Vòng đời

```
show -> visible -> (progress updates) -> done/failed
     -> auto-hide 2.2 s -> slot free
cancel/deny -> hidden + action bit
app stop/destroy/crash -> qeaf_host_overlay_reset(), slot free
IME mở / màn khoá -> tạm ẩn
```

Cập nhật tiến trình được coalesce theo frame: app gửi bao nhiêu lần cũng
chỉ vẽ lại khi `qeaf_host_present()` chạy.

## Input

- Hit-test pill trước app (sau IME) trong đúng rect của nó.
- Tap pill: mở rộng/thu gọn. Khi mở rộng và `CANCELLABLE`: nút **Huỷ** ghi
  bit `CANCEL` rồi ẩn. Vuốt lên > 40 px: ẩn.
- Ngoài rect: event đi tiếp xuống app như bình thường; phím cứng và thanh
  điều hướng không bị chiếm.

## Client trong app

`qeaf_download_pill.h` có cầu nối v10 (giữ nguyên API cũ):

```c
if(qeaf_dp_overlay_available(api)) {
    qeaf_dp_overlay_show(api, &pill, &overlay_id);
    /* mỗi tick */
    qeaf_dp_overlay_sync(api, overlay_id, &pill);
    qeaf_dp_overlay_poll(api, overlay_id, &pill);
} else {
    qeaf_dp_draw(api, &pill, &theme);
}
```

## Kiểm thử

- LinuxViolet `tools/qeaf/test-host.sh`: ABI v10 probe
  (`examples/abi10-overlay-qeapp-native`) — show 3 overlay, overlay thứ 4 trả
  `-4`, update progress, id sai trả `-5`, poll, hide, snapshot canvas có pill.
  Manifest thiếu `ui.overlay`: mọi lời gọi trả `-2`.
- v6..v9 probe cũ vẫn chạy nguyên trên cùng runtime (`ABI7_OK`, `ABI8_OK`,
  `ABI9_OK`).
- `qeaf validate` pass cho gói v10 arm64 và x86_64.
- `tools/qeaf/check-headers.sh`: mirror 38 header khớp byte-for-byte và
  compile freestanding cho x86_64 + arm64.

## Giới hạn

- Không có cửa sổ overlay nổi trên app khác ở mức compositor: LinuxViolet
  không có compositor, mỗi app sở hữu toàn màn hình. Overlay nằm trong tiến
  trình runtime của app đang chạy.
- App chỉ gửi metadata; không có ảnh, không có nút tuỳ biến.
- Màn hình khoá và hộp thoại quyền không cho overlay vẽ.
