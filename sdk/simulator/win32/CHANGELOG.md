# Nhật ký thay đổi

## 1.1.0 - 2026-12-17

`qeaf-sim.exe` dựng từ nguồn, hỗ trợ ABI v2..v9, thay binary ABI v6 cũ.

### Thêm

- `src/qeaf_sim.c`: front-end `qeaf-sim` — CLI `--device`, `--scope`,
  `--mem-bytes`, `--call-ms`, `--keys`, `--touches`, `--fb`, `--panel-fb`,
  `--list-devices`, `--ui`; báo cáo stdout (device, lifecycle, log, draws,
  input, material shapes, hash framebuffer, allocator, broker denials, audit);
  cửa sổ Win32 `VQEAFSimWindow` cho IDE nhúng.
- `sdk/simulator/qesim.py::build_simulator()`: dựng `qeaf-sim.exe` bằng zig khi
  thiếu/cũ hơn nguồn, rồi nâng trần module arena lên 8 MiB
  (`sdk/tools/sim_arena_bound.py`). `build/qeapp-simulator/qeaf-sim.exe` được
  thay bằng bản dựng này.
- `--fb` ghi canvas B,G,R,X; `--panel-fb` ghi panel 1080×2340 XRGB8888.

### Sửa

- Giải nén `.qeapp` gọi `tar.exe` qua `CreateProcessA` thay `system()` để
  đường dẫn có khoảng trắng/`~8.3` không bị cmd hiểu nhầm.
- Cảnh báo biên dịch: `LoadCursorA`, biến `started` không dùng, `net_errno`
  không dùng (`qeaf_host.c`).

### Giới hạn

- Chữ vẽ bằng font 8×8 của ABI nên glyph hẹp hơn binary cũ; hash framebuffer
  dùng FNV-1a (ổn định, không trùng giá trị hash của binary cũ).
- Kết nối TCP tới cổng đóng trên Windows có thể mất ~2 s mới báo từ chối
  (Winsock), nên probe ABI v9 có thể ghi `call timeout`.

## 1.0.0 - 2026-12-17

Bản port đầu tiên của QEAF host runtime sang Windows dạng CLI headless.

### Thêm

- `build.ps1`: build `qeaf-run-host.exe` (x86_64-windows-gnu) bằng Zig
  toolchain của VQEAFEngine; hỗ trợ `-DebugBuild`, `-Zig`.
- `win_compat.h/.c`: lớp tương thích Windows cho source runtime LinuxViolet:
  - khởi tạo winsock tự động trước `main` (constructor);
  - wrapper socket giữ handle 64-bit (`qeaf_sock_t`), ánh xạ lỗi winsock sang
    `QEAF_NET_ERR_*` (`qeaf_sock_last_error`);
  - `mmap`/`munmap`/`mprotect` trên `VirtualAlloc`/`VirtualProtect`,
    `sysconf(_SC_PAGESIZE)`;
  - `clock_gettime(CLOCK_MONOTONIC)` trên `QueryPerformanceCounter`;
  - alias CRT (`open`, `read`, `write`, `unlink`, `mkdir`, `rmdir`, `getpid`,
    `fsync` -> `_commit`), `realpath` -> `_fullpath`, `localtime_r`, `sync`.
- Shim header dạng POSIX cho `sys/socket.h`, `arpa/inet.h`, `netdb.h`,
  `poll.h`, `sys/mman.h`, `sys/select.h`, `sys/wait.h`, `sys/un.h`,
  `sys/ioctl.h`, `linux/input.h`.
- `nova_stubs.c`: ui-kit headless - framebuffer XRGB trong bộ nhớ, status bar
  và bàn phím ảo no-op, clipboard lịch sử trong tiến trình (hỗ trợ ABI v8).

### Thay đổi so với source LinuxViolet

- `qeaf-run.c`:
  - thêm helper `temp_base`, `reset_dir_cmd`, `unzip_cmd`, `untar_cmd`; trên
    Windows dùng `%TEMP%` + `cmd` quoting và `tar.exe` (bsdtar) thay cho
    `/tmp` + busybox `unzip`;
  - các typedef con trỏ hàm export (`create_fn`, `life_fn`, `destroy_fn`,
    `tick_fn`, `input_cb_fn`) mang `QEAF_APP_CALL` để gọi module SysV ABI
    đúng quy ước trên Windows.
- `qeaf_host.c`:
  - `qeaf_net_slot_t.fd` là `qeaf_sock_t` (`intptr_t`) thay cho `int`, tránh
    cắt handle `SOCKET` 64-bit;
  - phần ABI v9 dùng `qeaf_sock_open/nonblock/connect/wait_write/soerror/
    send/recv/close` và `qeaf_sock_last_error()` thay cho lời gọi POSIX.
- `qen_loader.c`: không đổi nguồn; `mmap`/`mprotect` được shim ở trên.

### Kiểm chứng

- ABI 2, 6, 7, 8, 9 chạy được trên bản Windows (VQEAF Store ABI v9 kết nối
  HTTP thật tới `tools/catalog_server.py`).
- Cùng package ABI v9, cùng `QEAF_TEST_TOUCHES`/`QEAF_TEST_TICKS`: snapshot
  canvas PPM giống hệt từng byte so với `qeaf-run-host` trên Linux.

### Giới hạn

- Chỉ CLI headless: không có cửa sổ `--ui` để nhúng vào IDE như
  `qeaf-sim.exe`. Máy ảo VQEAF vẫn dùng binary ABI v6 cũ.
- `--touches`/input evdev thật và DRM/fbdev không áp dụng trên Windows.
- IME ở chế độ headless; `/opt/state/*` không tồn tại nên các nhánh đó chỉ
  chạy khi có file tương ứng.
