# Đối chiếu QEAFEngine với LinuxViolet

Tài liệu này ghi lại **hành vi thật của hệ điều hành**, không phải hành vi
mong muốn hay mô tả của Android/APK. Nguồn sự thật là mã nguồn LinuxViolet hiện
tại:

- `rootfs-overlay/usr/bin/qeaf-install` — cài `.qeapp` / `.vqea`;
- `tools/qeaf/src/qeaf-run.c` — chạy app, giải nén `.vqea` trực tiếp, tick v7, chọn bảng v8/v7/v6;
- `tools/qeaf/src/qen_loader.c` và `qen_loader.h` — kiểm header/module;
- `tools/qeaf/src/qeaf_host.c` — bảng API v6–v8, quyền, storage, vẽ chữ, clipboard và overlay bàn phím;
- `tools/launcher/launcher.c` — đọc `/opt/apps/<id>/app.conf`;
- `docs/qeaf.md` — mô tả runtime của OS.

Khi tài liệu VQEAFEngine và mã OS khác nhau, **mã OS thắng**. Mục đích của
trang này là để các tài liệu khác không hứa những gì máy không làm.

## 1. Ba loại gói trên máy

| Gói | `qeaf-install` làm gì | `qeaf-run <file>` làm gì |
|---|---|---|
| `.qeapp` | unzip toàn bộ; đọc `manifest.json`; cài vào `/opt/apps/<id>`; tạo `run.sh` + `app.conf` | unzip vào `/tmp/qeaf-pkg.<pid>/unpack`; chạy trực tiếp, không cài |
| `.vqea` | unzip outer; tìm `payload/*.qeapp` (hoặc `*.qeapp` ở gốc); unzip payload; cài payload; chép thêm `fonts/` và `advanced/` | unzip outer; kiểm `manifest.vqea.json`; unzip **chỉ payload** vào `/tmp/.../app`; bỏ `fonts/`, `advanced/`, `assets/` |
| `.vqea-run` | không qua installer | đọc footer `QEAFBNDL`, giải nén tar.gz vào `/tmp`, chạy |

### `.qeapp`

`qeaf-install` chỉ kiểm:

1. có `manifest.json`;
2. `id` đọc được bằng `sed` và không chứa `/`, `..`, hoặc bắt đầu bằng `.`;
3. có `entry`; nếu không, thử `native/arm64/app.qen`.

Sau đó nó `rm -rf /opt/apps/<id>` và `cp -a` toàn bộ payload. Nó **không**
kiểm:

- kích thước gói hay số entry;
- độ dài đường dẫn `entry`;
- kích thước `assets/icon.rgba`;
- `SIGNATURE` hay HMAC;
- `architecture` trong manifest.

`qeaf-run` sau đó mới kiểm module `.qen` (magic, ABI, kiến trúc, hash, kích
thước section). Vì vậy một gói sai có thể **cài thành công** rồi mới chết ở
`qeaf-run`.

### `.vqea`

`qeaf-install` coi `.vqea` là một ZIP chứa một `.qeapp`:

```text
manifest.vqea.json       # installer KHÔNG đọc
payload/<ten>.qeapp      # được unzip và cài
fonts/                   # được chép vào /opt/apps/<id>/fonts
advanced/                # được chép vào /opt/apps/<id>/advanced
assets/                  # KHÔNG được chép
SIGNATURE                # installer KHÔNG kiểm
```

Điểm quan trọng:

- `assets/` ngoài payload **không đi vào** `/opt/apps/<id>`. Vì `qeaf_host.c`
  sandbox `read_file` trong thư mục app, app không thấy các tệp này sau khi cài.
- `fonts/` và `advanced/` **có** được chép; app có thể đọc chúng bằng
  `read_file` nếu có quyền `storage.read`.
- `qeaf-install` không kiểm `manifest.vqea.json`, không kiểm SHA-256, không
  kiểm chữ ký. Nó chỉ tìm payload.
- `qeaf-run <file.vqea>` (chạy trực tiếp, không cài) kiểm `manifest.vqea.json`:
  `format = "vqea"`, `format_version = 1`, `entry` khớp đường dẫn payload,
  `package.size`/`package.sha256` khớp payload, và có `SIGNATURE` là 64 ký tự
  hex. Nó **không** kiểm giá trị HMAC; và nó không chép
  `fonts/`/`advanced/`/`assets/` vào thư mục chạy tạm.
- Parser đọc trực tiếp object `package`; `asset_library.size` và `fonts[].size`
  không còn bị nhầm với payload. Source đã sửa trong `qeaf-run.c`; rootfs/boot
  image mới đã build nhưng **chưa flash**. Binary `qeaf-run` cũ trên máy vẫn cần
  thay bằng image mới; bản build thử arm64 đã chạy đúng trên violet.

## 2. Runtime

### Entry và kiến trúc

`qeaf-run` đọc `"entry"` bằng tìm chuỗi phẳng. Nếu file không tồn tại, nó thử
lần lượt:

```text
native/arm64/app.qen
native/aarch64/app.qen
native/arm64v8/app.qen
```

Đây là fallback của OS; SDK chỉ tạo và kiểm `native/arm64/app.qen`.
Loader so `arch` với kiến trúc runtime:

| `arch` | Runtime |
|---:|---|
| 1 | arm64/aarch64 (violet) |
| 2 | x86_64 (`qeaf-sim` trên host) |

LinuxViolet không có loader cho `armeabi-v7a`/x86. Một `.qeapp` format v2 chỉ có
một module, nên không có chuyện nhiều ABI nằm trong cùng gói.

### Canvas và orientation

Mặc định canvas logic là **720×1560**; màn hình xoay ngang chỉ letterbox canvas
đó. Manifest có thể opt-in:

```json
"orientation": "landscape"
```

Khi đó `qeaf-run` dùng canvas logic **1560×720**, gọi `nv_set_rotation(90)` sau
khi mở display và khôi phục rotation cũ khi app thoát. ABI v6 không đổi: app
nhận cùng bảng hàm, chỉ khác kích thước canvas. `qeaf-sim` x86 hiện vẫn cố định
720×1560, nên test landscape phải dùng `qeaf-run-host` hoặc thiết bị.

### Lifecycle thật

`qeaf-run` lấy và gọi các export bắt buộc/tuỳ chọn:

```text
create, start, stop, destroy, on_input
on_tick                  # chỉ module ABI v7, ~16 ms/lần
```

Touch stream: một `pressed=1` khi đặt ngón, các `pressed=1` tiếp theo khi ngón
di chuyển (cùng `code`), rồi `pressed=0` khi nhấc. Nhờ vậy joystick analog nhận
được drag; nếu runtime chỉ gửi down/up thì joystick sẽ đứng ở vị trí chạm đầu.

`pause`/`resume` có thể có trong bảng export nhưng **runtime hiện tại không
gọi**. Đừng dựa vào chúng để tiết kiệm tài nguyên.

### Quyền

`qeaf_host_permissions()` đọc mảng `"permissions"` trong manifest. Nếu không
tìm thấy hoặc mask bằng 0, runtime cấp mặc định:

```text
ui.display | input.receive
```

`read_file` chỉ hoạt động khi có `storage.read`; đường dẫn phải tương đối,
không chứa `..`, và được ghép vào thư mục app. Đây là sandbox đường dẫn, không
phải sandbox kernel.

ABI v7 thêm ghi/liệt kê/xoá dưới `<app-dir>/data/`:

- write/remove cần `storage.write.app`; list/read cần `storage.read`;
- `read_file("data/...")` đọc vùng dữ liệu; `read_file("assets/...")` vẫn đọc
  package;
- `qeaf-install` giữ `data/` khi cài lại;
- `.qeapp`/`.vqea` chạy trực tiếp dùng thư mục tạm nên không bền qua lần chạy.

### Timer v7

`qeaf-run` chọn bảng v6 cho module ABI 2–6, bảng v7 cho module ABI 7 và bảng
v8 cho module ABI 8. Với v7/v8 nó gọi export tuỳ chọn
`on_tick(handle, now_ms, dt_ms)` khoảng 16 ms/lần; `dt_ms` bị kẹp và tick lỡ
được gộp. `QEAF_TEST_TICKS`/`QEAF_TICK_MS` chỉ dùng cho test headless.
`qeaf-sim.exe` không hỗ trợ v7/v8 vì source C của nó không còn trong repo.

### Dịch vụ OS v8

- Clipboard: `qeaf_clip_set_text/uri/file`, `qeaf_clip_peek`, `qeaf_clip_count`,
  `qeaf_clip_clear` dùng chung `nova-clipboard` (`/opt/state/clipboard.d`, đổi
  bằng `NOVA_STATE_DIR`; 24 mục, TEXT/FILE/IMAGE/URI, dedup-to-front, mirror
  `/opt/state/clipboard`). `clip_set_file` cần `storage.read` và file thường
  tồn tại. Cùng kho với Files/browser/launcher/shell.
- Bàn phím hệ thống: `qeaf_ime_request/poll/cancel` mở overlay cục bộ của
  `qeaf-run` (`qeaf_host.c`) vẽ bằng `nova-kb`; TEXT có Telex VI + nút
  Clipboard, NUMERIC trang số, PASSWORD không Telex/clipboard/log. Headless
  trả `-1` khi request. Không còn Unix socket IME cho app QEAF.
- Cỡ chữ: `font_scale_percent` đọc `/opt/state/font_scale`, kẹp 85–150; app
  nhân cỡ chữ Material theo giá trị này (CodeEditor cũng scale grid/gutter).
- `qeaf-app` ABI 8 phải khai báo `abi_version: 8` và import `qeaf_app_api_v8`;
  wrapper C ở `framework/application_api/qeaf_os_services.h`, Rust `ApiV8`.

### Chữ và font

`qeaf_host.c` vẽ chữ bằng bảng `font8x8` ASCII, scale theo kích thước. Runtime
**không đọc `manifest.font`** và không mở TTF. Vì vậy:

- `manifest.font` là metadata cho IDE/thiết kế và kiểm tra SDK, không phải font
  mà `qeaf-run` sẽ dùng;
- app muốn có TTF phải tự mang font và tự render (ví dụ VQGraphies trong
  `filemanager-qeapp-native`), hoặc chấp nhận face 8×8 của runtime;
- `fonts/` trong `.vqea` được installer chép vào app dir nhưng `qeaf-run`
  không tự dùng; nó chỉ có ích nếu chính app đọc file đó.

### Icon

`qeaf-install` ghi `app.conf` với `ICON` là **ký tự đầu của tên app**. Launcher
dùng ký tự đó làm glyph, không mở `assets/icon.rgba`.

`assets/icon.rgba` vẫn là **hợp đồng của SDK** (64×64 BGRA, 16384 byte) và
`qeaf validate --device` kiểm nó; nhưng đừng nói "launcher đang đọc icon.rgba"
khi code launcher hiện tại không làm vậy.

## 3. Giới hạn: cái nào máy thật sự chặn

| Giới hạn | Ai kiểm |
|---|---|
| 32 entry ZIP, 512 KiB gói, entry < 128 byte, icon 64×64 | **SDK** (`qeapp/device.py`, `qeapp/package.py`) — `qeaf-install` không kiểm |
| Module `.qen` ≤ 8 MiB, header/hash/ABI/arch/section | **`qen_loader.c` trên máy** |
| Export ≤ 256 | **`qen_loader.h`** |
| `.vqea` 16 MiB / 96 entry / 16 MiB một entry | **SDK/`vqea.py`**; `qeaf-install` không kiểm |
| `SIGNATURE` / HMAC / `PUBLISHER.SIG` | **SDK/IDE**; máy không xác thực HMAC, `.vqea` chỉ kiểm hex tồn tại |

Các con số 32/512/128/icon vẫn nên giữ: chúng là hợp đồng an toàn để gói vừa
RAM và vừa giới hạn thiết kế, nhưng không được mô tả là "installer sẽ từ chối".
Nếu cần một gói lớn hơn cho thiết bị, phải sửa cả SDK **và** kiểm lại
`qeaf-install`/`qeaf-run`; hiện tại `qeaf-install` sẽ vẫn cài.

## 4. Chữ ký: đừng hứa quá mức

- `.qeapp`: `qeaf-install` và `qeaf-run` **không kiểm** `SIGNATURE`; SDK/IDE
  kiểm HMAC và `PUBLISHER.SIG`.
- `.vqea`: `qeaf-run` trực tiếp kiểm `SIGNATURE` là 64 hex và payload SHA-256,
  nhưng **không kiểm HMAC**; `qeaf-install` không kiểm gì.
- HMAC dùng khoá phát triển công khai, chỉ bắt sửa đổi/hỏng gói; không xác thực
  danh tính nhà phát hành.
- Ed25519 `PUBLISHER.SIG` chỉ được kiểm bởi SDK/IDE/công cụ host; máy chưa có
  mã Ed25519.

## 5. Kiểm chứng nhanh trên máy

```bat
:: cài và chạy
ssh-exec.py run "/usr/bin/qeaf-install /tmp/app.qeapp"
ssh-exec.py run "QEAF_HEADLESS=1 /usr/bin/qeaf-run /opt/apps/<id>"

:: chạy trực tiếp .vqea (kiểm manifest + SHA-256 payload)
ssh-exec.py run "QEAF_HEADLESS=1 /usr/bin/qeaf-run /tmp/app.vqea"

:: xem manifest/entry installer thực sự đọc
ssh-exec.py run "sed -n 's/.*\\\"entry\\\"[[:space:]]*:[[:space:]]*\\\"\\([^\\\"]*\\)\\\".*/\\1/p' /opt/apps/<id>/manifest.json"
```

Kỳ vọng package hợp lệ:

```text
INSTALL-OK <id>
qeaf-run: dir=... perms=0x...
qeaf-run: abi=6 code=<n> exports=<n>      # abi=7/8 với package v7/v8
qeaf-run: start() = 0
```

## 6. Việc SDK/IDE cần làm để bám sát OS

- Build mặc định arm64; simulator chỉ là target `x86_64`.
- Không đóng `icon.png`/`icon-64.png` preview vào `.qeapp`; runtime không dùng.
- Muốn asset lớn đi cùng app: đặt trong `advanced/` của `.vqea` (được chép)
  hoặc trong `assets/` của payload `.qeapp` (bị giới hạn 512 KiB), **không**
  dựa vào `assets/` ngoài payload.
- Không dựa vào `manifest.font` để đổi font trên máy; app phải tự render.
- Không dựa vào `pause`/`resume` để chạy nền; runtime hiện tại không gọi.
- `validate --device` là kiểm tra hợp đồng SDK, không thay thế việc cài thử.
