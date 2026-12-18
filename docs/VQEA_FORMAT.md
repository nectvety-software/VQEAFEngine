# Định dạng gói nâng cao `.vqea`

`.vqea` là **định dạng do VQEAFEngine định nghĩa trong kho mã này**. Không có
đặc tả công khai hay chuẩn bên ngoài nào cho phần mở rộng này; tài liệu này là
nguồn tham chiếu chuẩn. Nó không phải là `.qeapp`, `.vxp`, MRE hay định dạng của
VXPEngine.

## Mục đích

`.vqea` là gói phân phối nâng cao, đóng gói một `.qeapp` đã được SDK QEAF ký
cùng tài nguyên phụ trợ:

- payload `.qeapp` nguyên bản, vẫn chạy được bằng Máy ảo VQEAF;
- font TTF/OTF tùy chọn kèm giấy phép;
- thư mục `advanced/` tùy chọn cho theme, cấu hình, dữ liệu mở rộng;
- manifest có kích thước, SHA-256 và chữ ký HMAC của toàn bộ gói.

`.vqea` là **lớp phân phối**, không thay thế runtime `.qeapp`. LinuxViolet hỗ
trợ cả hai: `qeaf-install` gọi `/usr/bin/qeaf-verify` để kiểm HMAC của outer
bundle + `package.size`/`package.sha256` + verify đầy đủ inner `.qeapp`
(SIGNATURE/PUBLISHER.SIG/arch/module) rồi mới cài; `qeaf-run` có thể chạy trực
tiếp `.vqea` sau khi kiểm `manifest.vqea.json` + `package.size`/`package.sha256`
(không kiểm HMAC/Ed25519 ở đường chạy trực tiếp). Ngoài payload, OS chỉ chép
thêm `fonts/` và `advanced/` khi cài — `assets/` ngoài payload bị bỏ. Xem
[OS_ALIGNMENT.md](OS_ALIGNMENT.md).

> **Parser `package`:** `qeaf-run` đọc trực tiếp `package.size` /
> `package.sha256`, nên `asset_library.size` và `fonts[].size` không còn bị
> nhầm. Bản `qeaf-run` cũ trước bản sửa có thể báo
> `payload size does not match manifest`; `qeaf-install` vẫn cài đúng. Build/flash
> lại `qeaf-run` để dùng bản sửa.

## Bố cục ZIP

Gói là một tệp ZIP chuẩn, không mã hóa, các entry được sắp xếp theo tên:

```text
manifest.vqea.json
payload/<ten>.qeapp
fonts/<ten-font>.ttf              # tùy chọn
fonts/licenses/<ten-giay-phep>    # tùy chọn, bắt buộc đi kèm font
advanced/<duong-dan>              # tùy chọn
assets/<duong-dan>                # tùy chọn (asset library)
SIGNATURE
```

> **Hành vi thật của LinuxViolet** (`qeaf-install`): payload được cài; `fonts/`
> và `advanced/` được chép vào `/opt/apps/<id>`; **`assets/` ngoài payload không
> được chép**, nên app không đọc được sau khi cài. `qeaf-run <file.vqea>` chạy
> trực tiếp cũng chỉ unzip payload, bỏ `fonts/`, `advanced/`, `assets/`. Chi
> tiết đầy đủ ở [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

- `.qeapp` và `SIGNATURE` được lưu bằng `ZIP_STORED`; entry khác dùng DEFLATE.
- Timestamp cố định `2026-01-01 00:00:00`, không ghi metadata hệ thống, nên cùng
  đầu vào tạo ra cùng byte đầu ra.
- Tên entry là đường dẫn POSIX tương đối; `..`, đường dẫn tuyệt đối và dấu `\`
  bị từ chối.

## Manifest

`manifest.vqea.json` là JSON UTF-8, sắp xếp khóa, ví dụ:

```json
{
  "format": "vqea",
  "format_version": 1,
  "id": "org.example.demo",
  "name": "Demo",
  "version": "1.2.3",
  "min_os": "0.1.0",
  "architecture": ["arm64"],
  "abi_version": 6,
  "entry": "payload/demo.qeapp",  "package": {
    "path": "payload/demo.qeapp",
    "name": "demo.qeapp",
    "size": 123456,
    "sha256": "<64 ky tu hex>"
  },
  "fonts": [
    {
      "name": "GoogleSansFlex_36pt-Regular",
      "path": "fonts/GoogleSansFlex_36pt-Regular.ttf",
      "size": 133876,
      "sha256": "<64 ky tu hex>",
      "license": "fonts/licenses/OFL.txt"
    }
  ],
  "advanced": {
    "features": ["signed-container", "embedded-fonts", "advanced-assets"],
    "asset_count": 1,
    "asset_bytes": 4096,
    "source_manifest": "manifest.json",
    "config": "release"
  },
  "asset_library": {
    "path": "assets",
    "file_count": 0,
    "size": 0,
    "roots": [],
    "skipped": []
  },
  "created_by": "VQEAFEngine vqea 1.0.0"
}
```

Trường bắt buộc: `format`, `format_version`, `id`, `name`, `version`, `entry`,
`package`, `fonts`, `advanced`. `abi_version` đi theo payload `.qeapp`; giá trị
hợp lệ hiện tại là 6 hoặc 7. `id` và `version` được kiểm tra theo cùng quy tắc
của manifest QEAPP. `asset_library` là tùy chọn (bundle cũ vẫn hợp lệ); khi có mặt
thì được kiểm chứng như mô tả ở mục Giới hạn.

Lệnh `validate`/`preview` thêm khóa `container` vào kết quả đọc (không ghi ngược
vào gói):

```json
"container": { "entries": 6, "size": 389035 }
```

## Chữ ký

`SIGNATURE` là chuỗi hex ASCII của HMAC-SHA256:

```text
key     = VQEAF-QEAPP-DEV-KEY-2026
header  = "VQEAF-VQEA-V1" + NUL
for name in sorted(entries without SIGNATURE):
    header += name (UTF-8) + NUL
    header += uint32_le(len(data))
    header += data
signature = hex(HMAC-SHA256(key, header))
```

Đây là **khóa phát triển dùng chung**, cùng mức tin cậy với chữ ký `.qeapp`:
phát hiện sửa đổi ngoài ý muốn hoặc cố ý khi không có khóa, nhưng không xác thực
danh tính nhà phát hành. Không dùng mô hình này cho kho ứng dụng công khai.

> **Trên LinuxViolet:** `qeaf-install` → `qeaf-verify` **kiểm HMAC của outer
> bundle** (`VQEA_SIGNATURE_MISSING`/`VQEA_SIGNATURE_INVALID`) và verify đầy đủ
> inner `.qeapp` (HMAC + Ed25519 nếu có). `qeaf-run` khi chạy trực tiếp `.vqea`
> vẫn chỉ kiểm `SIGNATURE` là 64 ký tự hex và SHA-256 payload. Xem
> [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

## Giới hạn

| Giới hạn | Mặc định | Ghi đè |
| --- | --- | --- |
| Kích thước tệp gói | 16 MiB | `VQEAF_VQEA_MAX_BUNDLE` / `--max-bundle` |
| Tổng dữ liệu sau giải nén | 16 MiB | như trên |
| Số entry | 96 | `VQEAF_VQEA_MAX_ENTRIES` / `--max-entries` |
| Kích thước một entry sau giải nén | 16 MiB | `VQEAF_VQEA_MAX_ENTRY` / `--max-entry` |
| Trần cứng (không bao giờ nới) | 4 GiB gói, 2 GiB entry | — |

Giá trị `0` nghĩa là **không giới hạn**; `--unlimited` đặt cả ba về `0`. Trần cứng
luôn áp dụng sau cùng: nó chỉ chặn một trường độ dài hỏng trong ZIP, không chặn
gói thật.

Vì sao mặc định lại chặt: các con số này là **hợp đồng của SDK**, không phải
giới hạn mà `qeaf-install` đang áp. Trên LinuxViolet, `qeaf-install` chỉ unzip
và sao chép; `qeaf-run` mới kiểm module và payload. Vì vậy một `.vqea` vượt
16 MiB vẫn có thể cài nếu thiết bị đủ RAM/đĩa, nhưng SDK cảnh báo trước và
`vqea.py build` mặc định chặn. Trình biên dịch trong IDE (`app/qeapp_runner.py`)
và `build_release.ps1` đặt sẵn `--unlimited`, nên nút Build .vqea không chạm
trần.

> **Lưu ý về phía OS.** `qeaf-install`/`qeaf-verify` đọc và kiểm
> `manifest.vqea.json`, SHA-256 payload, HMAC outer, vệ sinh ZIP và inner
> `.qeapp` đầy đủ (chữ ký/arch/module). Nó không áp trần 16 MiB/96 entry của
> SDK. `qeaf-run <file.vqea>` chạy trực tiếp vẫn chỉ kiểm `format`,
> `format_version`, `entry`, `size`, `sha256` và `SIGNATURE` 64 hex.

### Thư viện hình ảnh

`--library-dir` (hoặc biến `VQEAF_ASSET_LIBRARY`) gắn toàn bộ cây ảnh vào bundle
dưới tiền tố `assets/`. Khi không truyền, trình biên dịch tự dò
`VQEAFOS/assets/imported` — chỉ nhận thư mục **rộng** (≥ 2 bộ sưu tập, ≥ 20 tệp)
để `assets/ui/icons` của chính dự án không bị nhận nhầm. `--no-library` tắt hẳn.

> **Quan trọng:** thư viện này **không được `qeaf-install` cài vào app**. OS
> hiện chỉ chép `fonts/` và `advanced/`; `assets/` ngoài payload bị bỏ. Đây là
> metadata/phân phối cho công cụ host, không phải asset runtime. Muốn asset đi
> cùng app trên violet, đặt nó trong `advanced/` của `.vqea` hoặc trong
> `assets/` **của payload `.qeapp`** (SDK không còn đóng trần dung lượng/số entry).

Manifest ghi lại thư viện để `validate` kiểm chứng được:

```json
"asset_library": {
  "path": "assets",
  "file_count": 182,
  "size": 3942998,
  "roots": ["google-material-symbols", "qeafdropos", "vqeaf-art", "vqeaf-monochrome"],
  "skipped": []
}
```

`validate` đối chiếu `file_count` và `size` với entry thật trong ZIP; lệch nhau thì
báo `ASSET_MISMATCH`. Trường này là tùy chọn, nên bundle do trình biên dịch cũ tạo
vẫn hợp lệ.

### Giới hạn của `.qeapp` bên trong

Payload `.qeapp` vẫn do SDK biên dịch. SDK **không** giới hạn kích thước gói
hay số entry khi phát triển: mặc định cả hai trần bằng trần cứng chống zip bomb
4 GiB (`QEAPP_HARD_CEILING`), khác với trần 16 MiB / 96 entry của chính `.vqea`
ở trên. `VQEAF_QEAPP_MAX_BYTES` / `VQEAF_QEAPP_MAX_ENTRIES` vẫn đặt được ngân
sách nhỏ hơn khi cần (`0` = không trần). Nhờ vậy ảnh trong `assets/` đi được vào
payload chứ không chỉ vào bundle.

## Lệnh

Phần cài đặt chỉ có **một** bản: `sdk/cli/vqea.py`. Trong mã nguồn,
`product/vqeafengine/vqea.py` chỉ là cửa vào chuyển tiếp (bản sao cũ đã bị bỏ
vì hai bản lệch nhau); bản cài stage thẳng `sdk/cli/vqea.py`. Hai đường lệnh
dưới đây chạy đúng cùng một mã:

```powershell
# Build .qeapp bằng SDK rồi đóng gói .vqea
python product\vqeafengine\vqea.py build "D:\Projects\Demo" --config release

# Kèm font và tài nguyên nâng cao
python product\vqeafengine\vqea.py build "D:\Projects\Demo" --config release `
  --font "D:\desktop-webapps\VQEAFEngine\fonts\Google_Sans_Flex\static\GoogleSansFlex_36pt-Regular.ttf" `
  --advanced-dir "D:\Projects\Demo\advanced"

# Kiểm tra, xem metadata, giải nén
python product\vqeafengine\vqea.py validate "D:\Projects\Demo\build\releases\demo.vqea"
python product\vqeafengine\vqea.py preview  "D:\Projects\Demo\build\releases\demo.vqea"
python product\vqeafengine\vqea.py extract  "D:\Projects\Demo\build\releases\demo.vqea" --output "D:\Temp\demo-vqea"
```

Trong IDE, chọn **Build .vqea** ở thanh build của dự án QEAPP. Mục tiêu này
build `.qeapp` trước, sau đó gọi `vqea.py` cạnh `qeaf.py`; kết quả nằm ở
`build\releases\<ten>.vqea`.

`--config all` tạo cả bản release và debug; khi đó không dùng `--output`.
`--no-build` dùng lại `.qeapp` đã có (hữu ích khi kiểm thử container).

Gói `.qeapp` bên trong có thể kiểm tra độc lập bằng Python SDK hoặc công cụ
Rust, không cần chạy lại `vqea.py`:

```powershell
# Python SDK — đường build/kiểm tra chính
python sdk\cli\qeaf.py validate "...\demo.qeapp"
python sdk\cli\qeaf.py simulate "...\demo.qeapp" --device violet --screenshot demo.png

# Rust tooling — kiểm tra/đóng gói, không phải runtime
cargo run --locked -p qeaf-cli -- validate "...\demo.qeapp"
cargo run --locked -p qeaf-cli -- inspect  "...\demo.qeapp" --json
```

Dùng cách này khi cần tách lỗi container `.vqea` khỏi lỗi gói `.qeapp`.

## Kiểm tra của trình biên dịch (host)

`vqea.py validate` chạy trên PC, không phải trên LinuxViolet. Nó kiểm tra:

1. ZIP hợp lệ, không entry trùng, không entry mã hóa, không đường dẫn nguy hiểm;
2. manifest đúng format/version và đủ trường;
3. `entry` trỏ đúng payload và SHA-256/kích thước khớp;
4. SHA-256 của từng font khớp;
5. chữ ký HMAC khớp sau khi tính lại từ toàn bộ entry;
6. nếu có `asset_library`: số tệp và số byte dưới `assets/` khớp manifest.

Lỗi trả mã ổn định như `SIGNATURE_INVALID`, `PAYLOAD_MISMATCH`,
`FONT_MISMATCH`, `UNSAFE_PATH`, `BUNDLE_TOO_LARGE`, `ASSET_MISMATCH`.

Lệnh `library` in ra thư viện mà trình biên dịch sẽ dùng, để kiểm tra trước khi build:

```powershell
python product\vqeafengine\vqea.py library
```

## Quan hệ với VXPEngine

VQEAFEngine và VXPEngine là hai dự án riêng. Chúng chỉ giống nhau ở vỏ giao diện
người dùng/installer. `.vqea` không có quan hệ với `.vxp`, MRE, VXPEmu hay gói
của VXPEngine; không dùng công cụ VXP để build hoặc kiểm tra `.vqea`.
