# Ghi chú port & đồng bộ với LinuxViolet

Bản Windows này là **bản sao có chỉnh sửa** của runtime host trong
`D:\os-system\LinuxViolet\tools\qeaf` (nguồn chính, hỗ trợ ABI 2-9). Khi
LinuxViolet cập nhật runtime, chép lại source rồi áp các khác biệt dưới đây.

## Nguồn đã chép

| File trong `src/` | Nguồn |
| --- | --- |
| `qeaf-run.c` | `LinuxViolet\tools\qeaf\src\qeaf-run.c` |
| `qeaf_host.c` | `LinuxViolet\tools\qeaf\src\qeaf_host.c` |
| `qen_loader.c` | `LinuxViolet\tools\qeaf\src\qen_loader.c` |

`include/qeaf_host.h`, `include/qen_loader.h`, `include/font8x8.h`,
`include/nova-*.h` cũng chép từ cùng cây đó. `nova-status.h`/`nova-ui.h`/
`nova-kb.h/.c`/`nova-clipboard.h`/`nova-gesture.h`/`nova-volume.h`/`nova-alert.h`/`nova-media-volume.h`/`nova-scroll.h` là cùng thành phần với các
gói `.vqe` `org.novalinux.*` trong `libs/novalinux-osui/vqe/` (nguồn chuẩn
LinuxViolet `tools/ui-kit/`); khi cập nhật UI OS phải sync cả hai nơi. Header
ABI (`qeaf_api.h`, `qeaf_native_abi.h`, `qeaf_net.h`...) lấy trực tiếp từ
`VQEAFEngine\framework\application_api` lúc build, không chép bản cũ vào đây.

## Khác biệt so với bản gốc

### `qeaf-run.c`

1. **Giải nén package** - thêm các helper ngay sau `run_shell()`:
   - `temp_base()`: Windows dùng `%TEMP%\qeaf-<tag>.<pid>`,
     POSIX giữ `/tmp/qeaf-<tag>.<pid>`.
   - `reset_dir_cmd()`: Windows `rmdir /s /q & mkdir`, POSIX `rm -rf && mkdir -p`.
   - `unzip_cmd()`: Windows `tar -xf` (bsdtar có sẵn), POSIX `unzip -q -o`.
   - `untar_cmd()`: Windows `tar -xzf` với nháy kép, POSIX nháy đơn.
   - `extract_bundle()` và `extract_package()` gọi các helper này thay cho
     chuỗi lệnh hard-code.
2. **Quy ước gọi module** - các typedef `create_fn`, `life_fn`, `destroy_fn`,
   `tick_fn`, `input_cb_fn` mang `QEAF_APP_CALL` (trên Windows là
   `__attribute__((sysv_abi))`). Thiếu thuộc tính này, lời gọi từ host Win64
   vào module SysV sẽ sai register và crash ngay trong `create()`.

### `qeaf_host.c`

1. `qeaf_net_slot_t.fd` đổi từ `int` sang `qeaf_sock_t` (`intptr_t`) vì
   `SOCKET` trên Windows là 64-bit.
2. Trong nhánh ABI v9: `net_reset_all`, `api_net_open`, `api_net_state`,
   `api_net_send`, `api_net_recv`, `api_net_close` dùng
   `qeaf_sock_open/nonblock/connect/wait_write/soerror/send/recv/close` và
   `qeaf_sock_last_error()` thay cho `socket/fcntl/connect/poll/getsockopt/
   send/recv/close` + `errno`.

### `qen_loader.c`

Không sửa. `mmap/mprotect/munmap` do `win_compat.c` cung cấp.

### `win_compat.*` và `nova_stubs.c`

Không có bản gốc tương ứng - viết mới cho Windows. Xem README.

## Quy trình đồng bộ

1. Chép đè ba file `.c` (và header đi kèm) từ LinuxViolet.
2. Áp lại các khác biệt ở trên (tìm theo tên hàm trong bảng).
3. Build và kiểm chứng:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1
```

4. So sánh với runtime Linux (yêu cầu WSL + gcc):

```powershell
# Windows: chạy store package, chụp snapshot
$env:QEAF_HEADLESS="1"; $env:QEAF_TEST_TICKS="14000"; $env:QEAF_TICK_MS="1"
$env:QEAF_SNAPSHOT="$env:TEMP\win.ppm"
.\build\qeaf-run-host.exe D:\os-system\web\VQEAFStore\build\releases\vqeaf-store-x86_64.qeapp

# Linux/WSL: cùng package, cùng env -> /tmp/store.ppm
# Kỳ vọng: hai file PPM giống hệt từng byte.
```

Nếu snapshot khác nhau, kiểm tra theo thứ tự: font8x8 chép đúng, thứ tự vẽ
trong `qeaf_host_present`, và bảng ABI nhận đúng `abi_version` của module.

## Giới hạn đã biết

- `--ui` (cửa sổ nhúng IDE) không có trong port này; chỉ chạy headless.
- evdev input và DRM/fbdev là đường thiết bị, không dùng trên Windows.
- IME chạy headless; clipboard là lịch sử trong bộ nhớ.
- Các đường dùng `/opt/state/*` (rotation, kb_vi, font_scale) chỉ có tác dụng
  khi các file đó tồn tại; trên Windows `nv_read_int` trả về giá trị mặc định.
