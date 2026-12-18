# Fonts Showcase

Ứng dụng mẫu QEAPP native (C freestanding, ABI v8, 720×1560) dùng thư viện
`vqeafengine-fonts` (`framework/application_api/qeaf_fonts.h`, gói
`org.vqeafengine.fonts`): hiển thị **15 family** Google Fonts theo trang (6 thẻ
mỗi trang), ở **cùng một logical size** chuẩn hoá theo chiều cao chữ hoa, cùng 3
weight; chạm thẻ để chọn family, chạm chip để đổi weight/size hoặc chuyển trang;
bản xem trước vẽ tiếng Việt có dấu, `₫`, mẫu chữ hình nêm cho Noto Sans
Cuneiform, fallback Roboto khi family thiếu glyph và áp **font scale ABI v8** qua
`qeaf_font_scale_percent()` + `qeaf_fonts_scaled_size()`. Family mặc định là
**Ubuntu** (`QEAF_FONTS_DEFAULT_FAMILY`).

Thư viện và giới hạn: [`docs/FONTS_LIBRARY.md`](../../docs/FONTS_LIBRARY.md).

## Bố cục

- `src/main.c` — toàn bộ UI + touch; `src/libc.c` cho `memcpy`/`memset` khi
  module không có libc.
- `manifest.json` — `org.vqeaf.fonts-showcase`, ABI v8, quyền `ui.display` +
  `input.receive`.
- `build.py`, `compiler/qecompile.py` — build theo SDK chung (`qeaf build`).

## Khởi động (splash-first)

`start()` chỉ vẽ splash rẻ (text 8×8 của ABI + thanh tiến trình) rồi trả về;
phần UI được vẽ chia lát trong `on_tick` với ngân sách 8 ms/tick và log
`first_frame_ms` / `ui_ready_ms`. Chạm trong lúc tải chỉ đổi lựa chọn; khi tải
xong UI được vẽ lại đầy đủ. Test host chạy 40 tick và kiểm khung tick 1 khác
UI cuối. Quy ước chung cho mọi app/game:
`ai/prompts/app-splash-incremental-render-prompt.md`.

## Build và chạy

```powershell
# Host simulator: build x86_64 (manifest targets the phone, so override)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fonts-showcase-qeapp-native --config all --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_SNAPSHOT = "$env:TEMP\fonts.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\fonts-showcase-qeapp-native\build\releases\fonts-showcase-x86_64.qeapp
```

Chạm thử (toạ độ canvas 720×1560):

- chọn Kanit (thẻ 3, tâm `360,562`), Bold (chip 2, tâm `560,1210`), size 64
  (chip 4, tâm `608,1270`):
  `QEAF_TEST_TOUCHES=360,562,1;360,562,0;560,1210,1;560,1210,0;608,1270,1;608,1270,0`.
- chuyển trang (chip phải, tâm `597,906`) rồi chọn Montserrat (thẻ đầu trang 2,
  tâm `360,189`): `597,906,1;597,906,0;360,189,1;360,189,0`.
- chọn Bitcount Single (thẻ 5, tâm `360,814`): bản xem trước hiện số glyph
  thiếu trong mẫu và phần được vẽ bằng fallback Roboto.

Snapshot là PPM P6 720×1560 (RGB). Test `tests/test_project.py` build cả gói
release/debug, kiểm nguồn dùng đúng API font, rồi chạy host headless và so hash
ảnh: 6 family đầu cho 6 ảnh khác nhau, chọn lại Ubuntu trùng ảnh gốc, chuyển
trang đổi ảnh, Montserrat và Cuneiform khác nhau, đổi weight/size đổi ảnh.

## Cài lên thiết bị arm64

Ảnh lỗi `ARCH_UNSUPPORTED` ("Ứng dụng chỉ hỗ trợ kiến trúc x86_64; thiết bị này
cần arm64") không phải lỗi chữ ký hay quyền: gói đang cài là bản build cho
**x86_64** trong khi điện thoại LinuxViolet (Redmi Note 7 Pro) là **arm64**
(aarch64). `manifest.json` của project nay trỏ thẳng thiết bị:

```json
"architecture": ["arm64"],
"entry": "native/arm64/app.qen"
```

Gói x86_64 chỉ dành cho host/simulator trên Windows. Nếu cài nhầm nó lên máy
arm64, loader từ chối trước khi cài (ứng dụng đã cài trước đó không bị thay đổi).
Build đúng cho từng đích:

```powershell
# Gói cho điện thoại arm64 (mặc định theo manifest, không cần --target)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fonts-showcase-qeapp-native --config release
# -> examples\fonts-showcase-qeapp-native\build\releases\fonts-showcase.qeapp

# Gói cho simulator / qeaf-run-host trên desktop x86_64
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fonts-showcase-qeapp-native --config release --target x86_64
# -> ...\build\releases\fonts-showcase-x86_64.qeapp
```

Chép `fonts-showcase.qeapp` sang điện thoại rồi cài. Lưu ý IDE:
nút **Run** build `x86_64` cho `qeaf-sim` trên desktop; muốn cài lên máy phải
chọn target **arm64** khi build (hoặc dùng lệnh CLI ở trên). Nếu vẫn báo
`ARCH_UNSUPPORTED`, kiểm tra manifest bên trong chính file gói:

```powershell
.\.venv\Scripts\python.exe -c "import zipfile,json; z=zipfile.ZipFile(r'fonts-showcase.qeapp'); m=json.loads(z.read('manifest.json')); print(m['architecture'], m['entry'])"
# phải in: ['arm64'] native/arm64/app.qen
```

Prompt sửa triệt để quy trình build hai đích này: `ai/prompts/fonts-showcase-arm64-install-prompt.md`.
