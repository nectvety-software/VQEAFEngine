# Prompt: tích hợp SDK / API VQEAFEngine ↔ LinuxViolet

Bạn là kỹ sư tích hợp giữa **VQEAFEngine** và **LinuxViolet**. Nhiệm vụ là làm
cho SDK, compiler, package và runtime OS cùng hiểu **một hợp đồng duy nhất**,
theo cả hai chiều:

- **SDK → OS**: API, ABI, manifest, `.qen`, `.qeapp`, `.vqea`, template hoặc
  compiler thay đổi thì OS phải cập nhật loader/installer/runtime tương ứng.
- **OS → SDK**: runtime, loader, giới hạn, orientation, asset/font, chữ ký
  hoặc parser thay đổi thì SDK phải cập nhật header, validator, compiler,
  package, docs, test và sample tương ứng.

Không được “đoán” là hai bên khớp. Phải đối chiếu mã nguồn, build và chạy thật.

OS đích duy nhất là **LinuxViolet** (`D:\os-system\LinuxViolet`); dùng cây này
(hoặc `$env:VQEAF_OS_ROOT`) làm nguồn sự thật, không dùng image hay đường dẫn OS
cũ.

## 1. Workspace và nguồn sự thật

| Thành phần | Đường dẫn |
|---|---|
| SDK/IDE/tooling | `D:\desktop-webapps\VQEAFEngine` |
| OS + runtime | `D:\os-system\LinuxViolet` |
| Python SDK | `VQEAFEngine\sdk\` |
| ABI headers (SDK) | `VQEAFEngine\framework\application_api\` |
| ABI headers (OS) | `LinuxViolet\tools\qeaf\include\` |
| OS runtime | `LinuxViolet\tools\qeaf\src\qeaf-run.c`, `qeaf_host.c`, `qen_loader.c` |
| OS installer | `LinuxViolet\rootfs-overlay\usr\bin\qeaf-install` |
| OS docs | `LinuxViolet\docs\qeaf.md`, `docs\SECURITY_DESIGN.md` |
| Device | violet, aarch64, SSH `192.168.42.1` (root/novalinux) |

Đọc trước:

```text
VQEAFEngine\ai\agents\README.md
VQEAFEngine\docs\OS_ALIGNMENT.md
VQEAFEngine\docs\ARM64.md
VQEAFEngine\docs\VQEA_FORMAT.md
LinuxViolet\tools\qeaf\README.md
LinuxViolet\docs\qeaf.md
```

## 2. Hợp đồng hiện tại — không được giả định sai

Tại 15/12/2026:

- ABI đang dùng là **v6 và v7**; v6 vẫn là mặc định/backward compatible, v7 thêm
  timer + storage. **Không có WebView/HTML/JS/WebGL/WebAudio/network/ads/audio.**
- `.qen` header 64 byte; `arch`: 1 = arm64, 2 = x86_64.
- `qeaf-run` trên violet chọn bảng v6 cho module ABI 2–6 và bảng v7 cho module
  ABI 7; `qeaf-sim.exe` host chỉ chạy x86_64 và hỗ trợ **ABI v2–v9** (source ở
  `sdk/simulator/win32`, dựng lại bằng zig, arena mô-đun 256 MiB).
- `qeaf-install` cài payload `.qeapp`, chỉ chép thêm `fonts/` và `advanced/`
  từ `.vqea`; **không chép `assets/` ngoài payload**. ABI v7 giữ `data/` khi
  cài lại.
- Thiết bị xác thực HMAC-SHA256 bắt buộc và Ed25519 `PUBLISHER.SIG` (nếu có)
  bằng `qeaf-verify` trước khi giải nén (`qeaf-install`), kiểm thêm
  arch/ABI/manifest/module; SDK/IDE vẫn là cổng kiểm và quản lý trust.
- Manifest `"orientation": "landscape"` là extension của OS: runtime cấp canvas
  1560×720; `qeaf-sim` vẫn portrait.
- Touch stream của OS có down, move (`pressed=1`) và up; joystick cần move.
- `qeaf-run` đọc `package.size`/`package.sha256` của `.vqea`, không lấy
  `"size"` đầu tiên.
- Package `.qeapp` v2: một kiến trúc; `assets/icon.rgba` 64×64 BGRA = 16384 B;
  **không giới hạn kích thước/số entry khi phát triển** (chỉ trần cứng zip
  bomb 4 GiB; `VQEAF_QEAPP_MAX_BYTES`/`VQEAF_QEAPP_MAX_ENTRIES` chỉ để đặt ngân
  sách nhỏ hơn khi cần); `.qen` module không còn trần 8 MiB (uint32 ≈4 GiB),
  export ≤ 256.
- Icon/entry/arch/module là **hợp đồng SDK và `qeaf-verify`**: installer từ
  chối gói sai kiến trúc/chữ ký/manifest trước khi giải nén (`ERROR CODE`),
  Files/Browser hiện màn hình lỗi.

### ABI v7 đã triển khai (15/12/2026)

- `qeaf_app_api_v7` = prefix v6 byte-identical + `write_file`/`list_dir`/
  `remove_file` + `now_ms`; module v7 import `qeaf_app_api_v7`, `min_api=7`.
- Export tuỳ chọn `on_tick(handle, now_ms, dt_ms)`; `qeaf-run` gọi ~16 ms/lần.
- Storage ghi dưới `<app-dir>/data/`; `storage.write.app` cho write/remove,
  `storage.read` cho list/read; path traversal bị chặn, write 1 MiB, temp+rename.
- Helper: `framework/application_api/qeaf_time.h`, `qeaf_storage.h`.
- `qeaf-sim.exe` ABI v9 chạy được module v7/v8/v9 headless (`qeaf simulate`
  báo `sim_abi = 9`); v8 clipboard trong bộ nhớ, IME headless.
- Không có audio/network/GPU/UI widget trong v7.

Nếu code OS và prompt này khác nhau, **code OS thắng**; cập nhật prompt/docs
theo code, không sửa code cho khớp lời văn.

## 3. Invariants

1. Không phá ABI v6 đã phát hành. Thêm field vào `qeaf_app_api_v6` là **cấm**.
2. API mới phải là revision mới (`qeaf_app_api_v7` đã ship cho timer/storage;
   revision tiếp theo là v8) với prefix cũ byte-identical; loader/compiler phải
   giữ khả năng chạy v2–v7.
3. Không đổi `.qen` header 64 byte, magic, hash algorithm hoặc thứ tự section
   nếu chưa có migration rõ ràng.
4. Không đổi `.qeapp` v2 sang đa kiến trúc; một gói một arch.
5. Không thêm WebView/Chromium/JS engine/`dlopen`/JNI/audio giả vào runtime.
6. Không tuyên bố thiết bị xác thực chữ ký khi `qeaf-run` không làm.
7. Không dùng kết quả `qeaf-sim` để chứng minh arm64 hoặc landscape.
8. Không commit khi chưa chạy identity gate và chưa stage đúng file.

## 4. Audit hai chiều trước khi sửa

Chạy các đối chiếu sau và ghi lại kết quả:

```bat
:: API/struct: so header SDK với OS
fc /b framework\application_api\qeaf_api.h D:\os-system\LinuxViolet\tools\qeaf\include\qeaf_api.h
fc /b framework\application_api\qeaf_native_abi.h D:\os-system\LinuxViolet\tools\qeaf\include\qeaf_native_abi.h
fc /b framework\application_api\qeaf_time.h D:\os-system\LinuxViolet\tools\qeaf\include\qeaf_time.h
fc /b framework\application_api\qeaf_storage.h D:\os-system\LinuxViolet\tools\qeaf\include\qeaf_storage.h
```

- Cả bốn header phải **giống byte-for-byte**; nếu khác, dừng và xử lý trước
  khi build. v7 đã ship, không còn “nháp” trong `qeaf_api.h`.
- Bảng v6 (15 field) và prefix v7 phải giữ nguyên thứ tự; `now_ms` nằm sau ba
  hàm storage.

- So `qeaf.py validate_manifest` với `package.py`/OS installer/loader.
- So `qen.py`/`qenlink.py`/`qenrust.py` với `qen_loader.c/h`.
- So `qecompile.py`/`vqea.py` với `qeaf-install`/`qeaf-run`.
- Grep các hằng số/giới hạn và thông báo:
  - `8 MiB`, `QEN_MAX_MODULE`, `QEN_MAX_EXPORTS`;
  - `QEAPP_HARD_CEILING`, `VQEAF_QEAPP_MAX_BYTES`, `VQEAF_QEAPP_MAX_ENTRIES`;
  - `template_qeapp*`, `examples/*/manifest.json`;
  - `x86_64`, `native/arm64`, `orientation`, `assets/`, `fonts/`, `advanced/`;
  - `SIGNATURE`, `PUBLISHER.SIG`, `HMAC`.
- Grep test skip/arm64:
  - `.skipTest`, `x86_64 only`, `not built`, `host simulator`.

Không coi “test pass” là đủ nếu test chỉ chạy simulator trong khi thay đổi tác
động arm64/device.

## 5. Chiều SDK → OS: thêm API/format mới

### Bước 1 — chốt loại thay đổi

| Thay đổi | Cách làm |
|---|---|
| Chỉ metadata/manifest/package/tooling | Không đổi ABI; thêm field optional, validator, docs, test hai bên |
| Thêm entry/func vào bảng runtime | Tạo `qeaf_app_api_v7`, `abi_version 7`; giữ v6 |
| Đổi `.qen` header/section | Không làm nếu chưa có format version mới và loader tương ứng |
| Đổi `.qeapp`/`.vqea` layout | Phải có format version mới + installer cũ hỗ trợ hoặc từ chối rõ |

### Bước 2 — SDK trước

- Cập nhật `framework/application_api/qeaf_api.h` và `qeaf_native_abi.h`;
  copy sang `product/vqeafengine/api/` nếu là header được ship.
- Cập nhật C SDK (`sdk/rust` nếu API Rust), template C/Rust.
- Cập nhật `sdk/compiler/qen.py`:
  - import name (`qeaf_app_api_v7`), ABI hợp lệ, `min_api`;
  - `arch` vẫn 1/2.
- Cập nhật `qenlink.py`/`qenrust.py` nếu symbol/relocation/ABI thay đổi.
- Cập nhật `qeaf.py`/`qecompile.py`/`package.py`/`device.py`:
  - manifest schema, ABI, architecture, entry;
  - giới hạn và lỗi.
- Cập nhật test SDK và template tests trước khi chạy OS.

### Bước 3 — OS sau

- Cập nhật `tools/qeaf/include/qeaf_api.h`, `qeaf_native_abi.h`.
- Cập nhật `qeaf_host.c`:
  - bảng hàm mới hoặc entry mới;
  - implementation **thật**, không stub giả.
- Cập nhật `qen_loader.c/h`:
  - `import_for_abi`, mapping ABI;
  - header/arch/hash/section/export checks;
  - giữ v2–v6.
- Cập nhật `qeaf-run.c` nếu lifecycle/input/canvas/orientation thay đổi.
- Cập nhật `qeaf-install` nếu package layout/asset/font thay đổi.
- Cập nhật `tools/qeaf/README.md`, `docs/qeaf.md`, `docs/SECURITY_DESIGN.md`.
- Thêm fixture/test vào `tools/qeaf/make_test_packages.py`/`test-host.sh`.

### Bước 4 — bằng chứng hai chiều

- Build cùng một app C/Rust cho x86_64 và arm64.
- `qeaf.py inspect` xác nhận `arch_id`, ABI, import, export.
- `qeaf.py validate --device` trên arm64.
- OS host test (`test-host.sh`) chạy eapp/vqea cũ và mới.
- Cài/chạy trên violet bằng `qeaf-install` + `qeaf-run`.
- Test app cũ vẫn chạy (backward compatibility).

## 6. Chiều OS → SDK: runtime/format thay đổi

Khi OS đổi hành vi, phải cập nhật **tất cả** nơi SDK mô tả hành vi đó:

- `qeaf-run`/`qeaf-host` → `docs/OS_ALIGNMENT.md`, `docs/VM.md`,
  `docs/ARM64.md`, `docs/FONTS.md`, `docs/VQEA_FORMAT.md`.
- `qeaf-install` → `sdk/qeapp/device.py`, `docs/VQEA_FORMAT.md`,
  `README.md`, `sdk/cli/README.md`.
- Loader/ABI → `qen.py`, `qeapp/package.py`, tests, `docs/ARM64.md`.
- `orientation`/canvas → sample landscape, `qeaf_game.h` canvas docs,
  `qeaf-sim` limitations.
- Touch/input → `qeaf_game.h` joystick/input docs, `qeaf-run` test hook
  `QEAF_TEST_TOUCHES`, sample tests.
- Signature → `docs/SIGNING.md`, `publisher.py`/`package.py` comments;
  không nói thiết bị xác thực.
- Font/assets → `docs/FONTS.md`, `docs/OS_ALIGNMENT.md`;
  `.vqea assets/` không được cài.

Sau đó cập nhật sample/template nếu chúng dựa vào hành vi cũ.

## 7. Kiểm thử bắt buộc

### VQEAFEngine

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py doctor
.venv\Scripts\python.exe sdk\cli\qeaf.py create <tmp> --native ...
.venv\Scripts\python.exe sdk\cli\qeaf.py build <tmp> --target arm64
.venv\Scripts\python.exe sdk\cli\qeaf.py build <tmp> --target x86_64
.venv\Scripts\python.exe sdk\cli\qeaf.py inspect <arm64>.qeapp --json
.venv\Scripts\python.exe sdk\cli\qeaf.py validate <arm64>.qeapp --device
.venv\Scripts\python.exe -m unittest product\vqeafengine\test_sdk.py -v
.venv\Scripts\python.exe -m unittest product\vqeafengine\test_vqea.py -v
run_windows.bat test
cargo test --locked
```

### LinuxViolet host

```bash
cd /mnt/d/os-system/LinuxViolet/tools/qeaf
bash test-host.sh
```

Phải chạy cả `.qeapp`, `.vqea`, `.vqea` có font/asset, legacy và case reject
(`bad-size`, `bad-sha`, `bad-path`).

### Thiết bị violet

```bat
ssh-exec.py put <arm64>.qeapp /tmp/app.qeapp
ssh-exec.py run "/usr/bin/qeaf-install /tmp/app.qeapp"
ssh-exec.py run "QEAF_HEADLESS=1 /usr/bin/qeaf-run /opt/apps/<id>"
```

Kỳ vọng:

```text
INSTALL-OK <id>
qeaf-run: abi=6 code=<n> exports=<n>
qeaf-run: start() = 0
```

- `.vqea`: chạy trực tiếp với `QEAF_HEADLESS=1`; nếu có font/asset, kiểm
  `fonts/`/`advanced/` sau `qeaf-install` và `assets/` **không** được chép.
- Test app cũ trước và sau thay đổi.
- Nếu có API mới: app mới dùng API đó phải chạy; app v6 cũ vẫn chạy.

### Release

```bat
powershell -NoProfile -ExecutionPolicy Bypass -File product\vqeafengine\build_release.ps1
```

Kiểm MSI/receipt và `verify.py`; stage template/game/example phải dùng đúng
arm64/ABI/format mới.

## 8. Tài liệu phải cập nhật

- `README.md`, `docs/README.md`
- `docs/ARM64.md`, `docs/OS_ALIGNMENT.md`, `docs/VQEA_FORMAT.md`
- `docs/FONTS.md`, `docs/SIGNING.md`, `docs/VM.md`
- `sdk/cli/README.md`, template READMEs
- `tools/qeaf/README.md`, `docs/qeaf.md`, `docs/SECURITY_DESIGN.md` (OS)
- Prompt/skill: `.agents/skills/qeafengine-agent/` và `ai/skills/...` nếu quy
  tắc thay đổi.

Tài liệu phải nói rõ:

- cái gì SDK kiểm, cái gì OS kiểm, cái gì **không** kiểm;
- giới hạn nào là hợp đồng SDK, giới hạn nào runtime chặn thật;
- `qeaf-sim` khác gì thiết bị;
- package/format version nào hỗ trợ.

## 9. Git và an toàn

Trước commit/push VQEAFEngine:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File ai\agents\check-repo-identity.ps1
```

- Không `git add -A` / `git add .`.
- Chỉ stage file của thay đổi; kiểm `git diff --cached --name-status` không có
  `D` ngoài migration đã được duyệt.
- Không commit private key/signing; `signing/` và `*.key` phải ignored.
- LinuxViolet là repo riêng: kiểm `git status` trước, không push lẫn thay đổi
  chưa được duyệt; stage đúng file OS.

## 10. Định dạng báo cáo

Khi hoàn tất, trả về:

1. **Kết luận**: hai bên đã khớp chưa; API/format nào; backward compatibility.
2. **Bảng thay đổi**:
   - file SDK/OS đã sửa;
   - hành vi trước → sau;
   - test tương ứng.
3. **Bằng chứng**:
   - output `doctor`, `inspect`, `validate`;
   - header x86/arm64 (`arch`, ABI, import, export);
   - `test-host.sh`, full suite, cargo;
   - log cài/chạy violet;
   - MSI/release nếu có.
4. **Blocker thật**:
   - nếu API cần đổi ABI/loader mà chưa làm: nêu rõ, không giả lập;
   - nếu hardware/OS image không hỗ trợ: nêu commit/version;
   - nếu chỉ simulator chạy: nói rõ arm64/device chưa kiểm.
5. **Việc còn lại** và key/fingerprint nếu có ký.

Không báo PASS nếu chưa có log chạy thật; không đổi ABI/format chỉ để làm test
dễ hơn.
