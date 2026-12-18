# Ký ứng dụng và nhà phát hành tin cậy

Gói `.qeapp` có **hai** lớp ký khác nhau. Biết lớp nào làm được gì là điều kiện
để không hứa sai về bảo mật.

| Lớp | Công cụ | Khoá | Trả lời câu hỏi |
|---|---|---|---|
| HMAC-SHA256 (có sẵn) | SDK/IDE (host) | một khoá phát triển nằm trong SDK | "Gói có bị sửa sau khi đóng gói không?" |
| Ed25519 (mới) | SDK, IDE, công cụ host | khoá riêng của từng nhà phát hành | "Ai đóng gói ứng dụng này?" |

> **LinuxViolet xác thực chữ ký khi cài đặt.** `qeaf-install` gọi
> `/usr/bin/qeaf-verify` trước khi giải nén: HMAC-SHA256 `SIGNATURE` là bắt
> buộc, `PUBLISHER.SIG` (Ed25519) được xác thực nếu có; gói bị sửa/thiếu chữ
> ký bị từ chối (`SIGNATURE_MISSING`, `SIGNATURE_INVALID`,
> `PUBLISHER_SIGNATURE_INVALID`) và UI hiện màn hình lỗi. `qeaf-run` chạy
> trực tiếp `.vqea` vẫn chỉ kiểm hex + SHA-256 payload; xem
> [OS_ALIGNMENT.md](OS_ALIGNMENT.md). Vì HMAC dùng khoá công khai, chỉ coi HMAC
> là kiểm tra toàn vẹn; tin cậy danh tính nhà phát hành dựa vào Ed25519.

Khoá HMAC `VQEAF-QEAPP-DEV-KEY-2026` công khai trong SDK, nên ai có SDK cũng
tạo được gói "hợp lệ". Nó chỉ bắt lỗi hỏng gói và sửa tay. **Không** dùng nó để
nói ứng dụng đáng tin.

## Tạo khoá nhà phát hành

```powershell
python sdk\cli\qeaf.py publisher init --name "ACME Studio" --out D:\keys
```

Sinh hai tệp:

- `publisher.key` — khoá riêng, giữ trên máy, không commit;
- `publisher.pub` — khoá công khai, phát cho người dùng.

Lệnh in `publisher : <key id>` (16 ký tự hex đầu của SHA-256 khoá công khai).
Fingerprint đầy đủ dài 64 ký tự hex.

## Ký gói

```powershell
# ký lại một gói đã build
python sdk\cli\qeaf.py sign demo.qeapp --key D:\keys\publisher.key

# hoặc để bước build tự ký: dùng cho IDE và build.py
$env:VQEAF_PUBLISHER_KEY = "D:\keys\publisher.key"
python sdk\cli\qeaf.py build D:\Projects\Demo --config release
```

Gói có thêm entry `PUBLISHER.SIG` (JSON): scheme, key id, fingerprint, tên,
khoá công khai và chữ ký Ed25519. Chữ ký phủ mọi entry trừ `SIGNATURE` và chính
`PUBLISHER.SIG`; HMAC được tính **sau** nên cũng phủ `PUBLISHER.SIG`.

Đổi một byte trong `manifest.json` là chữ ký sai. Ngay cả người biết khoá HMAC
và ký lại gói cũng không tạo được chữ ký nhà phát hành mới — đó là điểm khác
biệt so với HMAC.

## Tin cậy một nhà phát hành

```powershell
python sdk\cli\qeaf.py trust add D:\keys\publisher.pub
python sdk\cli\qeaf.py trust add demo.qeapp        # lấy khoá từ PUBLISHER.SIG
python sdk\cli\qeaf.py trust list
python sdk\cli\qeaf.py trust remove e3d920bcd356931d
```

Danh sách tin cậy nằm ở `%APPDATA%\VQEAFEngine\trusted_publishers.json`
(đổi bằng `VQEAF_PUBLISHER_STORE`). Khoá được so bằng **fingerprint đầy đủ**,
không chỉ key id ngắn.

Kiểm tra gói và bắt buộc phải tin cậy:

```powershell
python sdk\cli\qeaf.py preview demo.qeapp
python sdk\cli\qeaf.py validate demo.qeapp --require-trusted
```

`preview` in thêm `publisher_signed`, `publisher_key_id`, `publisher_fingerprint`,
`publisher_name`, `publisher_trusted`. `publisher_authenticated` nay là
`publisher_trusted` (trước đây luôn `false`).

## Mã lỗi

| Mã | Nghĩa |
|---|---|
| `PUBLISHER_SIGNATURE_INVALID` | `PUBLISHER.SIG` hỏng, sai định dạng, hoặc chữ ký không khớp nội dung |
| `PUBLISHER_UNTRUSTED` | Gói ký bằng khoá không có trong danh sách tin cậy (`--require-trusted`) |
| `PUBLISHER_MISSING` | Cần nhà phát hành tin cậy nhưng gói không có `PUBLISHER.SIG` |

## Xác thực trên thiết bị (LinuxViolet)

- `/usr/bin/qeaf-verify` (C static) kiểm cấu trúc ZIP an toàn (không traversal/
  symlink/entry trùng/entry mã hóa/ZIP64), tính lại HMAC-SHA256 trên toàn bộ
  entry (trừ `SIGNATURE`) và so khớp hằng thời gian.
- Nếu có `PUBLISHER.SIG`: kiểm JSON/scheme `ed25519`, fingerprint/key_id khớp
  khoá công khai, và xác thực Ed25519 trên digest SHA-256 chuẩn hoá. Sai →
  `PUBLISHER_SIGNATURE_INVALID`; thiếu → gói vẫn cài được ở mức toàn vẹn HMAC
  nhưng UI ghi rõ "Chưa có chữ ký nhà phát triển".
- Manifest/ABI/kiến trúc (`arm64`)/icon 64×64/header `.qen` đều được kiểm tra
  trước khi giải nén; gói x86_64 bị từ chối ngay với `ARCH_UNSUPPORTED` (không
  còn cài xong rồi mới chết ở `qeaf-run`). Module `.qen` không còn trần 8 MiB.
- `qeaf-install` lưu metadata `.qeaf-install` trong `/opt/apps/<id>`; cập nhật
  phải cùng publisher fingerprint (nếu bản cũ đã ký) và không được hạ version
  trừ khi `--allow-downgrade`. Lỗi trả `ERROR <CODE> <message>`; Files hiển
  thị màn hình lỗi có mã/thông báo và nút Thử lại, Browser hiển thị màn hình
  lỗi tương ứng.
- Danh sách publisher tin cậy trên thiết bị (tuỳ chọn):
  `/opt/state/qeaf/trusted_publishers`, mỗi dòng `<fingerprint> <tên>`; chỉ
  hiển thị trạng thái tin cậy, không thay đổi việc xác thực chữ ký.
- Danh sách tin cậy trên PC (`%APPDATA%\VQEAFEngine\trusted_publishers.json`)
  vẫn dùng cho `--require-trusted` và `qeaf validate --device`.

## Giới hạn — đọc trước khi quảng cáo

- HMAC-SHA256 dùng khoá phát triển công khai trong SDK nên chỉ phát hiện sửa
  đổi/hỏng gói; muốn xác thực danh tính nhà phát hành hãy ký bằng khoá
  `VQEAF_PUBLISHER_KEY` (Ed25519). Máy xác thực chữ ký số, **không** mã hóa
  toàn bộ nội dung gói `.qeapp` (giống APK của Android: ký và kiểm chữ ký,
  không mã hóa payload).
- Khoá riêng là tệp văn bản thuần (hex) trong thư mục người dùng, đặt quyền
  0600 nếu hệ điều hành hỗ trợ. Trên Windows, quyền này không được áp; bảo vệ
  tệp bằng tài khoản Windows.
- Chưa có thu hồi khoá, chưa có chứng chỉ, chưa có dấu thời gian. `trust remove`
  chỉ bỏ tin cậy trên máy hiện tại.
- Ed25519 viết bằng Python thuần (không thêm phụ thuộc), nên ký/kiểm mất khoảng
  0,2 giây mỗi lần. Không phải đường nóng.
