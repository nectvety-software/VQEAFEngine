# VQGraphies — thư viện đồ họa tích hợp trong VQEAFEngine

**VQGraphies** (`D:\os-system\LibraryS\VQGraphies`, bản 0.2.0) là thư viện vẽ
của LinuxViolet: cây node giữ trạng thái trên engine **VQE**, bộ thành phần
**QEAF** (LinuxViolet), **AMBER** và cầu nối **VQEABI** chạy trang VQGraphies
bên trong mô-đun native QEAF (`.qen`). VQEAFEngine mang một bản sao đã kiểm
chứng tại `libs/vqgraphies/` và SDK tự biên dịch nó khi dự án bật thư viện.

## 1. Bản sao trong kho

```
libs/vqgraphies/
  include/vqg/      API VQGraphies (sheet, node, role, tone, skin, view)
  include/qeaf/     thành phần QEAF của LinuxViolet (qeaf.h, qeaf_rs.h)
  include/amber/    thành phần AMBER
  include/vqeabi/   cầu nối VQEABI + bản sao header QEAF ABI v1..v9
  src/              vqg*.c, qeaf*.c, amber*.c, vqeabi*.c
  engine/           engine VQE (vqe*.c/.h), fonts/Montserrat-Medium.ttf, stb_truetype.h
  docs/             tài liệu gốc (VQEABI.md, VQE.md, API.md, GUIDE.md, ...)
  rust/qeaf/        crate Rust bọc C (build.rs tự biên dịch src/ + engine/)
  VENDOR.md         nguồn gốc: upstream, commit, phạm vi
```

- Thứ tự tìm thư viện (`sdk/compiler/vqg.py: find_vqgraphies`):
  `VQEAF_VQGRAPHIES` (biến môi trường) → `libs/vqgraphies` → bản tác giả
  `D:\os-system\LibraryS\VQGraphies`.
- Bản sao gồm header/nguồn/tài liệu/crate Rust; **không** gồm công cụ host,
  ví dụ, `.vqe` đóng gói sẵn hay file `.o/.a/.exe`. SDK **tự đóng gói** bản
  sao này thành chuẩn `.vqe` bằng `sdk/tools/vqe.py pack` (hoặc
  `qeaf vqe pack`) → `dist/vqe/`; xem [`VQE.md`](VQE.md).
- Header `include/vqeabi/qeaf_api.h` và `qeaf_native_abi.h` phải trùng
  `framework/application_api/`; `test_sdk.py` kiểm tra điều này.

## 2. VQEABI với ABI v9

`VQEABI` nhận bảng gọi QEAF **v6..v9** (`VQEABI_ABI_MIN 6`, `VQEABI_ABI_MAX 9`):

| Phiên bản | Thêm bởi host | VQEABI dùng |
| --- | --- | --- |
| v6 | `log_utf8`, `read_file`, `free`, `blit_pixels`, `request_permission` | blit framebuffer, log, đọc font trong gói |
| v7 | `write_file`, `list_dir`, `remove_file`, `now_ms`, `on_tick` | lưu trữ, tick cho animation và đồng hồ |
| v8 | clipboard, `ime_*`, `font_scale_percent` | clipboard, IME hệ thống, cỡ chữ |
| v9 | `net_resolve`, `net_open`, `net_state`, `net_send`, `net_recv`, `net_close` | `vqeabi_net_*`, socket TCP/UDP không chặn, quyền `net.internet` |

- `vqeabi_init()` từ chối bảng ngoài 6..9 hoặc thiếu kích thước của đúng
  revision (`sizeof(qeaf_app_api_v9)` = 272 byte); `vqeabi_has_v7/v8/v9()`
  kiểm tra cả `abi_version` lẫn `size` trước mỗi lời gọi.
- Trên host cũ (v6–v8) mọi `vqeabi_net_*` trả `-1`
  (`QEAF_NET_ERR_GENERIC`); thiếu quyền `net.internet` host trả `-2`
  (`QEAF_NET_ERR_PERM`).
- API mạng của VQEABI: `vqeabi_net_resolve/open/state/send/recv/close`,
  hằng `VQEABI_NET_TCP` / `VQEABI_NET_UDP` (cùng giá trị `qeaf_net_kind_t`).
  Gọi `vqeabi_net_state()` trong `frame()`/`on_tick` để không chặn UI.
- VQEABI không có TLS/HTTP/WebSocket/IPv6; muốn HTTP thì tự cài trên TCP.

## 3. Bật thư viện trong dự án

`packaging/package.json`:

```json
{
  "format": "qeapp-packaging",
  "format_version": 1,
  "name": "my-app",
  "libraries": ["vqgraphies"]
}
```

`validate_packaging()` chỉ chấp nhận `"vqgraphies"` (mảng, không trùng, không
rỗng kiểu). Khi bật, `compile_native()` (trong `sdk/compiler/qecompile.py`):

1. Biên dịch 13 nguồn freestanding với cờ zig của SDK (`-fPIC -ffreestanding
   -fno-stack-protector -fno-jump-tables -O2 -std=c11`, arm64 thêm
   `-mstrict-align`, bỏ `-Wall -Wextra -Werror`, thêm `-w`):
   `engine/vqe*.c`, `src/qeaf*.c`, `src/vqeabi_io.c`, `src/vqeabi.c`,
   `src/vqeabi_app.c` (lifecycle mặc định: `create/start/pause/resume/stop/
   destroy/on_input/on_tick`), `src/vqeabi_rt.c` (libc freestanding + arena
   7 MiB).
2. Biên dịch `engine/fonts/Montserrat-Medium.ttf` thành object `.rodata` với
   ký hiệu `vqeabi_font_bytes` / `vqeabi_font_size` (font nhúng, không cần
   asset trong gói).
3. Biên dịch `src/*.c` của app với `-Wall -Wextra -Werror` và thêm
   `-I libs/vqgraphies/include`, `-I .../engine`, `-I .../` (gốc).
4. `qenlink` gộp tất cả object → `.qen` (import `qeaf_app_api_v9` khi
   `abi_version` = 9).

Lưu ý:

- App chỉ cần định nghĩa `const vqeabi_app_t *vqeabi_app_descriptor(void)` và
  dựng trang trong `build()`; **không** thêm `libc.c` hay `create()` riêng vì
  runtime và lifecycle mặc định đã có.
- Cờ dự án mới: `qeaf create <tên> --vqgraphies [--arch x86_64]` sinh từ
  `sdk/templates/hello-qeapp-vqgraphies` (ABI 9, quyền `net.internet`,
  `libraries: ["vqgraphies"]`).
- `qeaf doctor` in đường dẫn và phiên bản VQGraphies đang dùng.

## 4. Ví dụ và kiểm chứng

- `examples/vqeabi-demo-qeapp-native` — trang QEAF trên VQEABI, ABI 9: thẻ
  card + nút + nhãn; `on_frame` gọi `vqeabi_net_resolve("localhost")` và ghi
  `vqg-demo: localhost -> 127.0.0.1 (ABI v9)`; log `vqg-demo: ui ...` xác
  nhận bố cục và arena.
- Build:

  ```sh
  .venv/Scripts/python.exe sdk/cli/qeaf.py build examples/vqeabi-demo-qeapp-native --target x86_64
  .venv/Scripts/python.exe sdk/cli/qeaf.py build examples/vqeabi-demo-qeapp-native --target arm64
  ```

  Kích thước quan sát (x86_64): module ~400 KB (code ~154 KB, rodata ~245 KB
  gồm TTF 243 KB, bss ~7,35 MiB < trần 256 MiB), gói ~417 KB (SDK không đóng
  trần dung lượng/số entry).
- Chạy: `qeaf simulate` dùng `qeaf-sim.exe` **ABI v9** (dựng từ
  `sdk/simulator/win32`) cho gói x86_64; gói arm64 chạy bằng LinuxViolet
  `qeaf-run-host`/`qeaf-run`:

  ```sh
  .venv/Scripts/python.exe sdk/cli/qeaf.py simulate \
      examples/vqeabi-demo-qeapp-native/build/releases/vqgraphies-demo-x86_64.qeapp \
      --device violet
  ```

  Hoặc trực tiếp trên LinuxViolet:

  ```bash
  cd /mnt/d/os-system/LinuxViolet/tools/qeaf
  QEAF_HEADLESS=1 ./qeaf-run-host \
      /mnt/d/desktop-webapps/VQEAFEngine/examples/vqeabi-demo-qeapp-native/build/releases/vqgraphies-demo-x86_64.qeapp
  ```

- Test: `examples/vqeabi-demo-qeapp-native/tests/test_project.py` (build,
  inspect, validate device, simulator chạy gói v9 x86_64, chạy host nếu có
  WSL); `product/vqeafengine/test_sdk.py` (`VqGraphiesIntegrationTests`).
- Trong repo VQGraphies: `tools/package/vqeabi_smoke.c` có **164** kiểm tra
  host (gồm mock bảng v9 và suy giảm `-1` trên v6–v8);
  `examples/qeaf_native/build.py --abi 9` build được demo gốc.

## 5. Giới hạn đã biết

- Cửa sổ 720×1560 tốn ~7,35 MiB `.bss` (arena 7 MiB + framebuffer) — sát trần
  module 8 MiB; giảm `-DVQEABI_RT_ARENA_BYTES` hoặc canvas nếu thêm dữ liệu
  toàn cục lớn.
- Mỗi app VQEABI dùng một `vqeabi_app_t` tĩnh; cần nhiều surface thì gọi
  `vqeabi.h` trực tiếp và tự cung cấp lifecycle (không dùng chế độ SDK này).
- Font là Montserrat nhúng sẵn (~243 KB `.rodata`); muốn font khác phải tự
  đóng gói và bỏ qua `vqeabi_font_bytes`.
- Crate `libs/vqgraphies/rust/qeaf`: `cargo check`/`cargo test` **biên dịch**
  bình thường, nhưng test binary `tests/components.rs` bị
  `STATUS_ACCESS_VIOLATION` trên Windows — lỗi có sẵn từ upstream (bản
  `LibraryS` cũng vậy), không phải do tích hợp SDK.
- Bản sao `libs/vqgraphies` là ảnh chụp; khi upstream đổi, chép lại và cập
  nhật `VENDOR.md`. Header `include/vqeabi/qeaf_*.h` phải theo kịp
  `framework/application_api/`.
