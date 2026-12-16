# Tài liệu VQEAFEngine

Đây là chỉ mục tài liệu của **VQEAFEngine** — IDE và SDK cho ứng dụng QEAPP
native trên QEAF OS. VQEAFEngine là dự án riêng, không phải VXPEngine; chỉ vỏ
giao diện/installer là tương tự.

## Tài liệu hiện hành

- [Nhật ký thay đổi theo ABI/SDK](../CHANGELOG.md) — **SDK 0.1.0**, ABI v8
  (dịch vụ hệ thống), v7 (timer/storage), v6 và các bản trước.
- [ABI v8: dịch vụ hệ thống dùng chung](ABI_V8.md) — clipboard 4 loại, bàn
  phím hệ thống (IME), cỡ chữ 85–150%; bảng 224 byte; wrapper C/Rust; runtime
  LinuxViolet `qeaf-run` hỗ trợ, simulator tối đa v7.
- [Prompt dịch vụ OS](OS_SERVICES_PROMPT.md) — đặc tả clipboard/IME/font scale
  và trạng thái đã triển khai ở ABI v8.
- [Bàn phím hệ thống](KEYBOARD.md) — `qeaf_ime_request/poll/cancel`, overlay
  `nova-kb` của `qeaf-run`, quy tắc không tự vẽ bàn phím, chọn văn bản +
  handle + menu nhấn giữ.
- [Dịch vụ OS](OS_SERVICES.md) — clipboard 4 loại dùng chung, lịch sử 24 mục,
  cỡ chữ 85–150%, menu Sao chép/Dán, checklist review và kiểm chứng.
- [ABI v8 probe](../examples/abi8-os-services-qeapp-native/README.md) — mẫu
  kiểm chứng clipboard/font scale/IME headless, chạy trong
  LinuxViolet `tools/qeaf/test-host.sh` (`ABI8_OK`).
- [Ví dụ CodeEditor ABI v8](../examples/codeeditor-qeapp/README.md) — bàn phím
  hệ thống, clipboard dùng chung, nhấn giữ chọn văn bản với handle + menu.
- [Máy ảo VQEAF](VM.md) — `qeaf-sim`, khung Redmi Note 7 Pro, nhúng framebuffer,
  cầu chạm, shell QEAF OS, chụp ảnh/quay video và đồng bộ thiết kế.
- [Mạng & Dịch vụ hệ thống](NETWORK.md) — `sdk/net`: HTTP/HTTPS, REST/JSON, CLI
  `qeaf net`, và năm dịch vụ host (window, activity, connectivity, content,
  location). Ghi rõ **vì sao app không tự gọi mạng được** (ABI v6–v8) và điều
  kiện để có broker mạng.
- [Thiết kế giao diện QEAPP](UI_DESIGNER.md) — kéo-thả thành phần, tỉ lệ màn
  hình, sinh `design/ui.json` + `src/ui_design.c/h` và xem trước trực tiếp.
- [Thành phần & khối dựng sẵn](COMPONENTS.md) — tham chiếu **20 thành phần**
  (từng trường, kiểu, mặc định), **7 khối** dựng sẵn theo nhóm, thang token và
  bảng thành phần nào sinh ra hàm C nào. Sinh tự động từ
  `product/vqeafengine/generate_component_docs.py`; `--check` báo lệch.
- [Dự án mẫu Danh sách sản phẩm](../examples/productlist-qeapp/README.md) —
  app mẫu đầu-cuối: bố cục 36 thành phần, dữ liệu chảy qua `main.c`, badge giỏ
  hàng, ba lớp kiểm chứng và các giới hạn đã biết.
- [Gamepad full-screen](../examples/gamepad-qeapp-native/README.md) — joystick
  analog, không app bar/title bar, animation và visual SFX trong canvas 720×1560.
- [Gamepad landscape](../examples/gamepad-landscape-qeapp-native/README.md) —
  canvas 1560×720 qua `"orientation": "landscape"`, joystick, animation/SFX;
  cần runtime OS đọc orientation.
- [Flappy Bird](../examples/flappy-bird-qeapp-native/README.md) — game native
  720×1560: flap, pipe, score/best, va chạm, retry và visual SFX trên ABI v6.
- [ABI v7: timer + storage](ABI_V7.md) — `now_ms`, `on_tick`, ghi/đọc/list file
  app-private, `qeaf_time.h`/`qeaf_storage.h`, tương thích v6 và giới hạn
  `qeaf-sim`.
- [ABI v7 probe](../examples/abi7-timer-storage-qeapp-native/README.md) — mẫu
  kiểm chứng timer, `on_tick`, storage và chặn path traversal trên LinuxViolet.
- [Notification Badges](../examples/notifications-qeapp-native/README.md) —
  badge chưa đọc, chip lọc All/Unread/System, toggle dòng, mark-all, clear-read.
- [Furry Guardian native slice](../examples/furry-guardian-qeapp-native/README.md) —
  port 3D từ APK WebView/Three.js sang `qeaf_game3d`, joystick/wave/HP/SFX.
- [Prompt: dựng lại dự án mẫu](../ai/prompts/productlist-qeapp-prompt.md) — bản
  thi công một màn hình: bảng toạ độ phải khớp, bốn luật trạng thái giỏ hàng và
  điều kiện PASS. Dùng khi muốn app khác có cùng hình dạng.
- [Prompt: tích hợp SDK/API với LinuxViolet](../ai/prompts/sdk-os-integration-prompt.md)
  — quy trình hai chiều SDK ↔ OS, audit hợp đồng, ABI v7 timer/storage và ABI v8
dịch vụ OS, test bắt buộc và định dạng báo cáo.
- [Thư viện đồ họa 2D / 3D](GRAPHICS_LIBRARY.md) — `qeaf_game.h`,
  `qeaf_game3d.h`, joystick/particles, sample portrait/landscape, timer v7 và
  giới hạn ABI.
- [Thư viện videoplayer & musicplayer](MEDIA_LIBRARIES.md) — QEAF
  `qeaf_videoplayer.h` (QVF, không tiếng) và `qeaf_musicplayer.h` (model/UI,
  ABI v7 không có audio); thư viện OS native phát MP3/WAV và video Chromium.
- [Gamepad UI](../examples/gamepad-ui-qeapp-native/README.md) —
  `qeaf_gamepad_ui.h`: joystick analog đa chạm, nút A/B/X/Y có glow, ripple,
  elevation; demo landscape và tích hợp DOOM.
- [DOOM native QEAPP](../examples/doom-qeapp-native/README.md) — port
  doomgeneric, WAD shareware, canvas 1560×720, không audio; cần runtime QEN
  map cố định 0x40000000 và `read_file` 32 MiB.
- [Ký ứng dụng và nhà phát hành tin cậy](SIGNING.md) — HMAC phát hiện sửa gói;
  Ed25519 (`publisher.key`, `PUBLISHER.SIG`, `qeaf trust`) trả lời *ai* đóng gói,
  và giới hạn thật: LinuxViolet **không xác thực HMAC lẫn Ed25519**.
- [Định dạng `.vqea`](VQEA_FORMAT.md) — container phân phối nâng cao, chữ ký,
  giới hạn và lệnh build/validate/extract; `qeaf-run` đọc trực tiếp
  `package.size`/`package.sha256`, không nhầm `asset_library`/`fonts`.
- [Kế hoạch sửa parser `.vqea`](VQEA_OS_PARSER_PLAN.md) — parser đã sửa trong
  `qeaf-run.c`; còn bước build/flash binary và cập nhật release note.
- [Đối chiếu với LinuxViolet](OS_ALIGNMENT.md) — hành vi thật của
  `qeaf-install`/`qeaf-run`: `.vqea` chỉ chép payload + `fonts/` + `advanced/`,
  `assets/` ngoài payload bị bỏ, chữ ký và `manifest.font` không được máy đọc.
- [Font giao diện](FONTS.md) — sáu family, đăng ký Qt, menu và đóng gói.
- [Engine game 2D](GAME_ENGINE.md) — `qeaf_game.h` header-only trên ABI v6–v8.
- [Engine game 2.5D / 3D](GAME_3D.md) — `qeaf_game3d.h`: camera, depth buffer, billboards, iso, SFX.
- [Mục tiêu build arm64](ARM64.md) — chọn `architecture` trong manifest, vì sao
  **không có GOT thật** (loader không áp relocation), cách `qenlink` relax cặp
  `adrp`/`ldr` của aarch64, cái bẫy scale immediate, và cách chuyển gói lên máy
  (`ssh-exec.py put` hoặc HTTP).
- [QEAPP native](../template_qeapp_native/README.md) — scaffold, ABI v6, `.qen`
  và quy trình build.
- [Công cụ Rust `crates/`](../crates/README.md) — workspace 6 crate
  `qeaf-format`, `qeaf-zip`, `qeaf-sign`, `qeaf-pack`, `qeaf-vqea`, `qeaf-cli`;
  binary `vqeaf` để inspect/validate/package/`.vqea`. Đây là công cụ desktop,
  **không phải runtime**; runtime vẫn là `qeaf-sim`.
- [SDK ứng dụng Rust `sdk/rust`](../sdk/rust/src) — API `no_std` chạy trong
  `.qen`, dùng bởi `qeaf.py create --rust` và `template_qeapp_rust/`; xem
  `sdk/cli/README.md` để build, chạy gói và bảng đối chiếu C/Python.
- [Audit chuyển đổi Rust](RUST_MIGRATION_AUDIT.md) — vì sao workspace `rust/`
  cũ biến mất, trạng thái port M0–M5 và các blocker còn lại.
- [README gốc](../README.md) — tổng quan, chạy từ mã nguồn và đóng gói.

## Phần VXP đã được loại bỏ

Các tài liệu `VXPEngine_Manual.md`, `VXP_PACKAGING_SIGNING.md`, `PIXEL_*`,
`CORE_*`, `TERRA_*`, `VPE_*`, `VXPGDX.md`, `coremre` và toàn bộ changelog/guide
của VXPEngine đã bị xoá cùng engine/coremre, template VXP và các gói core cũ.
Chúng không còn trong kho mã này; đừng dùng bất kỳ công cụ `.vxp`, MRE hay
VXPEmu nào để build, ký hay chạy `.qeapp`/`.vqea`.

`index.html` là bản tóm tắt HTML rút gọn của chỉ mục này. Trang **Tài liệu**
trong IDE dựng nội dung offline từ `app/documentation_content.py`, không đọc
các tệp Markdown ở trên.
