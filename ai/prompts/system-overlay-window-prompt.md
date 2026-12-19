# Prompt: cửa sổ overlay cấp hệ thống cho LinuxViolet

## Bối cảnh

- Repo engine: `D:\desktop-webapps\VQEAFEngine`.
- OS đích duy nhất: **LinuxViolet** (`D:\os-system\LinuxViolet`) — không có
  image OS nào khác.
- Thiết bị: Redmi Note 7 Pro (`violet`, Qualcomm SM6150). Driver tham khảo ở
  `D:\os-system\REDMI-NOTE-7-PRO\drives` (`drv-display`, `drv-touch`).
- Hiện tại thư viện `qeaf_download_pill.h` chỉ vẽ overlay **trong app**: ABI v9
  không có cửa sổ overlay cấp hệ thống, nên pill không nổi trên app khác và app
  phải tự lo dựng hình.

## Hiện trạng ABI

- Bảng `qeaf_app_api_v6..v9` đã đóng băng theo kiểu prefix: v10 phải là superset
  byte-identical của v9.
- Runtime `qeaf-run` / `qeaf-run-host` nằm ở LinuxViolet `tools/qeaf`.
- App chỉ có canvas của mình; mọi thứ trên canvas do app vẽ.
- Không có API thông báo/overlay, không có quyền tương ứng trong
  `qeaf_native_abi.h`.

## Mục tiêu

Thêm một **lớp overlay do OS sở hữu**, nằm trên app đang chạy nhưng dưới bàn
phím hệ thống/hộp thoại bảo mật, để app gửi thông báo (tải xuống, toast ngắn)
mà:

- không ngắt app/game bên dưới;
- không cho app tự vẽ đè lên UI hệ thống;
- có queue, ưu tiên, auto-hide, thao tác huỷ/mở;
- app chết hoặc bị dừng thì overlay biến mất;
- app cũ không có API mới vẫn chạy y nguyên.

## Thiết kế đề xuất

### 1. Z-order (từ dưới lên)

```
0   app canvas
10  app overlay do app tự vẽ (pill fallback hiện nay)
20  system notification overlay  ← lớp mới
30  system keyboard (IME)
40  system dialogs / permission / power menu
50  lockscreen / secure surfaces (không cho overlay nào)
```

Overlay không bao giờ được vẽ khi lockscreen, permission dialog, IME hoặc
cuộc gọi khẩn cấp đang chiếm màn hình.

### 2. API ABI v10 (prefix của v9 giữ nguyên)

```c
/* qeaf_api.h - v10 additions */
typedef struct {
    uint32_t size;        /* sizeof(qeaf_overlay_info_t) */
    uint32_t id;          /* 0 = OS tự cấp */
    uint32_t progress;    /* 0..1000; 0xFFFFFFFF = indeterminate */
    uint32_t flags;       /* QEAF_OVERLAY_* */
    uint8_t  state;       /* running / done / failed / cancelled */
    char     title[64];
    char     detail[96];
} qeaf_overlay_info_t;

#define QEAF_OVERLAY_CANCELLABLE 1u
#define QEAF_OVERLAY_TRANSIENT   2u   /* toast ngắn, tự ẩn */
#define QEAF_OVERLAY_STICKY      4u

int (*overlay_show)(const qeaf_overlay_info_t *info, uint32_t *out_id);
int (*overlay_update)(uint32_t id, const qeaf_overlay_info_t *info);
int (*overlay_hide)(uint32_t id);
int (*overlay_poll)(uint32_t id, uint32_t *action_bits);
```

- `overlay_poll()` trả bit hành động người dùng (`CANCEL`, `OPEN`, `DISMISS`)
  để app xử lý trong `on_tick`; OS không gọi hàm vào module ngoài các export
  sẵn có.
- App không nhận con trỏ framebuffer của overlay và không vẽ vào đó.

### 3. Quyền và tin cậy

- Quyền mới `ui.overlay` (install-time, không hiện hộp thoại) trong
  `qeaf_native_abi.h`, có bit tương ứng.
- App hệ thống (launcher, store, settings) được cấp mặc định; app thường phải
  xin trong manifest và người dùng thấy trong phần quyền.
- Không cho overlay giả mạo hệ thống: OS luôn thêm nhãn nguồn app và giới hạn
  text/độ dài; cấm app đặt tên “System update” nếu không phải hệ thống.
- Rate limit: tối đa 1 overlay/app và 3 overlay toàn hệ thống.

### 4. Dịch vụ overlay

Thêm `qeaf-overlayd` (hoặc module trong `qeaf-run`) ở LinuxViolet:

- Sở hữu queue overlay, trạng thái mở rộng/thu gọn, timer auto-hide.
- Vẽ pill bằng font/theme hệ thống (không nhận pixel từ app).
- Cập nhật tiến độ được coalesce tối đa 60 Hz; app gửi bao nhiêu lần cũng được.
- Khi app `stop`/`destroy`/crash: xoá mọi overlay của app đó.
- Fallback: nếu dịch vụ không chạy, API trả lỗi và app quay về
  `qeaf_download_pill.h` tự vẽ.

### 5. Input

- Overlay hit-test trước app trong phạm vi rect của nó.
- Ngoài rect: event đi tiếp xuống app như bình thường.
- Trong rect: tap mở rộng/thu gọn, tap Cancel ghi action bit, swipe dọc để ẩn.
- Không chiếm phím cứng; không chặn thanh điều hướng.

### 6. Vòng đời

```
show -> visible -> (progress updates) -> done/failed
     -> auto-hide 2.2 s -> next queued
cancel/deny -> hidden + action bit
app stop/destroy/crash -> hidden, queue slot released
airplane/lock/IME/permission dialog -> tạm ẩn, hiện lại sau
```

## Việc phải làm

1. **Thiết kế ABI**: thêm `qeaf_app_api_v10` vào `framework/application_api/
   qeaf_api.h` (giữ nguyên v1..v9), thêm bit quyền và `QEAPP_IMPORT_API_V10`
   trong `qeaf_native_abi.h`. Cập nhật `sdk/compiler/qen.py` (import name, bảng
   kích thước), validator, Rust `sdk/rust` và `crates/qeaf-format`.
2. **LinuxViolet**: thêm overlay surface + z-order + input routing + service
   queue; nối bảng v10 trong `tools/qeaf/src/qeaf_host.c`/`qeaf-run.c`.
3. **SDK**: `qeaf.py build --target arm64` phải compile được app dùng v10;
   `qeaf verify`/installer biết quyền mới; template có ABI v10 mẫu.
4. **Thư viện app**: thêm lớp client v10 vào `qeaf_download_pill.h` (hoặc
   `qeaf_overlay.h`) với fallback về renderer hiện tại; giữ API cũ không đổi.
5. **Test**:
   - ABI: v9 package cũ vẫn chạy; v10 import đúng bảng.
   - Host: app test gọi show/update/hide, poll action; snapshot có overlay.
   - Queue: 4 overlay liên tiếp, tối đa 3 hiển thị, auto-hide chuyển bài.
   - Quyền: manifest thiếu `ui.overlay` → lỗi sạch, app fallback.
   - Vòng đời: destroy/crash app → overlay biến mất.
   - Lock/IME/permission: overlay bị ẩn.
   - arm64 device build + `qeaf validate`.
6. **Tài liệu**: `docs/OVERLAY.md`, cập nhật `docs/ABI_V9.md`/`docs/OS_ALIGNMENT.md`,
   `qeaf_download_pill` docs ghi rõ client mới.

## Tiêu chí nghiệm thu

- App v10 hiện pill trên một app khác đang chạy, không ngắt app đó.
- App v9 và v6 cũ chạy không đổi trên cùng runtime.
- Không có đường nào để app vẽ pixel vào overlay; chỉ gửi metadata.
- Overlay biến mất khi app dừng/crash, khi lock/IME/dialog.
- `qeaf validate` pass cho cả gói arm64 và x86_64 host.
- Test host + arm64 đều xanh, có hash snapshot trước/sau.

## Ràng buộc

- Chỉ LinuxViolet; không dùng đường dẫn/tài liệu của image OS cũ.
- Không phá prefix ABI v6..v9.
- Không thêm callback từ host vào module ngoài export đã có.
- Không TLS, không syscall từ module.
- Không commit/push trừ khi được yêu cầu.
- Báo cáo: file sửa, lệnh chạy, log/hash thật, giới hạn còn lại.
