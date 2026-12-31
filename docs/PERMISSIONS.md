# Quyền ứng dụng: mô hình và thư viện `qeaf_permissions.h`

Thư viện `.vqe` `org.vqeafengine.permissions` gom mô hình quyền của QEAF vào một
header C11 freestanding (`framework/application_api/qeaf_permissions.h`) và một
bản tham chiếu Rust `no_std` (`libs/permissions/rust/permissions.rs`).

Nguồn sự thật phía OS: `D:\os-system\LinuxViolet\tools\qeaf` —
`qeaf_host_permissions()` đọc mảng `permissions` trong manifest thành bitmask,
`request_permission()` trả lời theo mask đó.

## Ba nhóm quyền

| Nhóm | Hành vi | Hằng số |
| --- | --- | --- |
| Install-time | Cấp lúc cài, không hiện hộp thoại | `QEAF_PERM_CLASS_INSTALL` |
| Runtime (dangerous) | Hỏi khi app đang chạy: Từ chối / Chỉ lần này / Khi dùng app | `QEAF_PERM_CLASS_RUNTIME` |
| Special | Người dùng tự bật trong Cài đặt hệ thống | `QEAF_PERM_CLASS_SPECIAL` |

## ABI v9 thực sự cấp những gì

Sáu quyền, đúng như bitmask trong `qeaf_native_abi.h`:

| Quyền | Bit | Nhóm | Nhóm chức năng |
| --- | --- | --- | --- |
| `ui.display` | 1<<0 | install | Hiển thị |
| `storage.read` | 1<<1 | runtime | Bộ nhớ |
| `storage.write.app` | 1<<2 | runtime | Bộ nhớ |
| `input.receive` | 1<<3 | install | Thao tác |
| `media.read` | 1<<4 | runtime | Media |
| `net.internet` | 1<<5 | runtime | Mạng |
| `ui.overlay` | 1<<6 | install | Lớp phủ hệ thống |
| `audio.playback` | 1<<7 | install | Phát âm thanh |
| `audio.capture` | 1<<8 | runtime | Ghi âm thanh |
| `gpu.use` | 1<<9 | install | Đồ họa GPU |
| `bt.use` | 1<<10 | runtime | Bluetooth (ABI v14) |

**Giới hạn của ABI v9:** runtime hiện cấp mọi quyền từ manifest lúc cài; chưa có
hộp thoại từng quyền, "Chỉ lần này", tự thu hồi hay chỉ báo phần cứng. Các helper
`qeaf_perm_needs_dialog()`, `qeaf_perm_is_one_time()`,
`qeaf_perm_shows_indicator()`, `qeaf_perm_should_auto_reset()` mô tả **chính
sách** mà một màn Cài đặt tương lai sẽ dùng; app không được giả định chúng đang
được runtime thực thi.

## Danh mục mở rộng (bit 0)

Các quyền kiểu Android được mô hình hoá để UI/agent dùng chung một danh mục:
`camera`, `record_audio`, `location.fine`, `location.coarse`,
`background.location`, `post_notifications`, `nearby_devices`,
`read_media_images/video/audio`, `contacts.read`, `calendar.read`,
`call_log.read`, `sms.read`, `settings.accessibility`,
`manage.external_storage`.

Chúng có `bit == 0` vì ABI v9 không có service tương ứng. Quy ước:

- `qeaf_perm_available(name)` → 0;
- `qeaf_perm_granted(mask, name)` → 0 (không bao giờ giả cấp);
- `qeaf_perm_mask()` bỏ qua chúng;
- `qeaf_perm_needs_dialog()` → 0 dù lớp là runtime.

Camera, micro và vị trí được đánh dấu `one_time`; camera/micro có
`indicator` (chấm xanh trên thanh trạng thái). Quyền special
(`background.location`, `settings.accessibility`, `manage.external_storage`)
dùng `qeaf_perm_needs_settings()`.

## API

| Hàm | Việc |
| --- | --- |
| `qeaf_perm_info(name)` | Bản ghi catalog hoặc `NULL` |
| `qeaf_perm_mask(names, count)` | OR bit của danh sách manifest |
| `qeaf_perm_granted(mask, name)` | 1 khi mask có bit hợp lệ |
| `qeaf_perm_available(name)` | 1 khi ABI này có service |
| `qeaf_perm_class_name(class)` | `"install"`, `"runtime"`, `"special"` |
| `qeaf_perm_needs_dialog(name)` | Runtime + khả dụng |
| `qeaf_perm_needs_settings(name)` | Quyền special |
| `qeaf_perm_is_one_time(name)` | Hỗ trợ "Chỉ lần này" |
| `qeaf_perm_shows_indicator(name)` | Camera/micro |
| `qeaf_perm_request(api, name)` | Gọi `request_permission` của ABI |
| `qeaf_perm_should_auto_reset(days)` | `days >= QEAF_PERM_AUTO_RESET_DAYS` (90) |

Ví dụ:

```c
#include "qeaf_permissions.h"

static const char *const g_wanted[] = { "ui.display", "storage.read" };
uint32_t mask = qeaf_perm_mask(g_wanted, 2);

if(qeaf_perm_granted(mask, "storage.read")) {
    /* đọc file qua api->read_file */
}
if(qeaf_perm_needs_dialog("storage.read"))
    (void)qeaf_perm_request(g_api, "storage.read");
if(qeaf_perm_shows_indicator("camera"))
    /* vẽ chấm xanh ở thanh trạng thái */;
```

## Kiểm thử

`product/vqeafengine/test_permissions.py` biên dịch probe C và harness Rust,
bắt hai trace phải giống từng dòng (catalog, bit, nhóm, lớp, one-time,
indicator, auto-reset). Dòng `c-only request ...` chỉ có ở C vì Rust không có
bảng hàm ABI. Chạy trong `run_windows.bat test`.
