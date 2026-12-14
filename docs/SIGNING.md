# Ký ứng dụng và nhà phát hành tin cậy

Gói `.qeapp` có **hai** lớp ký khác nhau. Biết lớp nào làm được gì là điều kiện
để không hứa sai về bảo mật.

| Lớp | Công cụ | Khoá | Trả lời câu hỏi |
|---|---|---|---|
| HMAC-SHA256 (có sẵn) | SDK/IDE (host) | một khoá phát triển nằm trong SDK | "Gói có bị sửa sau khi đóng gói không?" |
| Ed25519 (mới) | SDK, IDE, công cụ host | khoá riêng của từng nhà phát hành | "Ai đóng gói ứng dụng này?" |

> **LinuxViolet không xác thực HMAC.** `qeaf-install` không kiểm `SIGNATURE`;
> `qeaf-run` khi chạy trực tiếp `.vqea` chỉ kiểm `SIGNATURE` là 64 ký tự hex
> và SHA-256 payload, không kiểm giá trị HMAC. Đừng mô tả HMAC là "runtime
> thiết bị đã xác thực". Xem [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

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

## Giới hạn — đọc trước khi quảng cáo

- **LinuxViolet hiện không xác thực HMAC hay Ed25519.** `qeaf-install` không
  kiểm chữ ký; `qeaf-run` khi chạy trực tiếp `.vqea` chỉ kiểm `SIGNATURE` tồn
  tại dưới dạng 64 hex và SHA-256 payload; `.qeapp` không kiểm gì. Vì vậy đừng
  nói "thiết bị đã xác thực nhà phát hành" hoặc "HMAC đã được máy kiểm".
  `PUBLISHER.SIG` chỉ được kiểm bởi SDK/IDE/công cụ host.
- Khoá riêng là tệp văn bản thuần (hex) trong thư mục người dùng, đặt quyền
  0600 nếu hệ điều hành hỗ trợ. Trên Windows, quyền này không được áp; bảo vệ
  tệp bằng tài khoản Windows.
- Chưa có thu hồi khoá, chưa có chứng chỉ, chưa có dấu thời gian. `trust remove`
  chỉ bỏ tin cậy trên máy hiện tại.
- Ed25519 viết bằng Python thuần (không thêm phụ thuộc), nên ký/kiểm mất khoảng
  0,2 giây mỗi lần. Không phải đường nóng.
