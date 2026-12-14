# Kế hoạch sửa lỗi `.vqea` có `asset_library` / `fonts` trên LinuxViolet

Trạng thái: **đã thực hiện giai đoạn 0–2**; rootfs/initramfs và boot image mới
đã build, binary arm64 mới đã chạy thử trên violet. Chưa flash boot image mới
và chưa thay binary hệ thống vĩnh viễn.
Ngày lập: 14/12/2026.
Liên quan: [OS_ALIGNMENT.md](OS_ALIGNMENT.md), [VQEA_FORMAT.md](VQEA_FORMAT.md).

## 1. Lỗi và phạm vi

`.vqea` do `sdk/cli/vqea.py` tạo chạy trực tiếp bằng:

```sh
qeaf-run /tmp/app.vqea
```

có thể bị từ chối:

```text
qeaf-run: .vqea rejected: payload size does not match manifest
```

trong khi `qeaf-install /tmp/app.vqea` vẫn cài đúng.

Nguyên nhân nằm ở `tools/qeaf/src/qeaf-run.c`, hàm `verify_vqea()`:

```c
const char *size_field = json_value(json, "size");
const char *sha_field  = json_value(json, "sha256");
```

`json_value()` lấy **khóa đầu tiên xuất hiện trong toàn bộ file**, không phân
biệt cấp JSON. Manifest của SDK được ghi bằng `json.dumps(..., sort_keys=True)`
nên thứ tự khóa là:

```text
asset_library.size              <- bị lấy trước
fonts[].size / fonts[].sha256   <- cũng có thể bị lấy trước
package.size / package.sha256   <- giá trị đúng của payload
```

Vì vậy:

- `.vqea` có `asset_library` khác rỗng → lấy `asset_library.size`;
- `.vqea` có font → có thể lấy `fonts[].size`/`sha256`;
- ngay cả `asset_library` rỗng (`size: 0`) cũng đủ làm sai, vì khóa `size`
  của nó đứng trước `package`.

Đây là lỗi **parser của OS**, không phải payload hay chữ ký. `qeaf-install`
không đọc `manifest.vqea.json` nên không bị ảnh hưởng.

## 2. Mục tiêu

1. Một `.vqea` hợp lệ do SDK tạo phải chạy được bằng cả:
   - `qeaf-run /tmp/app.vqea` (đường chạy trực tiếp);
   - `qeaf-install /tmp/app.vqea` rồi `qeaf-run /opt/apps/<id>`.
2. Không đổi:
   - `.vqea` format version 1;
   - `.qeapp` format version 2 / ABI v6;
   - thứ tự manifest `json.dumps(sort_keys=True)` và golden signature;
   - ý nghĩa HMAC/`SIGNATURE`.
3. Tương thích ngược với `.vqea` cũ không có `asset_library`/`fonts`.
4. Từ chối đúng các trường hợp hỏng: `package.path` sai, `size` sai, `sha256`
   sai, thiếu `package`, payload không tồn tại.

## 3. Phương án

| Phương án | Đánh giá |
|---|---|
| **A. Sửa parser `qeaf-run.c`** (khuyến nghị) | Sửa đúng gốc, không đổi format/chữ ký/golden; chỉ ảnh hưởng runtime OS |
| B. Đổi thứ tự manifest SDK để `package` đứng trước | Phá `sort_keys=True`, golden test `crates/qeaf-vqea`, chữ ký và các consumer; vẫn mong manh |
| C. Thêm `payload_size`/`payload_sha256` ở top-level | Mở rộng format không cần thiết, sinh hai nguồn sự thật |
| D. Bump `.vqea` format version | Không cần; format v1 đủ để parse đúng |

**Quyết định:** chọn A. SDK giữ nguyên manifest; OS đọc đúng object `package`.

## 4. Kế hoạch theo giai đoạn

### Giai đoạn 0 — Khoá lỗi bằng test (0,5 ngày)

**OS (`D:\os-system\LinuxViolet`)**

- Mở rộng `tools/qeaf/make_test_packages.py` / `test-host.sh` để tạo fixture
  `.vqea` có:
  - `fonts` khác rỗng;
  - `asset_library` khác rỗng (hoặc `size: 0` cũng đủ);
  - `package.size`/`package.sha256` đúng payload.
- Thêm case chạy trực tiếp `qeaf-run-host test/*.vqea`; hiện tại phải tái hiện
  đúng lỗi `payload size does not match manifest`.
- Ghi lại fixture này làm regression test; không sửa parser trước khi test đỏ.

**VQEAFEngine**

- Thêm test trong `product/vqeafengine/test_vqea.py`:
  - build `.vqea` với `--library-dir` + `--font`;
  - đọc `manifest.vqea.json`;
  - assert `package.size == len(payload)` và `package.sha256` đúng;
  - assert manifest vẫn `sort_keys=True` (byte-identical golden).
- Không thêm test nào phụ thuộc thứ tự “first size”; lỗi thuộc OS.

### Giai đoạn 1 — Sửa `qeaf-run.c` (1 ngày)

**File:** `tools/qeaf/src/qeaf-run.c`

1. Thêm helper đọc giá trị trong **một object cụ thể**, ví dụ:
   - `json_object(json, "package", &start, &end)`;
   - `json_value_in(json, start, end, "size")`;
   - `json_value_in(json, start, end, "sha256")`.
2. `verify_vqea()` đổi sang:
   - tìm object `"package"`;
   - đọc `package.size`, `package.sha256`;
   - kiểm `package.path` (nếu có) khớp `entry`/payload;
   - fallback top-level `size`/`sha256` chỉ khi không có object `package`
     (tương thích bundle cũ), nhưng fallback phải tìm ở **cấp 1**, không quét
     `fonts`/`asset_library`.
3. Giữ nguyên:
   - kiểm `format`, `format_version`, `entry`;
   - kiểm payload tồn tại, kích thước, SHA-256;
   - kiểm `SIGNATURE` là 64 hex (không kiểm HMAC).
4. Không thêm dependency JSON; parser nhỏ, có xử lý chuỗi/escape/ngoặc.

**Test OS**

- `bash tools/qeaf/build.sh` → `qeaf-run` arm64.
- `bash tools/qeaf/test-host.sh` → host build + `.qeapp`/`.vqea`/`.vqea-run`.
- Thêm case âm:
  - `package.size` sai → reject;
  - `package.sha256` sai → reject;
  - `package.path` khác `entry` → reject;
  - thiếu `package` nhưng có top-level size/sha → vẫn chạy (legacy);
  - `asset_library`/`fonts` đứng trước `package` → vẫn chạy.

### Giai đoạn 2 — Đối chiếu SDK, không đổi format (0,5 ngày)

**File:** `sdk/cli/vqea.py`, `product/vqeafengine/test_vqea.py`

- Giữ `json.dumps(..., sort_keys=True)`; không đổi thứ tự khóa.
- Xác nhận `package` luôn có:
  - `path`;
  - `name`;
  - `size` = độ dài payload;
  - `sha256` = SHA-256 payload.
- Thêm test build `.vqea` với:
  - không asset/font (baseline);
  - font;
  - `asset_library` khác rỗng;
  - cả hai.
- Test chỉ kiểm tính đúng của manifest; test chạy trực tiếp nằm ở OS.

### Giai đoạn 3 — Thiết bị và tài liệu (1 ngày)

1. Build `qeaf-run` mới, đưa lên violet (image hoặc thay binary).
2. Ma trận chạy trên máy:
   - `.vqea` chỉ payload;
   - `.vqea` + font;
   - `.vqea` + asset_library;
   - `.vqea` + cả hai;
   - `.vqea` cũ (trước thay đổi) vẫn chạy;
   - payload bị sửa 1 byte → reject;
   - `package.size`/`sha256` sai → reject;
   - cài bằng `qeaf-install` rồi chạy `/opt/apps/<id>`.
3. Cập nhật tài liệu:
   - `docs/OS_ALIGNMENT.md` — bỏ cảnh báo parser, ghi commit OS tối thiểu;
   - `docs/VQEA_FORMAT.md` — bỏ “Lỗi parser hiện tại”, ghi `package` là nguồn
     sự thật;
   - `README.md`, `docs/README.md` — bỏ caveat direct-run;
   - `docs/ARM64.md` — nếu cần, ghi phiên bản runtime đã sửa;
   - `.agents/skills/qeafengine-agent` + `ai/skills/...` — cập nhật rule.
4. Nếu SDK không đổi hành vi, không cần rebuild MSI chỉ vì fix OS; nhưng nếu
   muốn tài liệu trong MSI mới, chạy `build_release.ps1`.

### Giai đoạn 4 — Hồi quy và phát hành (0,5 ngày)

- OS: `tools/qeaf/test-host.sh`, ASAN host, `make_test_packages.py`.
- VQEAFEngine: `run_windows.bat test`, `test_vqea`, `test_sdk`.
- Thiết bị: log cài/chạy, `start() = 0`.
- `ai/agents/check-repo-identity.ps1` trước khi commit/push.
- Ghi rõ trong release note: “`.vqea` direct-run cần `qeaf-run` commit/version X
  trở lên; bản cũ chỉ dùng `qeaf-install`”.

## 5. Tiêu chí hoàn thành

- [ ] `qeaf-run /tmp/x.vqea` với `fonts` + `asset_library` không còn
      `payload size does not match manifest`; app `start() = 0` hoặc chạy đúng
      vòng đời.
- [ ] `qeaf-install /tmp/x.vqea` + `qeaf-run /opt/apps/<id>` vẫn chạy.
- [ ] `.vqea` cũ không có `package` vẫn chạy qua fallback legacy.
- [ ] `package.size`, `package.sha256`, `package.path` sai đều bị từ chối.
- [ ] Manifest SDK vẫn byte-identical với `json.dumps(sort_keys=True)`.
- [ ] `crates/qeaf-vqea` golden test vẫn pass; không đổi format/ABI.
- [ ] Docs không còn câu “direct run có thể fail do parser”.
- [ ] Test OS + VQEAFEngine + thiết bị đều xanh.

## 6. Rủi ro và giảm thiểu

| Rủi ro | Giảm thiểu |
|---|---|
| Parser JSON tự viết đọc sai chuỗi có `{`/`}`/escape | Chỉ tìm object `package` ở cấp 1; test manifest có chuỗi đặc biệt; không dùng regex đơn giản |
| OS cũ chưa cập nhật vẫn fail direct run | Giữ `qeaf-install` là đường cài chính; docs ghi minimum version; phát hành OS trước/ cùng lúc |
| Đổi manifest SDK làm lệch golden/signature | Không đổi thứ tự/khóa; chỉ sửa OS |
| Fallback legacy vô tình lấy `fonts.size` | Fallback chỉ tìm `size`/`sha256` ở cấp 1, không quét object con |
| Thiết bị flash lỗi | Test host trước; giữ image cũ để rollback; kiểm `qeaf-run --version`/commit sau flash |

## 7. Thứ tự thực hiện đề xuất

1. OS: fixture đỏ (fonts + asset_library) → sửa `verify_vqea` → test host xanh.
2. OS: build `qeaf-run` arm64, thử trên violet với `.vqea` của SDK.
3. VQEAFEngine: thêm test manifest đúng; cập nhật docs/bỏ caveat.
4. Chạy full suite + identity; phát hành OS/SDK theo cùng release note.

Ước lượng: **2,5–3 ngày** cho một kỹ sư đã quen hai repo, chưa tính thời gian
flash/rollback thiết bị.

## 8. Kết quả thực hiện 14/12/2026

Đã làm:

- `tools/qeaf/src/qeaf-run.c`: thêm parser theo object (`json_child_object`,
  `json_value_in`, `json_string_in`); `verify_vqea()` đọc
  `package.size`/`package.sha256`, kiểm `package.path`, fallback legacy ở cấp 1.
- `tools/qeaf/make_test_packages.py`: thêm `build_vqea_decorated` với font +
  `asset_library`; fixture `test/hello-host-decorated.vqea`.
- `tools/qeaf/test-host.sh`: chạy fixture decorated, legacy, và các case
  `bad-size` / `bad-sha` / `bad-path` phải bị từ chối.
- `tools/qeaf/README.md`: ghi parser đọc `package` object.
- VQEAFEngine docs: bỏ caveat “parser lấy size đầu tiên”; ghi bản `qeaf-run`
  cũ vẫn cần build/flash lại.

Đã kiểm:

- OS host test: `.qeapp`, `.vqea`, `.vqea` decorated, legacy và `.vqea-run`
  đều `start() = 0`; ba case hỏng bị reject đúng thông báo.
- Arm64: build `qeaf-run` mới, chạy `/tmp/qeaf-run-parser` trên violet với
  `.vqea` SDK có font + `asset_library` → `start() = 0`.
- `qeaf-install` cùng `.vqea` → cài và chạy bình thường.

Còn lại trước khi phát hành:

- [x] Build rootfs/initramfs mới với `qeaf-run` đã sửa.
- [x] Build boot image mới: `D:\os-system\LinuxViolet\out\boot-novalinux.sdkfix.img`
      (`sha256 c9acd560a410b5e896c6a16673f5df3a8d9d85514cd7022ba1480a043f04c219`,
      44.810.240 byte), dựng từ rootfs đầy đủ với `qeaf-run` 77876939.
- [ ] Flash boot image mới lên violet (chưa thực hiện; runtime 77876939 đã được
      kiểm bằng binary trên máy).
- [ ] Nếu muốn tài liệu mới trong MSI, rebuild `product\vqeafengine\build_release.ps1`.
- [ ] Commit/push theo quy trình identity gate của từng repo (chưa thực hiện).
