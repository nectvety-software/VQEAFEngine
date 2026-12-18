# Prompt: tạo / cập nhật thư viện Rust và đóng gói `.vqe`

Dán nguyên văn khối dưới đây khi giao việc tạo mới hoặc cập nhật một thư viện
trong VQEAFEngine. Thay `<TÊN_THƯ_VIỆN>` (ví dụ `color-picker`) và phần mô tả
nhu cầu trước khi gửi. Tài liệu đầy đủ: `docs/RUST_LIBRARIES.md`.

```text
Trong repo VQEAFEngine (D:\desktop-webapps\VQEAFEngine), hãy [TẠO MỚI | CẬP NHẬT]
thư viện `<TÊN_THƯ_VIỆN>` và đóng gói nó thành `.vqe` theo đúng cơ chế của
VQGraphies.

## Yêu cầu bắt buộc

1. Thư viện viết bằng Rust cho QEAPP native (no_std, không libc/allocator,
   không float, không thread). Nguồn đặt tại `libs/<TÊN_THƯ_VIỆN>/rust/`.
   Không viết bằng C ngoài header cầu nối.
2. Mọi thư viện mới/cập nhật phải được đóng gói lại thành `.vqe` bằng
   `sdk/tools/vqe.py pack` (hoặc `qeaf vqe pack`) → `dist/vqe/` — cùng cơ chế
   VQGraphies: nguồn nằm trong `libs/`, SDK tự dựng lại gói, không ai tự zip và
   không sửa tay file trong `dist/vqe/`.
3. Gói dùng `kind: "header"`, id `org.vqeafengine.<TÊN_THƯ_VIỆN>`, phiên bản
   `SDK_VERSION` hiện hành (0.1.0), file `vqeafengine-<TÊN_THƯ_VIỆN>-0.1.0.vqe`,
   phụ thuộc `org.vqeafengine.qeaf =0.1.0` (thêm phụ thuộc khác nếu API cần).
4. Gói phải chứa:
   - `include/qeaf_<tên>.h` — header C11 công khai (bắt buộc: `verify_package()`
     đòi gói header có ít nhất một header), API tương ứng với Rust;
   - `src/<tên>.rs` — nguồn Rust chép từ `libs/<TÊN_THƯ_VIỆN>/rust/` qua
     `extra_copy` trong `framework_specs()` của `sdk/tools/vqe.py`;
   - `docs/<TÊN>.md` — tài liệu thư viện;
   - `manifest.vqe.json`, `checksums.sha256` do `vqe.py` sinh.
   Bundle `vqeafengine-libraries-0.1.0.vqe` tự gồm thêm thành viên mới khi spec
   được đăng ký; không sửa bundle bằng tay.

## Việc cần làm

### Nếu TẠO MỚI
1. Đọc `docs/RUST_LIBRARIES.md`, `docs/VQE.md`, `libs/button-effects/rust/effects.rs`
   và `examples/button-effects-qeapp-rust/` để theo đúng mẫu.
2. Tạo `libs/<TÊN_THƯ_VIỆN>/rust/<tên>.rs`, `libs/<TÊN_THƯ_VIỆN>/docs/<TÊN>.md`,
   header `framework/application_api/qeaf_<tên>.h`, bản tài liệu `docs/<TÊN>.md`.
3. Viết API Rust: struct/trạng thái do người gọi sở hữu, dung lượng cố định
   (`MAX_*`), hàm `pub` có `///`, hằng số/ palette rõ ràng. Không dùng indexing
   có thể panic (`slice[i]`, `unwrap()`, chia có thể tràn): dùng mảng cố định +
   `get_unchecked` trong phạm vi đã chứng minh hoặc vòng lặp kiểm tra; UTF-8
   dùng `from_utf8_unchecked`. Chọn ABI thấp nhất đủ dùng (v6 vẽ/touch, v7
   now_ms/on_tick/storage, v8 OS services, v9 mạng).
4. Viết header C11 cùng API, freestanding, chỉ dùng inline helper/bảng ABI.
5. (Khuyến nghị) Tạo `examples/<TÊN_THƯ_VIỆN>-qeapp-rust/` (manifest ABI phù
   hợp, `Cargo.toml` panic=abort, sdk/rust) và chứng minh build + validate +
   simulate chạy được.
6. Thêm `spec("<tên>", ..., docs=("docs/<TÊN>.md",), extra_copy=[("src/<tên>.rs",
   ROOT / "libs" / "<TÊN_THƯ_VIỆN>" / "rust" / "<tên>.rs")])` vào
   `framework_specs()` trong `sdk/tools/vqe.py`.
7. Cập nhật tài liệu và test liên quan: bảng gói trong `docs/VQE.md`,
   `docs/README.md`, `ai/README.md`, `product/vqeafengine/test_vqe_packages.py`
   (danh sách gói, số gói, số payload), `CHANGELOG.md`.

### Nếu CẬP NHẬT
1. Sửa trực tiếp nguồn trong `libs/<TÊN_THƯ_VIỆN>/` (Rust, header C, tài liệu)
   và ví dụ `examples/<TÊN_THƯ_VIỆN>-qeapp-rust/` nếu có.
2. Cập nhật tài liệu `docs/<TÊN>.md` + `CHANGELOG.md`; nếu đổi API công khai
   thì ghi rõ trong tài liệu và cập nhật ví dụ. Đổi phá vỡ tương thích thì nêu
   rõ đề xuất tăng phiên bản (`SDK_VERSION` trong `vqe.py` áp cho mọi gói
   header/bundle).
3. Không sửa tay `dist/vqe/`; chạy lại `pack` để gói và checksum được dựng lại
   từ nguồn.

## Quy tắc phụ

- Không dùng font dạng pixel (kể cả face 8×8 của runtime) trong thư viện trừ khi
  được phép; chữ phải vẽ bằng font thật từ https://fonts.google.com/ (ví dụ
  VQGraphies + Montserrat) qua hook do người gọi truyền vào.
- Không thêm phụ thuộc ngoài, không Cargo cho module QEAPP, không sửa các gói
  khác ngoài phạm vi cần thiết.
- Giữ nguyên thay đổi đang có trong working tree của người khác; không commit /
  push nếu không được yêu cầu.

## Kiểm chứng bắt buộc (phải chạy thật, không đoán)

Từ gốc repo, dùng `.venv\Scripts\python.exe`:

    .venv\Scripts\python.exe sdk\tools\vqe.py pack
    .venv\Scripts\python.exe sdk\tools\vqe.py list   dist\vqe\vqeafengine-<TÊN_THƯ_VIỆN>-0.1.0.vqe
    .venv\Scripts\python.exe sdk\tools\vqe.py verify dist\vqe\vqeafengine-<TÊN_THƯ_VIỆN>-0.1.0.vqe
    .venv\Scripts\python.exe sdk\tools\vqe.py resolve dist\vqe\vqeafengine-<TÊN_THƯ_VIỆN>-0.1.0.vqe build\<TÊN_THƯ_VIỆN> --repo dist\vqe
    .venv\Scripts\python.exe product\vqeafengine\test_vqe_packages.py

- Xác nhận `src/<tên>.rs` trong gói trùng byte với
  `libs/<TÊN_THƯ_VIỆN>/rust/<tên>.rs`.
- Xác nhận bundle `dist\vqe\vqeafengine-libraries-0.1.0.vqe` có
  `payload/vqeafengine-<TÊN_THƯ_VIỆN>-0.1.0.vqe`.
- Nếu có ví dụ Rust: build (`--config all`, thêm `--target arm64`), `validate`,
  `simulate` và ghi lại kết quả thật.

## Báo cáo khi xong

Ghi ngắn gọn: file đã tạo/sửa; id + version + số entry + kích thước gói; kết quả
`pack` / `verify` / `resolve` / `test_vqe_packages.py` (số test pass); kết quả
build/simulate ví dụ nếu có; giới hạn hoặc việc còn lại.
```
