# Đối chiếu QEAFEngine với LinuxViolet

LinuxViolet là **OS đích duy nhất** của SDK/runtime trong kho này; tài liệu này
chỉ đối chiếu với cây LinuxViolet hiện tại.

Tài liệu này ghi lại **hành vi thật của hệ điều hành**, không phải hành vi
mong muốn hay mô tả của Android/APK. Nguồn sự thật là mã nguồn LinuxViolet hiện
tại:

- `rootfs-overlay/usr/bin/qeaf-install` — cài `.qeapp` / `.vqea` (gọi
  `qeaf-verify` trước khi giải nén, policy cập nhật kiểu Android, metadata
  `.qeaf-install`);
- `tools/qeaf/src/qeaf-verify.c` + `qeaf_crypto.c` — xác minh ZIP an toàn,
  HMAC-SHA256, Ed25519 `PUBLISHER.SIG`, manifest/ABI/arch/icon và module `.qen`;
- `tools/qeaf/src/qeaf-run.c` — chạy app, giải nén `.vqea` trực tiếp, tick v7, chọn bảng v6–v10;
- `tools/qeaf/src/qen_loader.c` và `qen_loader.h` — kiểm header/module (không
  còn trần 8 MiB);
- `tools/qeaf/src/qeaf_host.c` — bảng API v6–v10, quyền, storage, vẽ chữ,
  clipboard, overlay bàn phím và socket TCP/UDP (v9), system overlay (v10);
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

`qeaf-install` gọi `/usr/bin/qeaf-verify` **trước khi giải nén** (nếu có bất kỳ
lỗi nào, trả `ERROR <CODE> <message>`, exit khác 0 và không động vào app cũ):

1. ZIP hợp lệ: từ chối đường dẫn tuyệt đối/`..`/`\`/ký tự điều khiển, thư mục
   thô, symbolic link, entry trùng tên, entry ZIP mã hóa và ZIP64;
2. `SIGNATURE` bắt buộc: HMAC-SHA256 trên mọi entry (trừ `SIGNATURE`) khớp
   khoá phát triển trong SDK (`SIGNATURE_MISSING`/`SIGNATURE_INVALID`);
3. `PUBLISHER.SIG` nếu có: JSON `ed25519`, fingerprint/key_id khớp khoá công
   khai, chữ ký Ed25519 hợp lệ (`PUBLISHER_SIGNATURE_INVALID`);
4. `manifest.json`: `format=qeapp`, `format_version=2`, `id` an toàn, `name`
   không rỗng/không ký tự điều khiển, `version` dạng X.Y.Z, `entry` là đường
   dẫn `.qen` tương đối <128 byte, `abi_version` 2–9, `architecture` đúng một
   phần tử `arm64`/`aarch64` (gói `x86_64` bị từ chối ngay `ARCH_UNSUPPORTED`),
   `permissions` chỉ dùng quyền đã biết;
5. `assets/icon.rgba` tồn tại đúng 16384 byte (64×64 BGRA);
6. module `.qen` tại `entry`: magic, header, ABI khớp manifest, arch arm64,
   FNV-1a32 payload, import đúng `qeaf_app_api_vN`, export đủ
   `create/start/stop/destroy` (không còn trần 8 MiB).

Sau khi xác minh: giải nén vào staging ext4, ghi `run.sh`/`app.conf` và file
ẩn `.qeaf-install` (id, version, publisher fingerprint, chữ ký, quyền, ABI,
hash gói, thời điểm cài), rồi swap rename vào `/opt/apps/<id>` (giữ `data/`).
Cập nhật phải cùng publisher fingerprint nếu bản cũ đã ký, và không được hạ
version nếu không có `--allow-downgrade`. Kích thước gói/số entry vẫn không bị
giới hạn; SDK có trần cứng chống zip-bomb 4 GiB.

### `.vqea`

`qeaf-install` coi `.vqea` là một ZIP phân phối chứa một `.qeapp`; cả hai lớp
đều được xác minh:

```text
manifest.vqea.json       # qeaf-verify kiểm format/entry/package path/size/sha256
payload/<ten>.qeapp      # verify inner .qeapp đầy đủ rồi mới cài
fonts/                   # được chép vào /opt/apps/<id>/fonts
advanced/                # được chép vào /opt/apps/<id>/advanced
assets/                  # KHÔNG được chép
SIGNATURE                # HMAC-SHA256 outer được kiểm bởi qeaf-verify
```

- Outer ZIP: kiểm vệ sinh ZIP + HMAC-SHA256 (`VQEAF-VQEA-V1` header,
  `VQEA_SIGNATURE_MISSING`/`VQEA_SIGNATURE_INVALID`) + `package.size`/
  `package.sha256` khớp payload (`PAYLOAD_SIZE_MISMATCH`/
  `PAYLOAD_HASH_INVALID`).
- Inner `.qeapp`: chạy đầy đủ các bước xác minh `.qeapp` ở trên trước khi giải
  nén payload.
- `assets/` ngoài payload **không đi vào** `/opt/apps/<id>`; `fonts/` và
  `advanced/` có được chép; app đọc chúng qua `read_file` nếu có `storage.read`.
- `qeaf-run <file.vqea>` (chạy trực tiếp, không cài) kiểm `manifest.vqea.json`:
  `format = "vqea"`, `format_version = 1`, `entry` khớp payload,
  `package.size`/`package.sha256` khớp payload, và có `SIGNATURE` 64 hex; nó
  không kiểm HMAC/Ed25519 và không chép `fonts/`/`advanced/`/`assets/`.
- Parser đọc trực tiếp object `package`; `asset_library.size`/`fonts[].size`
  không còn bị nhầm với payload.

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
| entry < 128 byte, icon 64×64 | **SDK** (`qeapp/device.py`) **và** `qeaf-verify` trên máy |
| Kích thước gói / số entry | **Không ai chặn** khi phát triển — SDK mặc định không trần (chỉ trần cứng zip bomb 4 GiB); `VQEAF_QEAPP_MAX_BYTES` / `VQEAF_QEAPP_MAX_ENTRIES` chỉ dùng khi muốn tự đặt ngân sách |
| Module `.qen` (uint32 ≈4 GiB), header/hash/ABI/arch/section, export lifecycle | **`qeaf-verify` khi cài + `qen_loader.c` khi chạy** (không còn trần 8 MiB) |
| Export ≤ 256 | **`qen_loader.h`** |
| `.vqea` 16 MiB / 96 entry / 16 MiB một entry | **SDK/`vqea.py`**; `qeaf-install` không kiểm trần này |
| `SIGNATURE` / HMAC / `PUBLISHER.SIG` | **`qeaf-verify` trên máy khi cài** (HMAC bắt buộc, Ed25519 nếu có) + SDK/IDE |

Trần 512 KiB / 32 entry từng là **chính sách của SDK**, không phải `qeaf-install`
đang áp, và đã được bỏ khỏi đường build phát triển: `.qeapp` biên dịch ra không
bị giới hạn dung lượng (chỉ còn trần cứng chống zip bomb 4 GiB trong
`qeapp/package.py`/`qecompile.py`). Các kiểm tra còn lại — entry < 128 byte, icon
64×64, module arm64, entry có trong gói — vẫn giữ trong `qeaf validate --device`.
Muốn kiểm một ngân sách nhỏ hơn (test/thiết bị hạn chế), đặt
`VQEAF_QEAPP_MAX_BYTES` / `VQEAF_QEAPP_MAX_ENTRIES`; `0` = không trần.

## 4. Chữ ký trên máy

- `.qeapp`: `qeaf-install` → `qeaf-verify` **kiểm HMAC-SHA256 bắt buộc**; nếu
  có `PUBLISHER.SIG` thì **kiểm Ed25519 trên máy** (thuần C, không cần
  OpenSSL) và ghi fingerprint vào `.qeaf-install`. Thiếu/sửa chữ ký bị từ chối
  trước khi giải nén; UI Files/Browser hiện màn hình lỗi kèm mã lỗi.
- `.vqea`: `qeaf-install` kiểm HMAC outer, `package.sha256`/size và HMAC/
  Ed25519 của inner `.qeapp`. `qeaf-run` chạy trực tiếp `.vqea` vẫn chỉ kiểm
  hex + SHA-256 payload.
- HMAC dùng khoá phát triển công khai nên chỉ bảo đảm toàn vẹn/chống sửa tay;
  Ed25519 (`VQEAF_PUBLISHER_KEY`) xác thực danh tính nhà phát hành. Máy không
  mã hóa toàn bộ nội dung `.qeapp` — cơ chế giống Android APK (ký số và xác
  thực trước khi cài, không mã hóa payload).
- Cập nhật app đã cài: `qeaf-install` từ chối nếu publisher fingerprint khác
  (`SIGNATURE_MISMATCH`) hoặc hạ version (`VERSION_DOWNGRADE`, trừ
  `--allow-downgrade`). Bản cũ chưa có metadata `.qeaf-install` được phép cập
  nhật lần đầu.
- Danh sách tin cậy trên máy (tuỳ chọn, hiển thị trạng thái):
  `/opt/state/qeaf/trusted_publishers` mỗi dòng `<fingerprint> <tên>`.

## 5. Kiểm chứng nhanh trên máy

```bat
:: xác minh trước / cài và chạy
ssh-exec.py run "/usr/bin/qeaf-verify /tmp/app.qeapp"
ssh-exec.py run "/usr/bin/qeaf-install /tmp/app.qeapp"
ssh-exec.py run "QEAF_HEADLESS=1 /usr/bin/qeaf-run /opt/apps/<id>"

:: gói sai kiến trúc / chữ ký (ví dụ Store x86_64):
:: ERROR ARCH_UNSUPPORTED Ứng dụng chỉ hỗ trợ kiến trúc x86_64; thiết bị này cần arm64
:: ERROR SIGNATURE_INVALID Chữ ký số không hợp lệ hoặc gói đã bị sửa đổi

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
  hoặc trong `assets/` của payload `.qeapp` (SDK build không đóng trần dung
  lượng), **không**
  dựa vào `assets/` ngoài payload.
- Không dựa vào `manifest.font` để đổi font trên máy; app phải tự render.
- Không dựa vào `pause`/`resume` để chạy nền; runtime hiện tại không gọi.
- `validate --device` là kiểm tra hợp đồng SDK, không thay thế việc cài thử.
