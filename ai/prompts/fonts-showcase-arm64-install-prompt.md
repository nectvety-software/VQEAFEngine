# Prompt: sửa để Fonts Showcase cài được trên điện thoại arm64

## Bối cảnh

- Repo: `D:\desktop-webapps\VQEAFEngine`.
- App: `examples/fonts-showcase-qeapp-native` (QEAPP native C freestanding,
  ABI v8, canvas 720×1560).
- Thiết bị đích: điện thoại LinuxViolet (Redmi Note 7 Pro) — **arm64/aarch64**.
- Máy dev: Windows x86_64, chạy `qeaf-run-host.exe` / `qeaf-sim.exe`.
- Triệu chứng (ảnh chụp màn hình cài đặt):
  `fonts-showcase_gyxoda.qeapp`, `Không thể cài đặt`,
  `Mã lỗi: ARCH_UNSUPPORTED`,
  "Ứng dụng chỉ hỗ trợ kiến trúc x86_64; thiết bị này cần arm64".
  App đã cài trước đó (nếu có) không bị thay đổi.

## Nguyên nhân (đã xác minh)

`manifest.json` của project khai báo:

```json
"architecture": ["x86_64"],
"entry": "native/x86_64/app.qen"
```

Gói được build cho host Windows x86_64, còn điện thoại là arm64. Loader trên
thiết bị kiểm tra kiến trúc của module `.qen` trước khi cài nên từ chối gói.
Đây không phải lỗi chữ ký, quyền hay nội dung app.

Đã xác minh cách sửa: build bằng `--target arm64` thành công, gói thu được có
manifest `["arm64"]`, entry `native/arm64/app.qen`, và `qeaf validate` báo
`QEAPP package valid`.

## Quy tắc chọn đích build

| Chạy ở đâu | Target | Gói |
|---|---|---|
| Host Windows (`qeaf-run-host.exe`, `qeaf-sim`) | `x86_64` | `fonts-showcase.qeapp` |
| Điện thoại LinuxViolet (arm64/aarch64) | `arm64` | `fonts-showcase-arm64.qeapp` |

- Không cài gói `x86_64` lên điện thoại `arm64` (lỗi `ARCH_UNSUPPORTED`).
- Không chạy gói `arm64` trên simulator/host `x86_64`.
- Kiểm tra manifest **bên trong** gói, không đoán theo tên file.

## Mục tiêu

1. Project tạo ra đúng gói cho từng đích: **arm64 cho điện thoại**, x86_64 cho
   simulator/host.
2. Không thể vô tình đem gói x86_64 cài lên máy arm64 mà không có cảnh báo.
3. Test khẳng định kiến trúc nằm trong manifest **của gói**, không chỉ trong
   manifest nguồn.
4. README mô tả lỗi `ARCH_UNSUPPORTED`, nguyên nhân và lệnh build đúng.

## Việc phải làm

1. **`build.py`**: thêm `--target {arm64,x86_64}` (giữ `--config`, `--sdk`,
   `--project`). Chuyển tiếp `--target` xuống `main()` của SDK compiler
   (`--target` đã có trong `qeaf build`). In ra đường dẫn gói và kiến trúc.
   Không sửa `manifest.json` nguồn; SDK ghi manifest đã đổi vào trong gói.
2. **Chọn một chính sách và ghi rõ trong README**:
   - khuyến nghị: giữ manifest nguồn `x86_64` cho workflow host-first, nhưng
     `build.py` mặc định in cảnh báo nếu target không được chỉ định; hoặc
   - đổi manifest nguồn sang `arm64` + `native/arm64/app.qen` (sự thật của thiết
     bị) và mọi test host phải build `--target x86_64` trước khi chạy
     `qeaf-run-host.exe`.
   Không được để hai nguồn sự thật mâu thuẫn nhau.
3. **`tests/test_project.py`**: thêm test build cả hai đích và mở zip kiểm:
   - manifest trong gói có `architecture` đúng target;
   - `entry` đúng `native/<arch>/app.qen`;
   - `qen.validate_module(module, arch)` pass;
   - gói arm64 không chứa module x86_64 và ngược lại;
   - host test (snapshot headless) vẫn chạy với gói x86_64 và hash ảnh không đổi.
4. **`README.md`**: mục "Cài lên thiết bị arm64" với lệnh:
   ```powershell
   .\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fonts-showcase-qeapp-native --config release --target arm64
   .\.venv\Scripts\python.exe sdk\cli\qeaf.py validate examples\fonts-showcase-qeapp-native\build\releases\fonts-showcase-arm64.qeapp
   ```
   và cách kiểm manifest trong gói:
   ```powershell
   .\.venv\Scripts\python.exe -c "import zipfile,json; z=zipfile.ZipFile(r'...\fonts-showcase-arm64.qeapp'); m=json.loads(z.read('manifest.json')); print(m['architecture'], m['entry'])"
   ```
   Ghi rõ IDE: nút **Run** build x86_64 cho `qeaf-sim`; cài lên máy phải chọn
   target arm64 khi build.
5. **`native/x86_64/app.qen`**: chỉ dùng cho host. Không đóng gói nó cho thiết
   bị; nếu cần bản arm64 prebuilt thì build lại và đặt đúng `native/arm64/`.
6. **Kiểm chứng cuối** (dán log vào kết quả):
   - `build --target arm64` → `fonts-showcase-arm64.qeapp`;
   - `build --target x86_64` → `fonts-showcase.qeapp`;
   - `qeaf validate` cả hai;
   - `python examples\fonts-showcase-qeapp-native\tests\test_project.py` pass;
   - nếu có thiết bị: cài `fonts-showcase-arm64.qeapp` và chụp màn hình app chạy.

## Ràng buộc

- Không đổi UI, font, bố cục hay logic touch; snapshot host phải giữ nguyên.
- Giữ ABI v8 và quyền `ui.display` + `input.receive`.
- Dùng SDK chung (`sdk/cli/qeaf.py`), không hardcode đường dẫn tuyệt đối.
- Không sửa `qeaf_game*.h` hay engine; đây là vấn đề đóng gói/kiến trúc.
- Không dùng MRE/VXP; không commit hay đụng khoá ký.
- Nếu thiếu thiết bị, ghi rõ "chưa cài thử trên máy thật" thay vì tuyên bố đã chạy.

## Định nghĩa hoàn thành

- Có ít nhất một lệnh build rõ ràng tạo gói cài được cho điện thoại arm64.
- Test bắt được lỗi nếu ai đó đóng gói module x86_64 cho thiết bị arm64.
- README giải thích `ARCH_UNSUPPORTED` và cách khắc phục.
