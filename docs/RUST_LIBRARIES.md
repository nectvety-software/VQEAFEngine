# Thư viện Rust và đóng gói `.vqe`

Mọi thư viện **mới hoặc được cập nhật** trong VQEAFEngine đều:

1. **viết bằng Rust** (`no_std`, chạy trong QEAPP native, ABI v6–v9) — nguồn đặt
   tại `libs/<tên>/rust/`; và
2. **được đóng gói thành `.vqe`** theo đúng cơ chế của VQGraphies: SDK tự dựng
   lại gói từ cây nguồn trong `libs/` bằng `sdk/tools/vqe.py pack` (hoặc
   `qeaf vqe pack`) → `dist/vqe/vqeafengine-<tên>-<phiên bản>.vqe`, và tự nhét
   vào bundle `dist/vqe/vqeafengine-libraries-<phiên bản>.vqe`.

Không ai tự tay zip `.vqe` và không sửa file trong `dist/vqe/` (thư mục này
được sinh lại toàn bộ mỗi lần `pack`, và bị gitignore).

Ví dụ mẫu đang có trong kho: `libs/button-effects` →
`dist/vqe/vqeafengine-button-effects-0.1.0.vqe` và `libs/popup-notify` →
`dist/vqe/vqeafengine-popup-notify-0.1.0.vqe` (kèm ví dụ
`examples/popup-notify-qeapp-rust/` dùng Roboto nhúng từ Google Fonts qua
`TextHook`).

> Đọc kèm: [`VQE.md`](VQE.md) (định dạng VQE format 1, lệnh
> `pack/list/verify/extract/resolve`), [`VQGRAPHIES.md`](VQGRAPHIES.md) (cơ chế
> nguồn `libs/vqgraphies` → `.vqe`), [`BUTTON_EFFECTS.md`](BUTTON_EFFECTS.md)
> (thư viện Rust hoàn chỉnh đầu tiên).
> Prompt giao việc: [`ai/prompts/rust-library-vqe-prompt.md`](../ai/prompts/rust-library-vqe-prompt.md).

## 1. Cấu trúc nguồn

```text
libs/<tên>/
  rust/<tên>.rs              bắt buộc — nguồn Rust chính (có thể thêm file .rs phụ)
  docs/<TÊN>.md              khuyến nghị — tài liệu thư viện, được đưa vào gói
framework/application_api/
  qeaf_<tên>.h               bắt buộc khi đóng gói kind "header" — API C11 song song
docs/
  <TÊN>.md                   bản tài liệu hiển thị trong docs/ (có thể trỏ
                             doc_sources về libs/<tên>/docs/<TÊN>.md)
examples/
  <tên>-qeapp-rust/          ví dụ QEAPP Rust dùng thư viện (khuyến nghị)
```

Với `libs/button-effects` hiện tại:

| Thành phần | Đường dẫn |
| --- | --- |
| Rust | `libs/button-effects/rust/effects.rs` → `src/effects.rs` trong gói |
| Tài liệu | `docs/BUTTON_EFFECTS.md` |
| Header C | `framework/application_api/qeaf_button_effects.h` → `include/qeaf_button_effects.h` |
| Ví dụ | `examples/button-effects-qeapp-rust/` |
| Gói | `dist/vqe/vqeafengine-button-effects-0.1.0.vqe` |

## 2. Gói `.vqe` sinh ra

Gói Rust dùng `kind: "header"` của VQE format 1 (phần mở rộng của repo):

```text
manifest.vqe.json      format=vqe, format_version=1, kind=header
checksums.sha256       SHA-256 mọi entry còn lại
include/qeaf_<tên>.h   header C11 công khai (bản cầu nối / mirror của API Rust)
src/<tên>.rs           nguồn Rust từ libs/<tên>/rust/ (kèm file .rs phụ nếu có)
docs/<TÊN>.md          tài liệu
```

- `id`: `org.vqeafengine.<tên>`; `version`: `SDK_VERSION` (hiện `0.1.0`, hằng
  trong `sdk/tools/vqe.py`);
- `file`: `vqeafengine-<tên>-<SDK_VERSION>.vqe`;
- `target: "any"`, `architecture: ["x86_64", "arm64"]`;
- `dependencies`: các gói header mà API dựa vào, thường là
  `org.vqeafengine.qeaf =<SDK_VERSION>` (bảng gọi ABI v1..v9 + helper inline);
- `components`: mỗi mục là `(name, symbol, header, summary)` — `symbol` là hàm
  hoặc tiền tố (`qeaf_<prefix>_*`) có thật trong header C và được ghi trong tài
  liệu Rust;
- `libs: []` (gói header không mang archive tĩnh). Rust được biên dịch cùng dự
  án QEAPP tiêu thụ, không có `.a` dựng sẵn;
- `docs`: các file tài liệu trong gói.

Bundle `vqeafengine-libraries-<SDK_VERSION>.vqe` tự gom **mọi** spec trong
`framework_specs()` thành `payload/<file>.vqe`; thêm spec là bundle tự có thêm
thành viên, không phải sửa tay.

## 3. Đăng ký đóng gói trong `sdk/tools/vqe.py`

Thêm một `spec(...)` vào `framework_specs()` (khoảng dòng 405–620):

```python
spec(
    "<tên>",                                    # key → id org.vqeafengine.<tên>
    "QEAF <Tên>",                               # name
    "Mô tả một dòng về thư viện.",              # description
    ["qeaf_<tên>.h"],                           # headers (lấy từ framework/application_api/)
    [
        ("<feature>", "qeaf_<prefix>_*", "include/qeaf_<tên>.h",
         "Mô tả ngắn thành phần"),
    ],
    deps=("org.vqeafengine.qeaf",),
    docs=("docs/<TÊN>.md",),
    extra_copy=[
        ("src/<tên>.rs", ROOT / "libs" / "<tên>" / "rust" / "<tên>.rs"),
    ],
),
```

Ghi chú:

- `extra_copy` nhận `(đường_dẫn_trong_gói, đường_dẫn_nguồn)`. Nhờ nó nguồn
  Rust trong `libs/<tên>/rust/` vào gói ở `src/` — đúng cơ chế VQGraphies:
  nguồn nằm ở `libs/`, `.vqe` luôn được dựng lại từ nguồn đó.
- Header lấy từ thư mục khác `framework/application_api/`: truyền
  `src_dir=ROOT / "libs" / "<tên>" / "include"`.
- Tài liệu nằm ở `libs/<tên>/docs/` thay vì `docs/`: thêm
  `doc_sources={"docs/<TÊN>.md": "libs/<tên>/docs/<TÊN>.md"}`.
- Nhiều file Rust: thêm từng cặp `("src/<file>.rs", ...)` vào `extra_copy`.
- `verify_package()` bắt buộc gói `kind: "header"` có ít nhất một header, nên
  mỗi thư viện đóng gói dạng này phải có header C11 công khai (như
  `qeaf_button_effects.h`). Đây là lý do có bản C song song bên cạnh Rust.
- Khi thêm spec mới, cập nhật thêm: bảng gói trong `docs/VQE.md`, mục lục
  `docs/README.md`, `product/vqeafengine/test_vqe_packages.py` (danh sách gói và
  số file/số payload) và `CHANGELOG.md`.

## 4. Quy tắc viết thư viện bằng Rust (QEAPP native)

Thư viện được chép vào dự án QEAPP Rust (`mod <tên>;`) và biên dịch bởi
`rustc --emit=obj` + `qenlink` — **không Cargo**, không ELF:

- `no_std`, không `std`, không libc, không allocator, không float, không
  thread. Tất cả trạng thái do người gọi sở hữu (struct truyền con trỏ), dung
  lượng cố định (`MAX_*`), không global mutable.
- **Không để đường panic nào sống sót**: không `slice[i]` có thể vượt biên
  (sinh `panic_bounds_check`), không `unwrap()`, không chia có thể tràn. Mảng cố
  định truy cập bằng `get_unchecked` trong phạm vi đã chứng minh (xem
  `ButtonFx::push_drop`, `tick` trong `effects.rs`) hoặc vòng lặp có kiểm tra.
  Chuỗi UTF-8 dùng `core::str::from_utf8_unchecked` (không dùng `from_utf8`).
- Bảng gọi: `crate::qeapp_sdk::api::{ApiV6, ApiV7, ...}` (hoặc alias
  `ApiV7` trong `effects.rs`); chọn ABI **thấp nhất** đủ dùng — v6 vẽ/touch, v7
  thêm `now_ms`/`on_tick`/storage, v8 OS services, v9 mạng. `type Api` phải khớp
  `abi_version` của app tiêu thụ.
- Canvas RGB565 **không có alpha**: mọi lớp mờ là phép blend số nguyên giữa màu
  nền và màu nội dung (`pub fn blend`); vẽ ring bằng đĩa ngoài trừ đĩa trong.
- API công khai (`pub`) phải tự tài liệu hoá (`///`), có hằng số trạng thái,
  không phụ thuộc widget tree; bảng màu/hằng số đặt trong module riêng
  (`palette`).
- **Font**: không nhúng font dạng pixel (kể cả face 8×8 của runtime) vào thư
  viện. Nếu cần chữ, để người gọi truyền hook vẽ (`qeaf_bx_text_t` /
  closure) để app dùng font thật từ Google Fonts (ví dụ VQGraphies +
  Montserrat hoặc bộ glyph nhúng của app). Mặc định chỉ được coi là fallback
  của runtime, ghi rõ trong tài liệu.
- Tài liệu gói (`docs/<TÊN>.md`) ghi: mô tả hiệu ứng/API, phụ thuộc, ví dụ C
  (`include/qeaf_<tên>.h`) và Rust (`src/<tên>.rs`), ghi chú thiết kế, lệnh đóng
  gói/verify/resolve.
- Ví dụ Rust trong `examples/<tên>-qeapp-rust/` (manifest ABI phù hợp, `Cargo.toml`
  `panic = "abort"`, `sdk/rust` để build thử) là nơi chứng minh thư viện biên
  dịch và chạy thật; `vqe.py pack` chỉ kiểm gói header + probe C, **không** biên
  dịch Rust.

## 5. Quy trình tạo thư viện mới

1. Tạo `libs/<tên>/rust/<tên>.rs`, `libs/<tên>/docs/<TÊN>.md`, header C
   `framework/application_api/qeaf_<tên>.h`, bản tài liệu `docs/<TÊN>.md`.
2. Viết thư viện Rust theo quy tắc mục 4; viết header C tương ứng cùng API.
3. (Khuyến nghị) Tạo `examples/<tên>-qeapp-rust/` để build/chạy thử bằng
   `qeaf.py build` + `qeaf.py simulate`, chứng minh Rust link được (không kéo
   theo panic symbol).
4. Thêm `spec(...)` vào `framework_specs()` trong `sdk/tools/vqe.py` (mục 3).
5. Cập nhật tài liệu: `docs/VQE.md`, `docs/README.md`, `ai/README.md`,
   `product/vqeafengine/test_vqe_packages.py`, `CHANGELOG.md`.
6. Chạy kiểm chứng (mục 7). Chỉ coi là xong khi `pack`, `verify`, `resolve`,
   `test_vqe_packages.py` xanh và file `src/<tên>.rs` trong gói khớp byte với
   nguồn.

## 6. Quy trình cập nhật thư viện

1. Sửa nguồn trong `libs/<tên>/` (Rust, header C, tài liệu) và ví dụ liên quan.
2. Nếu đổi API công khai: cập nhật tài liệu + ví dụ + `CHANGELOG.md`. Đổi phá vỡ
   tương thích thì tăng phiên bản (hiện các gói header dùng chung `SDK_VERSION`
   trong `vqe.py`; đổi nó sẽ đổi tên mọi gói header và bundle).
3. **Không** sửa tay `dist/vqe/`. Chạy lại `pack` — nguồn `libs/` được chép lại
   vào gói, checksum và `SHA256SUMS.txt` được tính lại.
4. Chạy lại toàn bộ kiểm chứng mục 7. Gói cũ được xoá và dựng lại; nếu có ai
   tiêu thụ bằng `resolve` thì resolve lại cây mới.

## 7. Lệnh và kiểm chứng

Từ gốc repo `D:\desktop-webapps\VQEAFEngine`:

```powershell
$PY = ".venv\Scripts\python.exe"

# Dựng toàn bộ .vqe (VQGraphies layers + header/Rust specs + bundle)
& $PY sdk\tools\vqe.py pack
# tương đương: & $PY sdk\cli\qeaf.py vqe pack

# Xem / kiểm một gói
& $PY sdk\tools\vqe.py list   dist\vqe\vqeafengine-<tên>-0.1.0.vqe
& $PY sdk\tools\vqe.py verify dist\vqe\vqeafengine-<tên>-0.1.0.vqe

# Giải nén kèm phụ thuộc thành cây tiêu thụ
& $PY sdk\tools\vqe.py resolve dist\vqe\vqeafengine-<tên>-0.1.0.vqe build\<tên> --repo dist\vqe

# Bộ test gói .vqe (16 gói, bundle, consumer probe)
& $PY product\vqeafengine\test_vqe_packages.py
```

`pack` thành công in `vqe: packed 16 packages into ...` (hoặc số mới khi thêm
gói) và tự chạy `verify` từng gói lẫn `verify_consumers` (biên dịch probe C
bằng zig cho mọi gói). Với gói Rust, kiểm thêm:

```powershell
# File Rust trong gói phải giống hệt nguồn
& $PY -c "import zipfile,pathlib; z=zipfile.ZipFile(r'dist\vqe\vqeafengine-<tên>-0.1.0.vqe'); assert z.read('src/<tên>.rs')==pathlib.Path(r'libs\<tên>\rust\<tên>.rs').read_bytes(); print('rust ok')"
```

Và nếu có ví dụ Rust: `qeaf.py build examples\<tên>-qeapp-rust --config all`
(cùng `--target arm64`), `qeaf.py validate`, `qeaf.py simulate ...`.

Tiêu chí PASS:

- [ ] `vqe.py pack` không lỗi, gói của thư viện có trong `dist/vqe/` và bundle.
- [ ] `verify` OK cho gói lẻ và bundle.
- [ ] `resolve ... --repo dist/vqe` sinh `src/<tên>.rs`, header, tài liệu.
- [ ] `src/<tên>.rs` trong gói trùng byte nguồn `libs/<tên>/rust/<tên>.rs`.
- [ ] `test_vqe_packages.py` xanh; tài liệu (`docs/VQE.md`, `docs/README.md`,
      `CHANGELOG.md`) đã cập nhật.
- [ ] Nếu có ví dụ Rust: build + validate + simulate xanh.

## 8. Lỗi thường gặp

| Triệu chứng | Nguyên nhân / cách sửa |
| --- | --- |
| `package <tên>: missing .../rust/<tên>.rs` | Sai đường dẫn trong `extra_copy` hoặc chưa tạo file nguồn |
| `a header package needs at least one header` | Thiếu header C trong `headers`/`copy` |
| `manifest header refers to missing entry` | Component trỏ tới `include/...` không có trong `copy` |
| `checksum mismatch` | Gói bị sửa tay — xoá và chạy lại `pack` |
| `test_vqe_packages.py` báo lệch số gói/payload | Chưa cập nhật test + `docs/VQE.md` sau khi thêm spec |
| Rust link fail `panic_bounds_check` | Có indexing/`unwrap` — chuyển sang `get_unchecked`/vòng lặp |
| Rust link fail `from_utf8` | Đổi sang `from_utf8_unchecked` |
| Chữ trong app bị lỗi font | Thư viện không được nhúng font pixel; truyền hook để app vẽ font Google Fonts |
