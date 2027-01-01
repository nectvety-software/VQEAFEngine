# Tài liệu VQEAFEngine

Đây là chỉ mục tài liệu của **VQEAFEngine** — IDE và SDK cho ứng dụng QEAPP
native trên QEAF OS. VQEAFEngine là dự án riêng, không phải VXPEngine; chỉ vỏ
giao diện/installer là tương tự.

## Tài liệu hiện hành

- [Nhật ký thay đổi theo ABI/SDK](../CHANGELOG.md) — **SDK 0.1.0**, ABI v9
  (kết nối internet), v8 (dịch vụ hệ thống), v7 (timer/storage), v6 và các bản
  trước.
- [Định dạng gói `.vqg`](VQG_FORMAT.md) — gói cài đặt duy nhất của QEAF OS:
  ZIP đã ký, `manifest.json` format_version 2, module `.qen`, HMAC và chữ ký
  publisher Ed25519; các định dạng cũ `.qeapp`/`.vqea` đã bị loại bỏ.
- [ABI v9: kết nối internet](ABI_V9.md) — socket TCP/UDP không chặn do host
  mở, quyền `net.internet`, `qeaf_net.h`, bảng 272 byte; runtime LinuxViolet
  `qeaf-run` và `qeaf-sim.exe` (ABI v9, dựng từ `sdk/simulator/win32`) hỗ trợ.
- [ABI v13: HTTP/HTTPS, REST, gRPC](ABI_V13.md) — dịch vụ HTTP/HTTPS + gRPC do
  host mở (tương đương OkHttp, Retrofit, HttpURLConnection, gRPC client),
  `qeaf_web.h`/`qeaf_rest.h`/`qeaf_grpc.h`, bảng 472 byte; Windows host port
  (`sdk/simulator/win32`) hiện thực bằng WinHTTP.
- [ABI v14: Bluetooth](ABI_V14.md) — quét thiết bị Classic/SPP và luồng
  RFCOMM do host mở (tương đương BluetoothAdapter/BluetoothSocket), quyền
  `bt.use`, `qeaf_bluetooth.h`, bảng 544 byte; Windows host port hiện thực
  bằng Winsock `AF_BTH`.
- [System overlay ABI v10](OVERLAY.md) — pill tải xuống/toast do OS sở hữu trên
  app và dưới bàn phím, quyền `ui.overlay`, bảng 304 byte; `qeaf-run`
  LinuxViolet hỗ trợ.
- [ABI v8: dịch vụ hệ thống dùng chung](ABI_V8.md) — clipboard 4 loại, bàn
  phím hệ thống (IME), cỡ chữ 85–150%; bảng 224 byte; wrapper C/Rust; runtime
  LinuxViolet `qeaf-run` và `qeaf-sim.exe` (ABI v9) hỗ trợ.
- [Prompt dịch vụ OS](OS_SERVICES_PROMPT.md) — đặc tả clipboard/IME/font scale
  và trạng thái đã triển khai ở ABI v8.
- [Bàn phím hệ thống](KEYBOARD.md) — `qeaf_ime_request/poll/cancel`, overlay
  `nova-kb` của `qeaf-run`, quy tắc không tự vẽ bàn phím, chọn văn bản +
  handle + menu nhấn giữ.
- [Dịch vụ OS](OS_SERVICES.md) — clipboard 4 loại dùng chung, lịch sử 24 mục,
  cỡ chữ 85–150%, menu Sao chép/Dán, checklist review và kiểm chứng.
- [VQGraphies tích hợp trong SDK](VQGRAPHIES.md) — bản sao `libs/vqgraphies`,
  cầu nối VQEABI (ABI v6–v9, thêm `vqeabi_net_*`), `libraries: ["vqgraphies"]`
  trong `packaging/package.json`, `qeaf create --vqgraphies` và ví dụ
  `examples/vqeabi-demo-qeapp-native`.
- [Định dạng thư viện `.vqe`](VQE.md) — chuẩn gói thư viện của QEAF (VQE format
  1, theo VQGraphies): 5 lớp `org.vqgraphies.*` dựng từ `libs/vqgraphies`, 20
  thư viện header `org.vqeafengine.*` từ `framework/application_api`, bundle
  `org.vqeafengine`; lệnh `qeaf vqe pack/list/verify/extract/resolve`, kiểm
  chứng consumer và cách tiêu thụ.
- [Thư viện hiệu ứng button](BUTTON_EFFECTS.md) — `qeaf_button_effects.h`
  (C, header-only) + `effects.rs` (Rust), đóng gói `.vqe`
  `org.vqeafengine.button-effects`: state layer, ripple giọt nước, splash và
  hook font cho VQGraphies/Montserrat.
- [Thư viện box-shadow](BOX_SHADOW.md) — `qeaf_box_shadow.h` (C, header-only) +
  `box_shadow.rs` (Rust), đóng gói `.vqe` `org.vqeafengine.box-shadow`: 96
  preset CSS từ getcssscan, blend RGB565 và helper vẽ bóng ngoài/inset.
- [Thư viện thông báo dạng pop-up](POPUP_NOTIFY.md) — `qeaf_popup_notify.h` (C,
  header-only) + `popup_notify.rs` (Rust), đóng gói `.vqe`
  `org.vqeafengine.popup-notify`: thẻ tonal 4 loại, trượt vào / giữ / trượt ra,
  thanh đếm ngược, chạm để đóng, chữ qua hook font Google Fonts; ví dụ
  `examples/popup-notify-qeapp-rust/`.
- [Dynamic Components](DYNAMIC_COMPONENTS.md)  — port DynamicComponents-AI2 sang mô hình widget
  `no_std`: registry ID, property/metadata, thứ tự, schema JSON; header C +
  nguồn Rust trong gói `.vqe` `org.vqeafengine.dynamic-components`.
- [Flubber animations](FLUBBER.md) — `qeaf_flubber.h` (C) + `flubber.rs`
  (Rust), đóng gói `.vqe` `org.vqeafengine.flubber`: 41 preset animation,
  31 curve (bezier/spring/linear), body builder và animator có event.
- [Plyr media player](PLYR.md) — `qeaf_plyr.h` (C) + `plyr.rs` (Rust), đóng gói
  `.vqe` `org.vqeafengine.plyr`: port Plyrio (media type, controls, subtitle,
  quality, transport, event queue).
- [Floating View](FLOATING_VIEW.md) — `qeaf_floating_view.h` (C) +
  `floating_view.rs` (Rust), đóng gói `.vqe` `org.vqeafengine.floating-view`:
  port FloatingViewAIX (kéo 5 px, click, position, focus, overlap 9 gravity).
- [Radio styles](RADIO.md) — `qeaf_radio.h` (C, header-only) + `radio.rs`
  (Rust), đóng gói `.vqe` `org.vqeafengine.radio`: 33 mẫu radio CSS từ
  getcssscan, renderer vtable và blend RGB565.
- [Design Materials](DESIGN_MATERIALS.md) — `qeaf_design_materials.h` (C11
  header-only) + `design_materials.rs` (Rust `no_std`), đóng gói `.vqe`
  `org.vqeafengine.design-materials`: token màu/typography/spacing, button/FAB,
  search bar, navbar/rail, chat row, radio/toggle/segmented, progress, snackbar,
  dialog, chip, pagination, soft card và responsive layout policy (content
  column, grid, dialog, button metrics) từ bộ ảnh tham khảo `design-materials`;
  chữ vẽ qua hook font outline (không nhúng pixel font).
- [Volume HUD](VOLUME.md) — `qeaf_volume.h` (C11, header-only) + `volume.rs`
  (Rust `no_std`), đóng gói `.vqe` `org.vqeafengine.volume`: port hệ âm lượng
  LinuxViolet (`nv_volume_*` + `volume-set`) — 3 luồng media/call/alarm, phím
  114/115 lặp 400/80 ms, mute/DND, HUD thu gọn/mở rộng, hook host và renderer.
- [Thư viện font Google Fonts](FONTS_LIBRARY.md) — `qeaf_fonts.h` (C11,
  header-only) + `fonts.rs` (Rust `no_std`), đóng gói `.vqe`
  `org.vqeafengine.fonts`: 15 family Google Fonts × 3 weight (mặc định
  Ubuntu, fallback Roboto), thang kích thước đồng bộ theo cap height,
  rasterizer outline/Bitcount qua `blit_pixels`, phủ Cuneiform; ngoại lệ
  nhúng dữ liệu font có chủ ý.
- [Thư viện HTTP client](HTTP.md) — `qeaf_http.h` (HTTP/1.1) + `qeaf_http2.h`
  (HTTP/2 h2c, HPACK/Huffman, flow control) và bản Rust, đóng gói `.vqe`
  `org.vqeafengine.http`; transport vtable để chạy QEAF ABI v9 hoặc host.
- [Thư viện Rust và đóng gói `.vqe`](RUST_LIBRARIES.md) — quy ước cho mọi thư
  viện mới/cập nhật: viết bằng Rust tại `libs/<tên>/rust/`, tự đóng gói lại
  thành `.vqe` theo cơ chế VQGraphies qua `sdk/tools/vqe.py pack`, cấu trúc gói,
  đăng ký `spec`, quy tắc Rust no_std, quy trình tạo/cập nhật và checklist PASS.
- [Prompt: tạo/cập nhật thư viện Rust + `.vqe`](../ai/prompts/rust-library-vqe-prompt.md)
  — prompt dán nguyên văn khi giao việc tạo mới hoặc cập nhật một thư viện Rust
  và đóng gói `.vqe`.
- [VQGraphies Demo (VQEABI, ABI v9)](../examples/vqeabi-demo-qeapp-native/README.md)
  — trang QEAF vẽ bởi VQGraphies trong `.qen`, resolve `localhost` qua broker
  ABI v9; build bằng SDK, chạy bằng `qeaf-run-host`.
- [ABI v9 probe](../examples/abi9-internet-qeapp-native/README.md) — mẫu kiểm
  chứng resolve, TCP loopback echo, refused, giới hạn 8 socket và quyền
  `net.internet`, chạy trong LinuxViolet `tools/qeaf/test-host.sh` (`ABI9_OK`,
  `ABI9_PERMISSION_OK`).
- [ABI v8 probe](../examples/abi8-os-services-qeapp-native/README.md) — mẫu
  kiểm chứng clipboard/font scale/IME headless, chạy trong
  LinuxViolet `tools/qeaf/test-host.sh` (`ABI8_OK`).
- [Ví dụ CodeEditor ABI v8](../examples/codeeditor-qeapp/README.md) — bàn phím
  hệ thống, clipboard dùng chung, nhấn giữ chọn văn bản với handle + menu.
- [StrykerApp — workbench kiểm thử xâm nhập](../examples/stryker-qeapp-native/README.md)
  — app mẫu ABI v8: 6 thẻ cảm ứng cho Nmap/Metasploit/Nuclei/Hydra, Wi-Fi,
  Exploit Hub, VNC/SSH, mẫu lệnh tùy biến; sinh lệnh Debian ARM64 + clipboard,
  engine mô phỏng cục bộ có nhãn, bàn phím ảo mục tiêu, font Roboto 4-bit.

- [ESP-SDR — phổ & waterfall 1840–2790 MHz](../examples/esp-sdr-qeapp-native/README.md)
  — bản chuyển QEAPP native ABI v8 của dieron/esp-sdr-lilka (GPL-3.0):
  tiêu đề + tần số lớn, phổ 65 dB với vạch kênh Wi-Fi 1/6/11, waterfall 544
  hàng, 27 preset, giữ đỉnh, REF ±5 dB, gain 60-80-AGC-10…; nguồn dữ liệu là
  bộ mô phỏng I/Q 16 380 mẫu 10-bit có nhãn `MÔ PHỎNG I/Q` (thiết bị không có
  đường thu ADC của radio ESP32-S3), chạm phổ để dò tần số, font Roboto 4-bit.
- [Máy ảo VQEAF](VM.md) — `qeaf-sim`, khung Redmi Note 7 Pro, nhúng framebuffer,
  cầu chạm, shell QEAF OS, chụp ảnh/quay video và đồng bộ thiết kế.
- [Mạng & Dịch vụ hệ thống](NETWORK.md) — `sdk/net`: HTTP/HTTPS, REST/JSON, CLI
  `qeaf net`, và năm dịch vụ host (window, activity, connectivity, content,
  location). Ghi rõ app không tự mở socket (ABI v6–v8) và broker socket
  TCP/UDP của ABI v9 (`net.internet`).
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
  app-private, `qeaf_time.h`/`qeaf_storage.h`, tương thích v6; `qeaf-sim` ABI
  v9 chạy được module v7.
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
- [Prompt: quy tắc font — không dùng font pixel & theo cài đặt OS](../ai/prompts/font-no-pixel-prompt.md)
  — **bắt buộc (2026-12-20):** mặc định dùng font outline/TrueType cho UI ứng
  dụng; cấm font pixel/bitmap/8×8 trừ khi nhà phát triển yêu cầu tường minh;
  UI phải theo cài đặt OS LinuxViolet (`font_family`, `font_scale`,
  `font_weight`, `font_italic`); QEAF chỉ nhận cỡ chữ qua
  `qeaf_font_scale_percent()` (85–150), chưa có API family/weight/italic.
- [Thư viện đồ họa 2D / 3D](GRAPHICS_LIBRARY.md) — `qeaf_game.h`,
  `qeaf_game3d.h`, joystick/particles, sample portrait/landscape, timer v7 và
  giới hạn ABI.
- [Thư viện videoplayer & musicplayer](MEDIA_LIBRARIES.md) — QEAF
  `qeaf_videoplayer.h` (QVF, không tiếng) và `qeaf_musicplayer.h` (model/UI,
  ABI v7 không có audio); thư viện OS native phát MP3/WAV và video Chromium.
- [Multi-touch API](MULTITOUCH.md) — `qeaf_multitouch.h`: theo dõi tối đa 10
  pointer (event `code` = pointer id), pan một ngón, pinch scale, xoay hai ngón,
  tap; demo [`examples/multitouch-qeapp-native`](../examples/multitouch-qeapp-native/README.md).
- [Gamepad UI](../examples/gamepad-ui-qeapp-native/README.md) —
  `qeaf_gamepad_ui.h`: joystick analog đa chạm, nút A/B/X/Y có glow, ripple,
  elevation; demo landscape và tích hợp DOOM.
- [DOOM native QEAPP](../examples/doom-qeapp-native/README.md) — port
  doomgeneric, WAD shareware, canvas 1560×720, không audio; cần runtime QEN
  map cố định 0x40000000 và `read_file` 32 MiB.
- [Ký ứng dụng và nhà phát hành tin cậy](SIGNING.md) — HMAC phát hiện sửa gói;
  Ed25519 (`publisher.key`, `PUBLISHER.SIG`, `qeaf trust`) trả lời *ai* đóng gói;
  LinuxViolet xác thực cả HMAC và Ed25519 khi cài bằng `qeaf-verify`, lưu
  fingerprint và áp policy cập nhật kiểu Android.
- [Định dạng gói `.vqg`](VQG_FORMAT.md) — định dạng gói **duy nhất**: ZIP đã
  ký (manifest, module `.qen`, icon, HMAC và chữ ký publisher Ed25519), giới
  hạn và lệnh build/validate/inspect; các định dạng cũ đã bị loại bỏ.
- [Đối chiếu với LinuxViolet](OS_ALIGNMENT.md) — hành vi thật của
  `qeaf-verify`/`qeaf-install`/`qeaf-run`: xác minh chữ ký/arch/module trước
  khi giải nén gói `.vqg`, policy cập nhật và màn hình lỗi.
- [Quyền ứng dụng](PERMISSIONS.md) — `qeaf_permissions.h`: 7 quyền thật của ABI
  v9, mô hình install-time/runtime/special, catalog camera/mic/vị trí/thông
  báo/… và các helper one-time, privacy indicator, auto-reset.
- [Audiofy media model](AUDIOFY.md) — `qeaf_audiofy.h`: port model của
  Audiofy (Apache-2.0): queue, transport, repeat/shuffle/speed, track, resize,
  EQ, audio focus và catalog format; ABI v9 chưa có audio sink.
- [Mạng di động](CELLULAR.md) — `qeaf_cellular.h`: PLMN/ePDG FQDN, SIM/eSIM,
  đăng ký mạng, RAT, signal, APN/data, IMS Wi-Fi Calling, call/SMS, handover;
  mô hình theo hướng dẫn 3gpp.cyyself.name.
- [Visual feedback](VISUAL_FEEDBACK.md) — `qeaf_visual_feedback.h`: scale/bounce
  khi nhấn, ripple clip bo góc, overlay dim, state morph và elevation shift.
- [Haptic & audio feedback](HAPTIC_AUDIO.md) — `qeaf_haptic.h`: pattern rung
  ngắn, click âm thanh tuỳ chọn, gating theo cài đặt người dùng và cooldown.
- [Download pill](DOWNLOAD_PILL.md) — `qeaf_download_pill.h`: overlay báo tiến
  độ tải, hình thái thu gọn/mở rộng, nhịp repaint 16 ms và tương tác chạm.
- [UI Moments](MOMENTS.md) — `qeaf_moments.h`: easing, spring, timeline và
  catalog 36 micro-interaction từ bộ UI Moments.
- [Motion graphics](MOTION_GRAPHICS.md) — `qeaf_motion.h`: keyframe, Bézier,
  transform clip, transition, text, speed ramp và motion tracking.
- [Responsive dimensions](RESPONSIVE.md) — `qeaf_responsive.h` (C) +
  `responsive.rs` (Rust `no_std`), đóng gói `.vqe` `org.vqeafengine.responsive`:
  DPI/xoay/safe area/input trong một LayoutMetrics, breakpoint & lưới, content
  column căn giữa, modal/nav policy (bottom bar/rail), IME flag, reflow giữ
  state và frame pacing/độ trễ chạm; tích hợp với Design Materials.
- [Select date](DATE_PICKER.md) — `qeaf_date_picker.h`: dialog lịch “Select
  date”, date math, lưới 6×7, dropdown tháng, focused/selected/today, hit-test,
  Cancel/OK và 2 theme; chữ Inter outline từ `qeaf_fonts.h`.
- [Select time](TIME_PICKER.md) — `qeaf_time_picker.h`: dialog giờ/phút với mặt
  đồng hồ 12 số hoặc bánh xe cuộn, AM/PM, hit-test và kéo snap; chữ Inter outline.
- [Menus](MENUS.md) — `qeaf_menu.h`: select field floating label, popup/context
  menu, check/separator/submenu, icon callback, keyboard và 2 theme.
- [ShoreUI](SHORE_UI.md) — `qeaf_shore.h` + `shore_ui.rs`: port model core
  (tide, timeline, feed, light, keypad, layout, palette) từ ShoreUI (MIT).
- [SFX](SFX.md) — `qeaf_sfx.h`: tổng hợp hiệu ứng âm thanh game port từ
  Kawaiiak `sfxEngine.ts` (oscillator, envelope, filter, preset, WAV).
- [FPS metrics](FPS.md) — `qeaf_fps.h`: cửa sổ frame time, min/avg/max,
  percentile, jank và pass/fail cho test hiệu năng.
- [Anti-aliasing](AA_GRAPHICS.md) — `qeaf_aa.h`: canvas RGB565 khử răng cưa
  (disc, rounded rect, Wu line) và rasterizer 3D coverage 2×2 trong
  `qeaf_game3d.h`.
- [Font giao diện](FONTS.md) — quy tắc font outline/không pixel, cài đặt font
  OS LinuxViolet (family/scale/weight/italic), catalog, đăng ký Qt, menu và đóng gói.
- [Engine game 2D](GAME_ENGINE.md) — `qeaf_game.h` header-only trên ABI v6–v8.
- [Thư viện PixelFX](PIXELFX.md) — `libs/vqeaf-pixelfx` nối vào ABI (`qeaf_pixelfx.h`, `qeaf_pixelfx_player.h`) và SDK (`"libraries": ["vqeaf-pixelfx"]`, `qeaf pixelfx bake`).
- [Thư viện VQG3D](VQG3D.md) — `crates/vqg3d` + `qeaf_gfx.h` (2D/3D).
- [Engine game 2.5D / 3D](GAME_3D.md) — `qeaf_game3d.h`: camera, depth buffer, billboards, iso, SFX.
- [Render backend](RENDER_BACKEND.md) — `qeaf_render.h`, `backend_soft.h` (bọc rasterizer RGB565) và `backend_gpu.h` (stub lỗi sạch khi thiếu `qeaf_gpu_api`).
- [Game performance](PERFORMANCE.md) — trạng thái 10 mục tiêu: backend, ES3/Vulkan, sprite batch/atlas, tilemap, depth 3D, culling/viewport/pool, cache, fixed timestep, dynamic resolution, CPU fallback.
- [Mục tiêu build arm64](ARM64.md) — chọn `architecture` trong manifest, vì sao
  **không có GOT thật** (loader không áp relocation), cách `qenlink` relax cặp
  `adrp`/`ldr` của aarch64, cái bẫy scale immediate, và cách chuyển gói lên máy
  (`ssh-exec.py put` hoặc HTTP).
- [QEAPP native](../template_qeapp_native/README.md) — scaffold, ABI v6, `.qen`
  và quy trình build.
- [Công cụ Rust `crates/`](../crates/README.md) — workspace 6 crate
  `qeaf-format`, `qeaf-zip`, `qeaf-sign`, `qeaf-pack`, `qeaf-vqea`, `qeaf-cli`;
  binary `vqeaf` để inspect/validate/package `.vqg`. Đây là công cụ desktop,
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
VXPEmu nào để build, ký hay chạy `.vqg`.

`index.html` là bản tóm tắt HTML rút gọn của chỉ mục này. Trang **Tài liệu**
trong IDE dựng nội dung offline từ `app/documentation_content.py`, không đọc
các tệp Markdown ở trên.
