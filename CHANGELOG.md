# Nhật ký thay đổi — VQEAFEngine / QEAF SDK

Phiên bản SDK hiện tại: **VQEAF SDK 0.1.0** (`qeaf version`). Nhật ký ghi theo
phiên bản ABI native và các đợt cập nhật SDK/engine.

## API multi-touch `qeaf_multitouch.h` (2026-12-31)

- **Thư viện header-only mới** `framework/application_api/qeaf_multitouch.h`:
  theo dõi tối đa 10 pointer id từ `qeaf_input_event_t` (`QEAF_INPUT_TOUCH`,
  `code` = pointer id), tính trọng tâm, pan một ngón, tỉ lệ pinch, góc xoay hai
  ngón (millidegree, số nguyên Q16.16/atan2 nội bộ) và nhận diện tap một ngón;
  freestanding, không libc/heap/syscall, dùng từ ABI v6.
- **Simulator:** `--touches x,y,pressed[,pointer];...` nhận pointer id tuỳ chọn
  (0..255; mặc định 0) và `deliver_touch` đưa `code` = pointer id;
  `qeaf-run-host` `QEAF_TEST_TOUCHES` cũng nhận pointer id thứ tư.
- **Mẫu & tài liệu:** `examples/multitouch-qeapp-native` (hiển thị pointer,
  pan, scale %, góc xoay, vẽ vị trí ngón), `docs/MULTITOUCH.md`, cập nhật
  `docs/VM.md`, `docs/README.md`.
- **Kiểm thử:** `product/vqeafengine/test_multitouch.py` (hook vào
  `run_windows.bat test`) — build x86_64 + arm64, package arm64 qua
  `validate --device violet`, chạy thật trên `qeaf-sim` với hai pointer: pinch
  scale tăng, xoay khác 0, pan một ngón và tap đúng một lần.

## Chỉ dùng `.vqg`: gỡ nốt đường script `.qeapp`/`.vqea` khỏi sản phẩm (2026-12-30)

- **IDE/overlay:** `product/vqeafengine/prepare_app.py` bỏ target `Build .vqea`
  và nhãn `Build .qeapp`/`Build .vqea`/`Validate .qeapp`; guard chặn các target cũ
  quay lại. `app/qeapp_runner.py` xoá `build_vqea`, `_vqea_output` và biến
  `VQEAF_VQEA_MAX_*`; chỉ build/run `.vqg`.
- **Gỡ file:** xoá `product/vqeafengine/vqea.py` và
  `product/vqeafengine/test_vqea.py`; `product/vqeafengine/verify.py` bỏ probe
  `.vqea`; `test_sdk.py` bỏ suite `test_vqea`; `run_windows.bat`,
  `build_release.ps1`, `build_release_portable.ps1` không còn gọi/stage
  `vqea.py`.
- **Script mẫu:** `examples/VQEAFStore/tools/build_vm.ps1`, `run_host.ps1`,
  `examples/vpnx95-qeapp-native/tools/build_vm.ps1` xuất `.vqg`.
- **Tài liệu, prompt, skill:** `README.md`, `docs/VQG_FORMAT.md`,
  `crates/README.md`, template README, `ai/prompts/*`,
  `ai/skills/qeafengine-agent/*`, `.agents/skills/qeafengine-agent/*` ghi `.vqg`
  là đầu ra duy nhất; xoá tham chiếu `vqea.py` đã gỡ và `docs/VQEA_FORMAT.md`
  đã xoá (trỏ `docs/VQG_FORMAT.md`); nêu rõ SDK chỉ còn đọc `.qeapp` cũ để
  chuyển bằng `qeaf vqg`.
- **Giữ nguyên có chủ đích:** `sdk/cli/vqea.py`, `crates/qeaf-vqea`, fixture
  tương thích và `--script` của SDK (chỉ công cụ cũ, không cài trên QEAF OS).
- **Kiểm chứng:** `py_compile` các file Python đã sửa OK; `prepare_app.py`
  overlay OK (chỉ còn target `.vqg`); `unittest` `TestEntryPointTests` +
  `SdkPresenceTests` OK. Chưa dựng lại MSI/IDE đóng gói.

## ABI v13 HTTP/HTTPS + REST + gRPC, ABI v14 Bluetooth (2026-12-30)

- **`framework/application_api/qeaf_api.h`:** thêm `qeaf_app_api_v13` (472 byte:
  `http_start/poll/status/header/read/close`, `grpc_call/poll/status/message/
  close`, quyền `net.internet`; tương đương OkHttp/Retrofit/HttpURLConnection/
  gRPC client) và `qeaf_app_api_v14` (544 byte: `bt_info`, `bt_scan_start/poll/
  stop`, `bt_open/state/send/recv/close`; tương đương BluetoothAdapter/
  BluetoothSocket). Prefix v2–v12 giữ nguyên byte.
- **`qeaf_native_abi.h`:** thêm `QEAF_PERM_BT_USE = 1u << 10` (`bt.use`) và
  import `qeaf_app_api_v13`/`qeaf_app_api_v14`; `qeaf_permissions.h` thêm
  `bt.use`, `gpu.use`, `audio.*` vào catalog.
- **Wrapper C mới:** `qeaf_web.h` (OkHttp/HttpURLConnection), `qeaf_rest.h`
  (Retrofit: base URL + path + query + Bearer), `qeaf_grpc.h` (gRPC unary),
  `qeaf_bluetooth.h` (BluetoothAdapter/BluetoothSocket).
- **Windows host port (`sdk/simulator/win32`):** `qeaf_services.inc` hiện thực
  v13 bằng WinHTTP (HTTP/HTTPS, redirect, TLS mặc định, gRPC HTTP/2 qua TLS,
  worker thread Win32) và v14 bằng Winsock `AF_BTH`/`RFCOMM` + NS_BTH lookup;
  bảng v10–v12 có slot stub trả `*_ERR_GENERIC`; `qen_loader.c`/`qeaf-run.c`
  nhận ABI 10..14; `build.ps1` liên kết thêm `-lwinhttp`.
- **SDK:** `qen.py`, `package.py`, `qeaf.py`, `qecompile.py`, `qenrust.py`,
  `qeaf-format` (`manifest.rs`, `qen.rs`), `qeaf-pack` chấp nhận ABI 2..14;
  `KNOWN_PERMISSIONS` thêm `audio.playback`, `audio.capture`, `gpu.use`,
  `bt.use`.
- **Mẫu & tài liệu:** `examples/abi13-http-qeapp-native`,
  `examples/abi14-bluetooth-qeapp-native`, `docs/ABI_V13.md`,
  `docs/ABI_V14.md`; cập nhật `docs/NETWORK.md`, `docs/PERMISSIONS.md`,
  `docs/README.md`.
- **Kiểm chứng:** dựng lại `qeaf-run-host.exe`/`qeaf-sim.exe`; chạy probe v13
  với HTTP server loopback (`V13-GET 200 hello-abi13`, `V13-REST 200`,
  `V13-REFUSED -7`, `V13-GRPC-NET -7`) và bỏ `net.internet` (`-2`); chạy probe
  v14 trên máy không có radio (`V14-SCAN -8`, lỗi tham số `-3`).
- **Rust SDK (`sdk/rust/src/api.rs`):** thêm `ApiV11`–`ApiV14` và raw struct
  tương ứng (368/384/472/544 byte), `audio_*`, `gpu_info`, `gpu_fill_test`,
  `http_*`, `grpc_*`, `bt_*`, các hằng lỗi HTTP/gRPC/BT và quyền
  `ui.overlay`, `audio.*`, `gpu.use`, `bt.use`.
- **Sửa lỗi v13:** `grpc_poll` trả `QEAF_GRPC_ERR_AGAIN (-5)` khi chờ để
  message rỗng không bị coi là đang chờ; response HTTP khác 200 được ánh xạ
  sang grpc-status thay vì parse khung gRPC (trả `-9` sai). Bổ sung mã lỗi
  chứng chỉ WinHTTP vào `-8`. Kiểm chứng HTTPS thật (`example.com` 200),
  TLS tự ký (`-8`), HTTP 404 của endpoint HTTPS cho `grpc-status 12`; chưa
  kiểm chứng được parse khung/trailer với server gRPC thật (endpoint công
  khai bị chặn hoặc lỗi TLS).

## Tài liệu: `.vqg` là định dạng gói duy nhất (2026-12-28)

- **Tài liệu người dùng:** `README.md`, `docs/README.md`, `sdk/cli/README.md`,
  `docs/OS_ALIGNMENT.md`, `docs/SIGNING.md`, `docs/VM.md`, docs ABI/component,
  README của template/example và hướng dẫn skill đều chuyển sang `.vqg`;
  loại bỏ mô tả `.qeapp`/`.vqea` khỏi đường phát hành (chỉ còn ghi chú script
  `.qe` v1 lịch sử dùng `--script` và lệnh chuyển `qeaf vqg`).
- **Đặc tả mới `docs/VQG_FORMAT.md`:** bố cục ZIP, manifest format_version 2,
  ABI 2..11, `SIGNATURE` HMAC-SHA256, `PUBLISHER.SIG` Ed25519 và lệnh
  build/validate/inspect. Xoá `docs/VQEA_FORMAT.md` và
  `docs/VQEA_OS_PARSER_PLAN.md`.
- **Tài liệu trong IDE:** topic `.vqea` thay bằng topic `.vqg`
  (`app/documentation_content.py`, `app/widgets/documentation_page.py`).

## Build `.vqg` cài trên QEAF OS — `create` mặc định native, ABI 2..11, `--output` (2026-12-27)

- **CLI `qeaf.py`:** `create` không cờ mặc định tạo dự án **native C** (`hello-qeapp-native`,
  `format_version: 2`, ABI v6, `arm64`) build ra `.vqg`; script `.qe` v1 cũ chỉ tạo khi chỉ
  định `--script` và build ra `<tên>.qeapp` kèm thông báo rõ là không cài bằng `nova-package`.
  `build`/`package` thêm `-o` / `--output` (yêu cầu một `--config` đơn, tự tạo thư mục cha và
  thay tệp nguyên tử cùng ổ đĩa).
- **ABI thiết bị 2..11 thống nhất** (`qeaf.py`, `sdk/qeapp/package.py`, `qecompile.py`,
  `qenrust.py`, và Rust `qeaf-format` `manifest.rs`/`qen.rs`/`import_by_abi` + `qeaf-pack`):
  chấp nhận ABI 11 (trước chỉ 2..10) và chặn ABI 12 mà `nova-package` từ chối (`ABI_UNSUPPORTED`).
- **Rust `vqeaf package`** (`crates/qeaf-pack`): mặc định ghi `build/<config>/<name>.vqg`
  thay `.qeapp`; help `vqeaf` (`crates/qeaf-cli`) cập nhật `.vqg/.qeapp` và ABI `2..11`.
- **IDE PySide6:** nút **Build .vqg**, **Validate .vqg** (kèm kiểm `--device violet` cho gói
  native arm64), `package_path` trả `.vqg` (native) hoặc `.qeapp` (script v1), mô tả template
  và cửa sổ Tạo dự án ưu tiên native `.vqg` (script v1 ghi rõ không cài QEAF OS); cập nhật
  trang tài liệu trong IDE và `prepare_app.py` (anchor patch khớp 100%).
- **Tài liệu & kiểm thử:** bổ sung quy trình lập trình → build `.vqg` → validate → ký publisher
  → cài QEAF OS trong `README.md`, `sdk/cli/README.md`, template README; thêm
  `VqgDeveloperWorkflowTests` (create mặc định, ABI 11 end-to-end / chặn ABI 12, `-o`, `--script`)
  và sửa kỳ vọng `.qeapp` cũ. Xác minh thực nghiệm: 188 test Python OK, `cargo test --locked
  --workspace` OK, `prepare_app.py` overlay OK, container writer 162 assert OK; 4 gói `.vqg`
  (C v6, Rust v6 qua `qeaf.py` và qua `vqeaf package`, C ABI 11) đều qua verifier thật
  `nova-package` và chạy thành công trên `qeaf-run` EL0 bare-metal dưới `qemu-aarch64`
  (`create+start ok`, `rc=0`).

## VQEAF Container Format v1.0 — Phase 7 header mirror, docs, bộ kiểm tổng (2026-12-23)

- **Header dùng chung:** `framework/application_api/qeaf_container.h` thêm hằng số
  chính thức cho chữ ký và delta (`QEAF_CONTAINER_SIGNATURE_ENTRY`,
  `QEAF_CONTAINER_DELTA_ENTRY`, `QEAF_CONTAINER_DELTA_ALGORITHM`,
  `QEAF_CONTAINER_PATCH_MAGIC/_VERSION/_HEADER_SIZE/_OP_SIZE/_LIMIT`); bản mirror
  ở LinuxViolet `tools/qeaf/include/` giống từng byte.
- **`crates/qeaf-format/tests/header_parity.rs` (mới, 5 test):** parse chính tệp
  header C và so magic, kích thước, `FLAG_*`, offset header/trailer, hằng chữ
  ký–patch với hằng số Rust; khi tìm thấy checkout LinuxViolet
  (`QEAF_VIOLET_HEADER` hoặc mặc định) thì khẳng định bản mirror byte-identical —
  lệch header là test fail.
- **README:** thêm mục "Hộp VQEAF Container Format v1.0" (ví dụ `qeaf container
  --sign-key` / `--delta-from`, vị trí `crates/qeaf-format` + `qeaf-sign` +
  `sdk/qeapp/*`, writer opt-in) và hai lệnh kiểm thử mới.
- **Kiểm thử tổng** (chạy từ LinuxViolet `tools/qeaf/test-all.sh`): `cargo test
  --workspace` 16 suite (gồm `header_parity` và 43 test container), writer golden
  `test_container_writer.py` 162 assert, `qeaf validate` cho arm64/x86_64 cả hai
  layout, cùng toàn bộ gate thiết bị và render snapshot arm64 dưới qemu.

## VQEAF Container Format v1.0 — Phase 6 chữ ký Ed25519 + delta patch (2026-12-23)

- **`crates/qeaf-sign/src/ed25519.rs` (mới):** SHA-512 + verify Ed25519 thuần
  Rust (RFC 8032 §5.1.7, số học 16 limb `i64`, không thêm crate nào), từ chối
  `S` không chuẩn tắc và key không nằm trên đường cong; test bằng vector
  RFC 8032 TEST 1/2/3 + RFC 6234 SHA-512.
- **`crates/qeaf-format/src/container.rs`:** `Signature`/`Delta` struct,
  `Container::signature()`, `Container::delta()`, `is_signed()`, `is_delta()`,
  `apply_delta(&base)`, `apply_patch(base, patch)`; mã lỗi mới `E_SIGNATURE`,
  `E_DELTA`. `archive_sha256_excluding()` coi 64 B slot chữ ký là 0 khi băm
  (chữ ký không phủ được chính nó), nên manifest được parse trước bước kiểm
  digest khi `FLAG_SIGNED`; container không ký giữ nguyên thứ tự kiểm cũ. Sai
  chữ ký, `FLAG_SIGNED` thiếu/không có `signature` block, scheme lạ, `base_sha256`
  thiếu khi `FLAG_DELTA`, delta áp lên sai base hoặc patch hỏng đều bị từ chối.
- **`sdk/qeapp/container.py`:** `build_container(..., sign_secret=…)` tạo slot
  `signature/ed25519.sig` (64 B) rỗng, tính digest, ký bằng
  `sdk/qeapp/publisher.py`, rồi mới ghi chữ ký vào slot và đặt `FLAG_SIGNED`;
  `make_patch()`/`apply_patch()`/`build_delta_container()`/
  `apply_delta_container()` cho định dạng `copy-range/1` (`"VQDP"`, op copy từ
  base hoặc literal); `read_container()` xác thực Ed25519 khi có trailer và trả
  `signature`/`delta` trong kết quả; entry chữ ký là entry duy nhất không khai
  báo `sha256`, và `validate_container()` bỏ kiểm entrypoint cho hộp delta.
- **`sdk/cli/qeaf.py`:** `qeaf container --sign-key <key.json>` ký hộp v1.0,
  `--delta-from <base>` ghi hộp delta (base được nâng lên v1.0 trong bộ nhớ nếu
  là ZIP cũ), in thêm `signed <fingerprint>` / `delta from <sha16>`.
- **Fixture/golden:** `generate_container_fixtures.py` sinh thêm
  `container_signed.qeapp`, `container_delta_base/target.vqea`,
  `container_delta.vqea` với Ed25519 deterministic (`SIGN_SECRET = bytes(range(32))`);
  `test_container_writer.py` thêm case "ed25519 signature", "delta patch",
  "signed and delta goldens" — **162 assert** xanh, gồm cả hộp vừa ký vừa delta.

## VQEAF Container Format v1.0 — Phase 2 Python writer + `qeaf validate` đọc cả hai (2026-12-23)

- **`sdk/qeapp/container.py` (mới):** writer/reader/validator của container v1.0.
  `build_container(kind, manifest, entries)` ghi header 64 B + manifest JSON/CBOR
  + payload (align 4096, tuỳ chọn 64) + trailer 64 B, tất định (manifest sort key,
  không timestamp) nên cùng input luôn ra cùng bytes/hash; `read_container()`
  kiểm magic, `header_crc32`, `format_major`, `type_id`, manifest (JSON hoặc CBOR
  tự giải mã), entry table, `trailer_crc32`/`payload_crc32`/`archive_sha256`;
  `validate_container()` trả danh sách lỗi kèm mã (`E_HEADER`, `E_MANIFEST`,
  `E_LAYOUT`, `E_ENTRY`, `E_TRAILER`, `E_INTEGRITY`, `E_TYPE`, `E_SPEC_MAJOR`);
  `build_manifest()`/`target_block()`/`variant()` dựng manifest `vqeaf/1.0` với
  `target`, `variants`, `profiles`; `from_zip_entries()` chuyển `.qeapp` ZIP cũ
  sang manifest v1.0.
- **`sdk/cli/qeaf.py`:** `validate`/`inspect` tự nhận magic `VQFA` (thêm
  `--allow-trailerless`), `validate` in `VQEAF container valid` cho tệp mới và
  giữ `QEAPP package valid` cho ZIP cũ; `qc device` bỏ qua kiểm tra layout ZIP khi
  gặp container; **verb mới `qeaf container <pkg>`** ghi `<name>-vqeaf1<ext>` từ
  package đã build, `--legacy` (alias `--container legacy`) ghi lại đúng layout
  ZIP cũ (byte-identical) để test tương thích; `--kind`, `--no-trailer`,
  `--output`.
- **`sdk/cli/vqea.py`:** `build --container v1` ghi `.vqea` dạng container v1.0
  (payload/manifest/SIGNATURE thành entry, trailer thêm `archive_sha256`), mặc
  định vẫn `zip`, `--legacy` là alias; `validate`/`preview` nhận cả hai layout.
- **Golden/determinism:** `crates/qeaf-format/tests/test_container_writer.py`
  (73 assert) so khớp **byte-for-byte** output writer với 3 golden
  `tests/fixtures/container_demo.qeapp` (md5 `6a50b633…`),
  `container_assets.vqea` CBOR (`c5a90608…`), `container_legacy.vqe`
  (`7439c5db…`), kiểm đọc lại, `build_manifest`, flags/alignment, tamper
  (header CRC, payload CRC, trailer CRC, sai extension), path traversal, cầu nối
  ZIP→v1.0 và CLI hai layout.
- Kiểm chứng thêm: `qeaf container` trên package thật
  `examples/abi8-os-services-qeapp-native/.../abi8-os-services-x86_64.qeapp`
  → 29374 B, 3 entry, `verified`, `qeaf validate` OK, và **parser Rust đọc lại
  đúng** (probe tạm, đã xoá); `--legacy` cho ra ZIP y nguyên và vẫn
  `QEAPP package valid`; `vqea build --container v1` trên cùng project → 28123 B,
  3 entry, `trust verified`; `cargo test -p qeaf-format` (17+33+14+10) và
  `qeaf-cli`/`qeaf-pack`/`qeaf-vqea` đều xanh.
- **Chưa làm:** `qeaf build` (qecompile) vẫn ghi ZIP — sẽ lật mặc định sau Phase 3
  khi loader thiết bị đọc được `VQFA`; ký Ed25519 + delta (Phase 6), profile/
  stream cài đặt (Phase 5); chưa commit.

## VQEAF Container Format v1.0 — Phase 0 header + Phase 1 Rust parser (2026-12-23)

- **`framework/application_api/qeaf_container.h` (mới, Phase 0):** header hợp
  đồng dùng chung cho `.qeapp`/`.vqea`/`.vqe` — magic `VQFA`/`VQFT`, `type_id`
  1/2/3, layout 64 B header + 64 B trailer (offset từng trường), `flags`,
  giới hạn manifest 1 MiB / depth 32, align payload 64↔4096, mã lỗi
  `E_*`/`SAI_*`, helper `qeaf_get_uNle`/`qeaf_put_uNle` (memcpy, đảo byte khi
  host big-endian), `header_pack/unpack`, `trailer_pack/unpack`. Mirror
  byte-for-byte trên LinuxViolet `tools/qeaf/include/` (đã có test
  `tools/qeaf/test-container.sh` bên đó).
- **`crates/qeaf-format/src/container.rs` (mới, Phase 1):**
  `Container::parse(&[u8])` / `parse_with(ParseOptions)` đọc header, kiểm
  `header_crc32`, `format_major`, `type_id`, manifest JSON hoặc CBOR, bảng
  entry (offset/size/sha256/`overlap`/path traversal/trùng path), trailer
  (`trailer_crc32`, `payload_crc32`, `archive_sha256` theo stream) và chế độ
  legacy. `ContainerError::code()` trả đúng token trong spec; `validate()`
  cùng dạng với `qen::validate`; `Archive/Entry` zero-copy trên buffer của
  caller.
- **`crates/qeaf-format/src/cbor.rs` (mới):** decoder CBOR tối giản (definite
  length, key text, không byte string, cấm key trùng, depth 32) trả
  `serde_json::Value` nên phần đọc manifest không phải phân nhánh theo encoding.
- **`crates/qeaf-sign`:** thêm `Sha256` streaming (`new/update/finish`) để hash
  `header(CRC=0) + manifest + payload` không cần nối buffer; `sha256()`
  chuyển sang dùng nó, vector NIST cũ vẫn xanh.
- **Không đổi API cũ:** `.qen` và `manifest` giữ nguyên; `qeaf-pack`,
  `qeaf-vqea`, `qeaf-cli` không phải sửa (chỉ thêm dependency một chiều
  `qeaf-format → qeaf-sign`).
- Kiểm chứng: `cargo test --workspace` xanh (17 lib + 33 container + 14
  manifest + 10 qen golden + CLI/pack/vqea); golden file
  `tests/fixtures/container_demo.qeapp`, `container_assets.vqea` (CBOR),
  `container_legacy.vqe` do `tests/generate_container_fixtures.py` sinh độc lập
  bằng `struct.pack`/`zlib`/`hashlib`; phủ CRC header sai, payload CRC sai,
  archive SHA sai, trailer CRC sai, trailer lệch cuối, tệp ngắn, manifest quá
  lớn/lồng sâu, entry chồng lấn/ngoài payload/path traversal/trùng path, sai
  `type_id`, `format_major` 2, `spec` 2.0, legacy fallback; clippy sạch cho
  phần mới.
- **Chưa làm (đúng phạm vi phase):** chưa nối `container` vào `qeaf validate`
  hay writer Python (Phase 2), chưa sửa loader C trên thiết bị (Phase 3), chưa
  đưa `qeaf_container.h` vào danh sách gói header-only `sdk/tools/vqe.py`
  (Phase 2).

## Responsive UI rollout: mẫu C, dự án Rust và presentation (2026-12-21)

- **`qeaf_responsive.h`:** thêm mô hình presentation (`qeaf_resp_present`,
  `qeaf_resp_present_inset`, `qeaf_resp_fullscreen_canvas`) cho FIT/FILL/STRETCH,
  và bộ điều khiển **dynamic resolution** (`qeaf_resp_dynamic_resolution`,
  `qeaf_resp_resolution_step`).
- **`examples/moments-qeapp-native`:** lưới preset lấy từ `LayoutMetrics`
  (6 cột, chip 100×80, margin/gap dp→px), page/preset giữ qua `qeaf_resp_reflow`,
  log metrics khi start.
- **Dự án `dungeon` (Rust):** thêm `src/responsive.rs` từ
  `org.vqeafengine.responsive`; framebuffer 180×390 được scale/offset theo canvas
  720×1560 và toạ độ chạm được map ngược theo scale thay vì hardcode 4×.
- **LinuxViolet + host Windows `qeaf_host.c`:** `canvas_view()` present
  full-bleed thay vì trừ status bar/home indicator, nên app 720×1560 phủ đúng
  1.5× lên panel 1080×2340. Thêm `qeaf_resp_full_rect()` và
  `qeaf_resp_edge_to_edge_rect()` để app vẽ edge-to-edge như app native
  (shell, browser, IoT), và `qeaf_resp_canvas_metrics()` để tách canvas px
  khỏi panel px (dùng panel px làm `dp_to_px` lớn 1.5× và gây tràn UI).
  Điện thoại cần build lại ROM và flash.
- Kiểm chứng: `test_responsive.py` 5 test; `dungeon` build x86_64 OK;
  `vqeafengine-responsive-0.1.0.vqe` verify OK.

## Responsive UI: content column, modal/nav policy & tích hợp Design Materials (2026-12-20)

- **`org.vqeafengine.responsive` (C + Rust):** `qeaf_responsive.h` thêm
  `qeaf_resp_rect_t`, `qeaf_resp_safe_rect`, `qeaf_resp_gutter_dp` (16/24/32
  dp), `qeaf_resp_content_rect` (cột nội dung căn giữa, mặc định kẹp 840 dp),
  `qeaf_resp_grid_cell`, `qeaf_resp_nav_mode`/`_nav_mode_name` (bottom bar 56
  dp cho compact, rail 80 dp cho medium/expanded), `qeaf_resp_modal_width_dp`
  (560/640 dp), `qeaf_resp_dialog_rect`, `qeaf_resp_ime_inset_dp`/
  `_ime_visible` (thêm trường `ime_dp` vào metrics). Kẹp gap âm và chặn tràn
  trong `qeaf_resp_columns`/`_cell_w`. Thêm bản Rust `no_std`
  `libs/responsive/rust/responsive.rs` (`src/responsive.rs` trong gói) với
  cùng API `update`, `content_rect`, `dialog_rect`, `nav_mode`, `grid_cell`,
  `frame_*`…; object tối ưu không còn symbol panic.
- **`org.vqeafengine.design-materials` (C + Rust):** phụ thuộc thêm
  `org.vqeafengine.responsive`. Thêm `qeaf_dm_responsive_t` /
  `qeaf_dm_responsive_from_metrics` / `_from_canvas` (margin 32/48/64 px,
  gutter 16/24/32 px, content column căn giữa có trừ bottom bar/rail 112 px,
  max width 1040/1240 px), `qeaf_dm_responsive_columns`, `_cell_rect`,
  `_dialog_rect` (cap 640/760 px), `_nav_rect`, `_responsive_button_metrics`
  (mobile medium 96/40/40/28, tablet giữ 88/48/40/32, expanded 96/48/40/32).
  Thêm `qeaf_dm_draw_nav_rail`/`qeaf_dm_nav_rail_hit` (rail dọc cho
  medium/expanded), `qeaf_dm_draw_button_metrics`/`_icon_button_metrics`; bản
  Rust có `Responsive`, `draw_nav_rail`, `nav_rail_hit`,
  `draw_button_metrics`/`draw_icon_button_metrics`.
- **Kiểm chứng:** `test_responsive.py` (probe C mới cho safe/content/grid
  cell/dialog/nav/IME, compile freestanding 2 target, kiểm tra Rust port);
  `vqe.py pack` 49 gói; `test_vqe_packages.py` cập nhật dependency/source
  responsive + smoke bundle kiểm responsive phone/landscape; Rust object kiểm
  tra không có panic symbol; C header qua `-Wall -Wextra -Werror`.
- **Tài liệu:** `docs/RESPONSIVE.md`, `docs/DESIGN_MATERIALS.md`, `docs/VQE.md`,
  `docs/README.md`.

## Design Materials `.vqe` — bộ token & thành phần UI từ ảnh tham khảo (2026-12-20)

- **Thư viện mới:** `org.vqeafengine.design-materials` (`kind: header`,
  `0.1.0`, file `vqeafengine-design-materials-0.1.0.vqe`), dựng từ bộ ảnh
  tham khảo `C:\Users\doxuanhop\Downloads\design-materials` (typography,
  button types/states/sizes, FAB, search bar, navbar, chat list, radio, toggle,
  segmented control, progress, snackbar/toast, delete modal, chip/badge,
  soft/neumorphism, pagination). Gồm `framework/application_api/
  qeaf_design_materials.h` (C11 header-only), `libs/design-materials/rust/
  design_materials.rs` (Rust `no_std`), `docs/DESIGN_MATERIALS.md`; phụ thuộc
  `org.vqeafengine.qeaf`.
- **API:** theme light/dark/neutral + palette; thang typography
  display/headline/title/body/label/caption/micro có `qeaf_dm_type_scaled`
  theo `qeaf_font_scale_percent` (85–150); spacing 4–64, radius, touch 44 dp;
  button 7 style × 4 state × 3 kích thước (64/88/104), icon button; FAB
  standard/mini/extended; checkbox; radio classic/background/contained; toggle
  material/soft; segmented; search bar + hit vùng; navbar standard/center-FAB;
  chat row + badge; chip; linear/slider/segmented/ring/dots/stepper/inline
  progress; snackbar 6 kind × 3 variant; dialog xác nhận xoá + hit; soft card;
  pagination; icon vector 22 glyph. Rust tương ứng `Gfx`/`TextHook`/`Theme`/
  `TypeScale` và cùng bộ hàm vẽ.
- **Font rule:** không nhúng/vẽ pixel font; chữ đi qua `qeaf_dm_text_t` /
  `TextHook` (outline font như `org.vqeafengine.fonts`/VQGraphies), fallback
  runtime chỉ khi không có hook; nhắc đọc `qeaf_font_scale_percent()` một lần.
- **Căn giữa text (sửa lỗi lệch dọc):** `qeaf_dm_text_top_center()` /
  `Gfx::text_top_center()` căn theo **cap-height box** với đúng metric
  `org.vqeafengine.fonts` (baseline `round(1.19*size)`, cap
  `round(0.70*size)`); mọi nút, FAB, segmented, search, navbar, radio, chip,
  badge, progress, snackbar, dialog, pagination dùng helper này nên chữ nằm
  chính giữa thay vì tụt xuống dưới. Hợp đồng hook trong docs/header ghi rõ
  metric thay cho quy ước cũ `size * 5/4`.
- **Đăng ký & kiểm chứng:** thêm spec `design-materials` trong
  `sdk/tools/vqe.py`; bundle `vqeafengine-libraries-0.1.0.vqe` tự chứa thêm
  payload (47 member, 49 gói tổng); cập nhật `docs/VQE.md`, `docs/README.md`,
  `ai/README.md`, `product/vqeafengine/test_vqe_packages.py` (fix `HEADER_IDS`,
  expected 49 gói/47 member, test riêng cho package) và `vqe_smoke.c`
  (include + kiểm token/metrics/hit-test). `vqe.py pack` OK 49 gói (gói mới 5
  entry); `list`/`verify`/`resolve` OK; C header compile `-Wall -Wextra -Werror`
  OK; Rust module compile với API stub OK.

## Font & cỡ chữ theo cài đặt OS LinuxViolet — cập nhật tài liệu, prompt & skill (2026-12-20)

- **Khế ước OS:** Cài đặt → Hiển thị → Tùy chỉnh hiển thị (và Trợ năng →
  Kích thước chữ) ghi `/opt/state/font_family` (0–3 Roboto/Montserrat/Ubuntu/
  DejaVu Mono), `font_scale` (70–200, preset 85/100/115/130/150),
  `font_weight` (0–2), `font_italic` (0/1); `display_scale` (85–130, preset
  100/110/120) chỉ là zoom bố cục shell. Nguồn sự thật:
  `D:\os-system\LinuxViolet\docs\fonts.md`.
- **QEAF:** ABI v8 chỉ truyền **cỡ chữ** qua `qeaf_font_scale_percent(api)`
  (đọc `/opt/state/font_scale`, kẹp 85–150, mặc định 100, v6/v7 trả 100; đọc
  một lần lúc khởi động); app nhân mọi cỡ chữ bằng
  `qeaf_fonts_scaled_size`/`fonts::scaled_size` hoặc tương đương. ABI v8/v9
  **chưa** expose `font_family`/`font_weight`/`font_italic`; `.qeapp` không
  đọc trực tiếp `/opt/state/font_*` và không tuyên bố đã theo các cài đặt đó.
  App native dùng `nv_text`/`nv_textw`/`shell_font` để toolkit tự áp scale +
  family/weight/italic, không nhân đôi, không áp `display_scale`.
- **Prompt/skill:** `ai/prompts/font-no-pixel-prompt.md` thêm mục “Theo cài đặt
  hệ điều hành LinuxViolet” (bảng state + QEAF/native + checklist);
  `.agents/skills/qeafengine-agent/{SKILL.md,PROMPT.md,SKILLS.md,
  references/font-rule.md,references/troubleshooting.md}` cập nhật rule 8,
  Recipe 7 (ví dụ `qeaf_fonts_scaled_size`), bảng state và troubleshooting;
  mirror `ai/skills/qeafengine-agent/` đã sync; đối ứng LinuxViolet
  `.agents/prompts/font-no-pixel-prompt.md`, `.opencode/skills/novalinux-ui/
  SKILL.md`, `docs/fonts.md`, `docs/ui-prompt.md`, `docs/ui.md`,
  `docs/clipboard.md`, `docs/README.md`.
- **Tài liệu VQEAFEngine:** `docs/FONTS.md` (mục cài đặt font OS + bảng state),
  `docs/OS_SERVICES_PROMPT.md`, `docs/OS_SERVICES.md` (mục 3 + giới hạn),
  `docs/FONTS_LIBRARY.md` (font scale là dịch vụ font duy nhất của ABI v8/v9),
  `docs/ABI_V8.md` (§5 + không thuộc phạm vi API), `docs/KEYBOARD_PROMPT.md`,
  `docs/README.md`.
- **Kiểm chứng:** đối chiếu hành vi với mã LinuxViolet (`nova-ui.c`,
  `shell_core.c`, `screens_system.c`, `screens_chrome.c`, `qeaf_host.c`,
  `qeaf_os_services.h`); grep 12 file tài liệu/skill; hash mirror skill và
  prompt hai repo khớp. Chỉ sửa tài liệu/prompt/skill, không đổi runtime,
  không build/flash; chưa commit/push.

## Quy tắc font mới: không dùng font pixel cho ứng dụng (2026-12-20)

- **Prompt bắt buộc:** `ai/prompts/font-no-pixel-prompt.md` — mặc định dùng font
  outline/TrueType cho UI ứng dụng; **không dùng font pixel/bitmap/dot-matrix/
  8×8/8×16 khi thiết kế**, trừ khi nhà phát triển yêu cầu rõ ràng (ghi phạm vi
  ngoại lệ vào README/changelog app). App phải thực sự render outline qua
  `org.vqeafengine.fonts` (`qeaf_fonts.h`) hoặc VQGraphies; chỉ đổi
  `manifest.font` không đủ vì runtime không đọc trường này, và không dùng
  framebuffer hash để chứng minh font.
- **Skill cập nhật:** `.agents/skills/qeafengine-agent/SKILL.md` (rule 8 +
  key reference), `PROMPT.md` (bullet font + quy tắc nghiệm thu font),
  `references/font-rule.md` (mới); mirror `ai/skills/qeafengine-agent/` đã sync.
- **Tài liệu:** cảnh báo quy tắc mới đầu `docs/FONTS.md`; index
  `docs/README.md` trỏ tới prompt.
- **Đối ứng LinuxViolet:** `.agents/prompts/font-no-pixel-prompt.md`,
  `.agents/README.md`, `.opencode/skills/novalinux-ui/SKILL.md`,
  `docs/ui-prompt.md`.
- **Kiểm chứng:** đọc chéo hai repo, xác nhận mirror; chỉ sửa prompt/tài liệu,
  không đổi mã runtime, không build/flash.

## Máy ảo VQEAF: cập nhật ảnh ROM VQE shell từ LinuxViolet (2026-12-19)

- Render lại `tools/shell/preview.sh` từ cây LinuxViolet hiện tại (shell mới có
  thêm `screens_phone.c` và `keypad_ui.c`); bộ 7 ảnh 720×1560 trong
  `product/vqeafengine/app_overlay/os_assets/screens/` được thay bằng bản mới
  (`apps`, `control`, `home`, `lock`, `recents`, `settings` từ PPM render
  19/12; `power` giữ render cũ vì `preview.sh` không xuất màn hình power).
- `prepare_app.py` stage đủ 7 PNG qua kiểm tra kích thước 720×1560.
- Bộ ảnh cũ được backup tại `tmp/rom_screens_backup_launcher_20261219`.
- Lưu ý: Máy ảo VQEAF hiển thị ảnh render của VQE shell, không boot
  `boot-novalinux.img`; ảnh boot mới nhất (`out/boot-novalinux.img`, 19/12) là
  để flash thiết bị.

## ESP-SDR — bản chuyển `dieron/esp-sdr-lilka` (2026-12-18)

- **`examples/esp-sdr-qeapp-native`** (mới): QEAPP native C freestanding ABI v8
  (`org.vqeaf.espsdr`, gói `espsdr`, 1.0.0) chuyển từ dieron/esp-sdr-lilka
  (GPL-3.0). Giữ nguyên DSP + điều khiển của `lilka_app.c`: FFT 1024 Hann tự
  viết, Welch 15 đoạn, trừ DC, notch DC/LO, nền bậc 25 làm trơn 0,08, thang
  65 dB, giữ đỉnh, waterfall 544 hàng × 720 cột (trung bình 3 khung, mã mức
  0..255, LUT theo thang), 27 preset, gain 60-70-80-AGC-10…, REF ±5 dB,
  span 80/40/16 MHz, dò ±1 MHz lặp 130 ms rồi 5 MHz, ổn định 150 ms / 400 ms.
  Giao diện dọc 720×1560: thanh tiêu đề (chip `MÔ PHỎNG I/Q`), tần số lớn,
  phổ + nhãn dB + kênh Wi-Fi, trục tần số, waterfall, 10 nút cảm ứng (chạm
  phổ/trục để dò thẳng), overlay danh sách preset 12 dòng/trang và bảng trợ
  giúp; font Roboto 4-bit (caption 18/body 24/title 32/display 52 chữ số) từ
  Google Fonts.
- **Nguồn dữ liệu:** thiết bị không có đường ADC-dump của radio Wi-Fi
  ESP32-S3 (ESPARGOS/esp-sdr) → `src/iqsim.c` tổng hợp snapshot 16 380 mẫu
  `uint32` đúng định dạng (I[0:9], −Q[10:19], gain[20:27]) từ bảng emitter
  cố định (13 kênh Wi-Fi, BLE 37/38/39, Zigbee, lò vi sóng, SiriusXM,
  Globalstar, QO-100, DECT, LTE/5G DL/UL) + nhiễu; mức ở gain 60: nền
  ≈ −62 dBFS, Wi-Fi mạnh ≈ −22 dBFS; gain 0,5 dB/mã; AGC 49..79. App ghi rõ
  trên UI và trong bảng Trợ giúp rằng đây là mô hình tín hiệu. `src/mathx.c`
  thay libm (sincos/log10f/pow10f/sqrtf/ceilf/roundf), `src/main.c` tự viết
  FFT radix-2.
- **Log/kiểm thử:** `esp-sdr: …` (`create`, `start`, `tuned`, `gain manual|
  agc`, `span`, `ref offset N top N`, `peak on|off`, `pause|resume`, `preset`,
  `menu open|close|page N`, `about open|close`, `tap tune N MHz`, `stats …`,
  `stop`). `tests/test_project.py` 11 test PASS (~21 s), thêm vào
  `run_windows.bat test` sau khối stryker. Lưu ý test: zig hằng-hoá các dòng
  log cố định (`tuned`, `gain manual`, `stats`…) thành immediate → marker
  trong module chỉ gồm literal còn trong rodata, còn lại kiểm bằng headless.
- **Gói:** `examples/esp-sdr-qeapp-native/build/releases/espsdr.qeapp`
  (x86_64 380 474 B, sha256 `f6cf476f…09eb824`) và `espsdr-arm64.qeapp`
  (arm64 421 910 B, sha256 `4e6f7a82…405088c`), `qeaf validate` OK. Docs:/n  `examples/esp-sdr-qeapp-native/README.md`, `docs/README.md` mục ví dụ.

## Fonts Showcase: chẩn đoán lỗi cài đặt ARCH_UNSUPPORTED trên thiết bị arm64 (2026-12-18)

- **Triệu chứng:** cài `fonts-showcase_gyxoda.qeapp` trên điện thoại báo
  `Không thể cài đặt` / `Mã lỗi: ARCH_UNSUPPORTED` — "Ứng dụng chỉ hỗ trợ kiến
  trúc x86_64; thiết bị này cần arm64"; app đã cài trước đó không bị thay đổi.
- **Nguyên nhân:** `examples/fonts-showcase-qeapp-native/manifest.json` khai báo
  `"architecture": ["x86_64"]` và entry `native/x86_64/app.qen` (module cho
  `qeaf-run-host.exe` trên Windows). Điện thoại LinuxViolet/Redmi Note 7 Pro là
  arm64 (aarch64) nên loader từ chối module x86_64 trước khi cài; không liên
  quan tới chữ ký, quyền hay nội dung app.
- **Cách sửa:** build lại với `--target arm64`; `qeaf build` ghi manifest
  `arm64` + `native/arm64/app.qen` vào trong gói mà không đổi manifest nguồn.
  Gói `fonts-showcase-arm64.qeapp` build thành công và `qeaf validate` báo
  `QEAPP package valid`. Gói x86_64 vẫn dùng cho simulator/`qeaf-run-host`.
- **Tài liệu:** `examples/fonts-showcase-qeapp-native/README.md` (mục cài đặt
  arm64), `docs/FONTS_LIBRARY.md`, và prompt
  `ai/prompts/fonts-showcase-arm64-install-prompt.md`.

## FPS Shooter mẫu và thư viện font 15 family (2026-12-18)

- **`examples/fps-shooter-qeapp-native`** (mới): FPS native ABI v8 phát triển đồ
  hoạ 3D bằng `qeaf_game3d.h` — target 360×780 RGB565 + depth `u16`, upscale 2×
  lên 720×1560; joystick ảo, nút FIRE/RELOAD/GRENADE/CROUCH; hitscan có
  line-of-sight, enemy AI theo sector, HUD (máu, đạn, kills, thời gian, minimap);
  hình học stream từ `assets/map.bin` bằng `read_file_part()` vào pool 3 slot LRU
  (`tools/gen_map.py` sinh asset). Test 6: index map, upscale 2×, streaming/evict
  4 sector, bắn giết enemy, và frame time (đo ~0,35 ms/frame).
- **Thư viện font còn 15 family** (thay vì 17): bỏ thêm Merriweather và
  JetBrains Mono để chừa chỗ dưới trần **8 MiB mỗi module** khi một app vừa dùng
  thư viện font vừa có code lớn (bản 17 family chiếm ~7,45 MB module). Bộ cuối:
  6 family gốc + Montserrat, TikTok Sans, Noto Sans Cuneiform, Be Vietnam Pro,
  Inter, Open Sans, Noto Sans, Oswald, Playfair Display (45 face logic ↔ 42 data
  face; blob 4 824 649 byte, base64 6 432 868 ký tự; charset 1669 code point).
  Ubuntu vẫn là mặc định, Roboto là fallback. FPS Shooter không nhúng thư viện
  font này (HUD dùng font 8×8 của ABI), nên module của nó chỉ ~22 KB.

## Scene FPS trong demo game3d (2026-12-18)

- `examples/game3d-qeapp-native` có thêm scene **FPS** thứ ba (nút FPS MODE):
  render nội bộ **360×780** RGB565 + **depth u16** (1/z, lớn = gần) rồi upscale
  2× lên canvas 720×1560 bằng `blit_pixels` từng hàng (h=2). Tường có texture
  thủ tục 32×32 (brick/metal/stone), camera yaw Q16.16, chiếu phối cảnh và
  z-test cho cả tường, sàn, trần.
- **Streaming mesh:** hình học không nằm trong module. `tools/gen_sectors.py`
  sinh `assets/sectors/sector_N.msh` (định dạng QMSH nhỏ, little-endian); app
  đọc sector chứa người chơi bằng `api->read_file()` (quyền `storage.read`),
  giữ pool 2 slot LRU, log `stream load N` / `stream evict N`. Module không
  tăng khi level tăng.
- **Đo thời gian frame:** test chạy 40 frame FPS trong `qeaf-sim`, trừ baseline
  khởi động và assert trung bình dưới ngân sách 30 fps (đo được ~0,5–1,2 ms/
  frame trên máy phát triển; in giá trị khi chạy test).
- Sửa test ISO cũ: `--touches` nhận toạ độ **panel** 1080×2340, không phải
  canvas 720×1560, nên tap SWITCH phải là `285,1357`.
- `test_demo.py`: 11 test (thêm upscale 2×, streaming/eviction, frame time).

## Nâng giới hạn module QEN lên 256 MiB (2026-12-18)

- **8 MiB không phải giới hạn phần cứng.** Nó là hằng của package reader/loader
  phía thiết bị (`QEAPP_NATIVE_MAX`, `QEN_MAX_MODULE`) và của simulator/SDK.
  LinuxViolet đã bỏ trần ở loader (`tools/qeaf/src/qen_loader.c` chỉ còn
  `UINT32_MAX`); image cũ vẫn còn `QEAPP_MAX_FILE` 2 MiB,
  `QEAPP_NATIVE_MAX` 8 MiB và trần 512 KiB cho entry deflate.
- Trong repo này: `sdk/simulator/win32/src/qen_loader.c` `QEN_MAX_MODULE`
  8 MiB → 256 MiB; `sdk/tools/sim_arena_bound.py` `DEVICE_BOUND` 8 MiB →
  256 MiB; `crates/qeaf-format/src/qen.rs` `MAX_MODULE_SIZE` 8 MiB → 256 MiB;
  `product/vqeafengine/test_sim_arena_bound.py` và các tài liệu hardcode 8 MiB
  được cập nhật.
- Build lại `qeaf-run-host.exe`/`qeaf-sim.exe` từ nguồn và đặt arena bound của
  `qeaf-sim.exe` thành 268435456 byte (`sim_arena_bound.py --set`). Sửa kèm lỗi
  giải nén trên Windows khi build lại host: `tar.exe` không còn bị quote ở đầu
  lệnh `cmd /c` (cmd strip mất dấu ngoặc làm tar trả về 1).
- Kiểm chứng: `test_sim_arena_bound` (6 test), `test_fonts` (7), fonts-showcase
  (6), `cargo test -p qeaf-format` (10).

## Ứng dụng mẫu StrykerApp — workbench kiểm thử xâm nhập (2026-12-18)

### Ứng dụng mẫu

- `examples/stryker-qeapp-native` — **StrykerApp** (C freestanding, ABI v8,
  `org.vqeaf.stryker`, quyền `ui.display` + `input.receive` + `storage.read`):
  bộ công cụ kiểm thử xâm nhập / đánh giá bảo mật cho thiết bị Debian ARM64
  (Nmap 7.94, Metasploit 6.4, Nuclei 3.2.7, Hydra 9.5, airodump-ng/wash/nmcli,
  x11vnc/ssh, mẫu curl/enum4linux-ng/ffuf/msfvenom/testssl.sh) trên giao diện
  cảm ứng 6 thẻ (Tổng quan, Quét, Wi-Fi, Exploit, Điều khiển, Tùy biến) ở
  canvas 720×1560, icon vẽ bằng primitive, chữ từ atlas Roboto 4-bit nhúng
  (Google Fonts, OFL; `tools/make_font.py`).
- **Trung thực về giới hạn:** ABI v6–v9 không có API chạy tiến trình, nên app
  sinh đúng dòng lệnh Debian ARM64 và sao chép vào clipboard qua
  `qeaf_clip_set_text()` (ABI v8, `qeaf_os_services.h`) để dán vào terminal;
  nút Chạy dùng bộ mô phỏng cục bộ có nhãn `MÔ PHỎNG CỤC BỘ` (`JOB_STEP_MS
  180`, console 8 dòng, finding tối đa 16, hoạt động 6), không mạng, không
  tiến trình, thuần xác định để kiểm thử headless.
- Tính năng: Quét (Nmap 5 preset / Nuclei 3 preset, xem trước lệnh, sao chép,
  dừng, chặn bận `stryker: busy`); Wi-Fi (5 mạng, 4 chế độ Quét mạng / Kiểm
  tra / WPS / Bắt tay, nhận xét rủi ro); Exploit Hub (6 module + lọc Tất
  cả/Exploit/Auxiliary, mô tả, payload, CVE, lệnh `msfconsole`); Điều khiển
  (bật/tắt + sao chép VNC/SSH, Hydra SSH/FTP/HTTP); Tùy biến (6 mẫu lệnh, bật
  tắt, thêm mẫu dần); bàn phím ảo sửa mục tiêu (chỉ áp dụng khi Xong, rỗng/huỷ
  có log riêng).
- Gói: `stryker.qeapp` (x86_64, 327 428 byte, `app.qen` 306 520 byte) và
  `stryker-arm64.qeapp` (arm64, 385 424 byte), cả hai qua `qeaf validate`.
- **Kiểm chứng:** `tests/test_project.py` 13 test qua (manifest/module ABI v8
  chỉ import `qeaf_app_api_v8`, nguồn sinh lệnh không có
  `system`/`popen`/`execv`/`fork`/`posix_spawn`, font/icon, gói release/debug,
  rebuild khi thiếu module, 8 test headless thật qua `qeaf-run-host`: điều
  hướng, Nmap/Nuclei, Wi-Fi, Exploit + lọc, VNC/SSH/Hydra, mẫu tùy biến, sao
  chép/bận/huỷ, bàn phím ảo). Ảnh chụp headless kiểm tra không tràn lề và bố
  cục từng thẻ.
- Tài liệu: `examples/stryker-qeapp-native/README.md`; `docs/README.md` thêm
  mục; `run_windows.bat test` chạy thêm bộ test này.

## Mở rộng thư viện Font, mặc định Ubuntu (2026-12-18)

- **Font mặc định khi phát triển ứng dụng chuyển từ Roboto sang Ubuntu**
  (`QEAF_FONTS_DEFAULT_FAMILY`, `DEFAULT_FONT_ID`, `"default": "ubuntu"` trong
  `fonts/font_catalog.json`, `KNOWN_FONTS`/`FONT_IDS`, template và fixture
  manifest). Roboto vẫn là **fallback** mặc định vì Ubuntu thiếu phần lớn glyph
  tiếng Việt có dấu; các family mới cũng fallback sang Roboto khi thiếu glyph.
- **17 family × 3 weight** thay vì 6: giữ 6 family gốc (index `0..5`), thêm
  Montserrat, TikTok Sans, Noto Sans Cuneiform và bộ tuyển chọn tiếng Việt
  (Be Vietnam Pro, Inter, Open Sans, Noto Sans, Oswald, Playfair Display,
  Merriweather, JetBrains Mono). Montserrat/TikTok Sans/… là variable font được
  tạo instance tĩnh 400/600/700; Noto Sans Cuneiform chỉ có Regular nên cả 3
  weight dùng chung một data face (51 face logic ↔ 48 data face).
- **Phủ Cuneiform:** bộ ký tự mở rộng lên **1669 code point**
  (`U+12000..U+1254F`); chỉ Noto Sans Cuneiform có 1234 glyph này. Rasterizer
  tăng giới hạn cho ký tự lớn: `EDGE_CAP 2048`, `CROSS_CAP 96`, `ROW_CAP 1280`.
- Dữ liệu nhúng: **5 321 356 byte nhị phân** (base64 **7 095 144 ký tự**) trong
  cả `qeaf_fonts.h` và `fonts.rs`; khi đó module QEN vẫn dưới giới hạn **8 MiB**
  của image cũ (simulator sau này được nâng lên 256 MiB). Danh mục được
  tuyển chọn có chủ ý: Google Fonts có 522 family hỗ trợ subset `vietnamese`,
  nhưng nhúng hết là vượt giới hạn module của image đó.
- Rasterizer dùng bộ đệm scratch `static` thay cho mảng trên stack: callback QEN
  có thể chạy trên stack nhỏ, và mảng edge 2048 phần tử từng làm app crash trên
  host. Hệ quả: rasterizer không tái nhập/không thread-safe (một luồng UI).
- Cập nhật `libs/fonts/generate.py` (charset Cuneiform, dedup data face),
  `fonts/font_catalog.json` + mirror trong `app/font_manager.py`,
  `app/widgets/ui_design_model.py`, `sdk/cli/qeaf.py`,
  `product/vqeafengine/patch_sdk_font.py`, `sdk/tools/vqe.py`,
  `docs/FONTS.md`, `docs/FONTS_LIBRARY.md`, `docs/README.md`, skill docs và
  ứng dụng mẫu `examples/fonts-showcase-qeapp-native` (phân trang 6 thẻ).
- **Kiểm chứng:** `product/vqeafengine/test_fonts.py` (7 test; probe C/Rust
  trùng khớp 102 trường hợp vẽ + Cuneiform/fallback/clamp/clip, blob C/Rust
  giống hệt), `test_ui_design.py` (84 test), test của fonts-showcase, và
  `test_vqe_packages.py` sau khi pack lại `.vqe`.

## Thư viện UI hệ điều hành NovaLinux `org.novalinux.*` (2026-12-18)

- **Đồng bộ từ LinuxViolet:** `libs/novalinux-osui/vqe/` chứa 5 gói `.vqe`
  `kind: component` (static archive arm64 + header C + source + docs) dựng từ
  `LinuxViolet/tools/ui-kit/` bằng `tools/vqe-os/vqe_os.py pack`:
  `novalinux-clipboard-0.1.0.vqe` (`org.novalinux.clipboard`),
  `novalinux-gesture-0.1.0.vqe` (`org.novalinux.gesture`),
  `novalinux-ui-0.1.0.vqe` (`org.novalinux.ui`, phụ thuộc gesture),
  `novalinux-statusbar-0.1.0.vqe` (`org.novalinux.statusbar`, phụ thuộc ui —
  status bar + % pin OCV + glyph/màu Material Icons dùng chung),
  `novalinux-keyboard-0.1.0.vqe` (`org.novalinux.keyboard`, phụ thuộc ui +
  clipboard), cùng bundle `novalinux-osui-0.1.0.vqe` (`org.novalinux.osui`).
- **Pack & bundle:** `sdk/tools/vqe.py pack` chép các gói từ
  `libs/novalinux-osui/vqe/` vào `dist/vqe/`, thêm 5 gói component vào bundle
  `vqeafengine-libraries-0.1.0.vqe` (30 payload), thêm vào `SHA256SUMS.txt` và
  verify consumer; xử lý bundle ngoài `org.vqeafengine` bằng probe header trong
  cây resolve. `libs/novalinux-osui/README.md` ghi quy trình đồng bộ.
- **Simulator Windows:** đồng bộ `nova-ui.h`, `nova-status.h` (tách khỏi
  `nova-ui.h`), `nova-kb.h/.c` (giữ `win_compat.h`), `nova-clipboard.h`,
  `nova-gesture.h`; `nova_stubs.c` bổ sung `nv_batt_glyph_cp`,
  `nv_batt_color`, `nv_sb_accent`; `qeaf_host.c`/`qeaf-run.c` include
  `nova-status.h`. Đã biên dịch + link `qeaf-sim.exe` (x86_64-windows-gnu,
  zig) thành công.
- **Kiểm chứng:** `vqe.py pack` 32 gói (6 gói NovaLinux + 26 QEAF) thành công;
  `product/vqeafengine/test_vqe_packages.py` 16/16 test qua (gồm test mới
  `test_novalinux_osui_packages_ship_components_and_bundle`); `verify`/`resolve`
  bundle OS trả 5 gói, 5 archive; resolve bundle tổng 30 gói, 10 lib.
- **Tài liệu:** `docs/VQE.md` cập nhật bảng gói/bundle 32 file, 30 payload;
  `sdk/simulator/win32/PORTING.md` ghi nguồn sync UI OS.

## Thư viện Font Google Fonts `vqeafengine-fonts` (2026-12-18)

- **Ngoại lệ nhúng font (có chủ ý):** runtime QEAF (LinuxViolet và `qeaf-sim`)
  chỉ vẽ face 8×8 ASCII, bỏ qua `manifest.font`. Thư viện font chuyên dụng này
  nhúng dữ liệu glyph trích trực tiếp từ 17 TTF Google Fonts trong `fonts/`
  (theo `fonts/font_catalog.json`), không dùng bitmap/pixel font tự chế; các thư
  viện khác vẫn tuân thủ quy tắc không nhúng font.
- `framework/application_api/qeaf_fonts.h` — C11 header-only: 6 family (Google
  Sans Flex, Roboto mặc định, Ubuntu, Kanit, Prompt, Bitcount Single) × 3
  weight (Regular/SemiBold/Bold), 309 code point (ASCII, Latin-1, tiếng Việt
  dựng sẵn, 22 dấu/tiền tệ bổ sung); style + fallback; thang kích thước đồng bộ
  theo cap height (`line_height`, `baseline`, `cap_height`, `scaled_size` cho
  font scale ABI v8); `measure`/`draw_text`; rasterizer outline TrueType
  quadratic và lưới chấm Bitcount (hợp 4×4 mẫu) bằng số nguyên, blend RGB565
  theo `style.background` rồi blit qua `api->blit_pixels`.
- `libs/fonts/rust/fonts.rs` — bản Rust `no_std` song song (`Style`, `measure`,
  `draw_text`, cùng hằng số/thuật toán, LLVM IR không còn đường panic).
- `libs/fonts/generate.py --stats` — sinh lại khối dữ liệu base64 trong cả hai
  bản nguồn từ TTF gốc (18 face × 309 code point = 976 031 byte nhị phân).
- **Kiểm chứng:** probe C (`zig cc -std=c11 -Wall -Wextra -Werror`) và probe
  Rust 36 trường hợp vẽ (6 family × 3 weight × size 24/48, chuỗi tiếng Việt +
  `₫` + em dash) cho `measure`/kết quả blit/bbox/hash canvas **trùng khớp từng
  dòng**, kèm fallback, kẹp size, clip, UTF-8; bản Rust biên dịch `no_std` cùng
  SDK thật. Bộ test cố định `product/vqeafengine/fonts_probe/` +
  `test_fonts.py` (7 test, gồm kiểm blob base64 C/Rust giống hệt nhau) và ứng
  dụng mẫu `examples/fonts-showcase-qeapp-native` (ABI v8, 6 family cùng
  logical size, chọn family/weight/size bằng chạm, snapshot headless PPM
  720×1560, test `test_project.py` 6 test) đều qua và được thêm vào
  `run_windows.bat test`.
- Đóng gói `.vqe`: `vqeafengine-fonts-0.1.0.vqe` (`org.vqeafengine.fonts`,
  `kind: header`, phụ thuộc `qeaf`, kèm `src/fonts.rs`, `docs/FONTS_LIBRARY.md`)
  và bundle `vqeafengine-libraries-0.1.0.vqe` có 25 payload; cập nhật
  `sdk/tools/vqe.py`, `docs/VQE.md`, `docs/README.md`, `docs/FONTS.md`,
  `ai/README.md`, `docs/FONTS_LIBRARY.md`,
  `product/vqeafengine/test_vqe_packages.py` (26 gói, 25 thành viên bundle).

## Thư viện Volume HUD `vqeafengine-volume` (2026-12-18)

- **LinuxViolet (nguồn tham chiếu, không sửa OS):** port state machine
  `nv_volume_*` (`tools/ui-kit/nova-ui.c`) và `rootfs-overlay/usr/bin/volume-set`
  thành thư viện `volume`. LinuxViolet không có parser WebVTT/TTF cho âm lượng
  (WebVTT chỉ có trong header FFmpeg vendored, TTF do `stb_truetype` xử lý ở UI
  kit) nên hệ volume của OS là chuẩn; chữ trong HUD đi qua hook renderer — thư
  viện không nhúng font, app dùng typeface thật từ Google Fonts (VQEAFEngine có
  sẵn Roboto, OFL), không dùng font pixel.
- `framework/application_api/qeaf_volume.h` — C11 header-only: 3 luồng
  media/call/alarm 0..100, 7 khoá `/opt/state` + `call_active`, phím 114/115
  (±10, giữ 400 ms rồi lặp 80 ms, lặp chỉ ghi nhớ, nhả mới áp dụng),
  mute/DND với `volume_prev`/`volume_call_prev`, hẹn giờ 1600/4000 ms, hình học
  HUD (`u = min(w,h)/360`), chạm/kéo/thả, vẽ RGB565 qua `qeaf_vol_renderer_t`;
  hook host cho lưu trữ, `apply` (volume-set), `call_active` và đồng hồ.
- `libs/volume/rust/volume.rs` — bản Rust `no_std` tự chứa (`Host`, `Renderer`,
  `Volume`, hàm hình học tự do), cùng hằng số và hành vi với bản C.
- `product/vqeafengine/volume_probe/{probe.c,harness.rs}` +
  `product/vqeafengine/test_volume.py` — cùng kịch bản 147 check trên hai bản;
  trace C và Rust trùng nhau từng dòng (log `apply` + hash vẽ FNV-1a của 6 cảnh),
  C ALL PASS / Rust ALL PASS; kiểm tra tĩnh header-only và Rust không panic,
  không font nhúng.
- Đóng gói `.vqe`: `vqeafengine-volume-0.1.0.vqe` (`org.vqeafengine.volume`,
  `kind: header`, phụ thuộc `qeaf`, kèm `src/volume.rs`, `docs/VOLUME.md`) và
  bundle `vqeafengine-libraries-0.1.0.vqe` có 24 payload; cập nhật
  `sdk/tools/vqe.py`, `docs/VQE.md`, `docs/README.md`, `docs/VOLUME.md`,
  `product/vqeafengine/test_vqe_packages.py` (25 gói, 24 thành viên bundle) và
  `run_windows.bat test` (chạy thêm `test_volume.py`).

## Ứng dụng mẫu Playlist Player dùng `vqeafengine-plyr` (2026-12-18)

### Ứng dụng mẫu

- `examples/plyr-playlist-qeapp-native` — **Playlist Player** (C freestanding, ABI
  v7, quyền `ui.display` + `input.receive` + `storage.read`): dùng
  `vqeafengine-plyr-0.1.0.vqe` (`org.vqeafengine.plyr`, `qeaf_plyr.h`) làm máy
  trạng thái phát duy nhất (initialize/ready/play/pause/seek_to/forward/rewind/
  set_loop/set_speed_milli/phụ đề `vi`/`en`/quality 360p–720p/fullscreen/fail/
  next_event/format) và `qeaf_videoplayer.h` làm đầu ra giải mã QVF; `on_tick`
  (ABI v7) chạy đồng hồ theo `speed_milli`, ánh xạ sang chỉ số khung QVF, đẩy
  `TIME_UPDATED` mỗi 250 ms và `COMPLETE` tự chuyển clip. UI: thẻ video + badge/
  pill phụ đề, thanh tiến trình, 5 nút vận chuyển, 4 chip cài đặt, danh sách 3
  clip có thumbnail, footer chuỗi sự kiện; bố cục toàn màn hình riêng; thẻ lỗi
  trung thực theo `qeaf_videoplayer_note` → `qeaf_plyr_fail`.
- Tài nguyên sinh bằng script: `tools/make_clips.py` (3 clip QVF1 240×135 @ 12
  fps, 8/9/7 s, 96/108/84 khung), `tools/make_subtitles.py` (6 file WebVTT
  side-car vi/en), `tools/make_icon.py` (icon.rgba 64×64 + icon.png 256×256),
  `tools/make_font.py` (Roboto 4-bit phủ tiếng Việt). Sửa `make_clips.py`: QVF
  ghi đúng thứ tự `[entry][khối LZ4]` từng khung mà `qeaf_videoplayer_open()`
  duyệt (trước đó ghi toàn bộ entry rồi mới tới payload → `BAD FRAME ENTRY`).
- `src/libc.c` cung cấp `memcpy`/`memset` tối thiểu vì bản sao `qeaf_plyr_event_t`
  212 byte hạ xuống `memcpy` trong module không libc.
- Gói: `plyr-playlist.qeapp` (x86_64) và `plyr-playlist-arm64.qeapp` (arm64), cả
  hai qua `qeaf validate`.
- **Kiểm chứng:** `tests/test_project.py` 7 test qua (manifest/module, nguồn gọi
  đủ API `qeaf_plyr_*`, layout QVF, gói release/debug, rebuild khi thiếu module,
  `.vqe` khớp `framework/application_api/qeaf_plyr.h`, chạy headless thật bằng
  `qeaf-run-host`: `COMPLETE` tự sang clip2 ở 8 s, pause, phụ đề, fullscreen,
  loop). Ảnh chụp headless: tốc độ 1.5× sau 40 tick trùng khung với 1× sau 60
  tick; loop sau 9,5 s trùng khung với 1,5 s; thẻ lỗi hiện đúng khi clip1 hỏng.
- Tài liệu: `examples/plyr-playlist-qeapp-native/README.md`, mục "Ứng dụng mẫu"
  trong `docs/PLYR.md`; `run_windows.bat test` chạy thêm bộ test này.

## Xác thực gói trên thiết bị, policy cài đặt kiểu Android (2026-12-17, 19:36 UTC+7)

- **LinuxViolet (OS):** thêm `/usr/bin/qeaf-verify` (C static, `tools/qeaf/src/
  qeaf-verify.c` + `qeaf_crypto.c`) — kiểm ZIP an toàn, HMAC-SHA256 `SIGNATURE`
  bắt buộc, Ed25519 `PUBLISHER.SIG` (nếu có), manifest/id/version/entry/icon/
  arch/ABI/quyền và module `.qen`; `.vqea` kiểm HMAC outer + `package.size/
  sha256` rồi verify inner `.qeapp`. `qeaf-install` gọi verifier trước khi giải
  nén, lưu `.qeaf-install` metadata, chặn hạ version (`VERSION_DOWNGRADE`, trừ
  `--allow-downgrade`) và chặn đổi publisher fingerprint (`SIGNATURE_MISMATCH`);
  gói x86_64 bị từ chối ngay `ARCH_UNSUPPORTED`. Files/Browser hiện trang
  xác minh/cài đặt và **màn hình lỗi** (mã lỗi + thông báo + Thử lại/Đóng).
  Module `.qen` không còn trần 8 MiB; `qeaf-install` không giới hạn size/entry.
- **VQEAFEngine:** `sdk/compiler/qen.py` bỏ trần `MAX_MODULE_SIZE` 8 MiB
  (`0xFFFFFFFF` theo field uint32); `sdk/qeapp/device.py` mirror đầy đủ kiểm
  tra mới (HMAC/Ed25519, ZIP hygiene, manifest, arch arm64, module `.qen`,
  ABI khớp manifest) để `qeaf validate --device violet` bắt sớm gói sẽ bị máy
  từ chối. Cập nhật `docs/SIGNING.md`, `docs/OS_ALIGNMENT.md`,
  `docs/VQEA_FORMAT.md`, `docs/ARM64.md`, `docs/README.md`, `sdk/cli/README.md`,
  docstring `sdk/qeapp/package.py`/`publisher.py`, prompt và skill
  `qeafengine-agent`: máy xác thực chữ ký số (HMAC + Ed25519) trước khi cài,
  không mã hóa payload (giống APK Android).
- **Kiểm chứng:** verifier host khớp RFC 8032 vector 1; gói arm64 ký
  HMAC+Ed25519 (pub key Python) verify OK; gói không chữ ký → `SIGNATURE_MISSING`;
  sửa manifest → `SIGNATURE_INVALID`; gói x86_64 → `ARCH_UNSUPPORTED`; cài lại
  cùng publisher nâng version OK; khác publisher → `SIGNATURE_MISMATCH`; hạ
  version → `VERSION_DOWNGRADE`.

## Thư viện thông báo pop-up (2026-12-17)

### Thư viện / gói `.vqe`

- `libs/popup-notify/rust/popup_notify.rs`: thư viện Rust `no_std` (ABI v7) gồm
  `NoticeCenter` (tối đa 4 thông báo), 4 loại `Kind` (Info/Success/Warning/Error)
  với bảng màu tonal, vòng đời Entering → Showing (thanh đếm ngược) → Leaving,
  xếp chồng trên/dưới, word-wrap tham lam tối đa 3 dòng, chạm để đóng, blend
  RGB565 số nguyên có dấu, chuỗi inline UTF-8 cắt theo biên ký tự; chữ vẽ qua
  `TextHook` (không nhúng font, không dùng font pixel).
- `framework/application_api/qeaf_popup_notify.h`: bản C11 header-only song song
  (`qeaf_pn_*`), biên dịch sạch với `zig cc -Wall -Wextra`.
- `docs/POPUP_NOTIFY.md`: tài liệu thư viện (bảng màu, API C/Rust, font, giới hạn).
- `sdk/tools/vqe.py`: đăng ký `spec("popup-notify", ...)` → `pack` sinh
  `dist/vqe/vqeafengine-popup-notify-0.1.0.vqe` (header + `src/popup_notify.rs` +
  docs) và thêm vào bundle `org.vqeafengine`.

### Ví dụ

- `examples/popup-notify-qeapp-rust/`: QEAPP Rust ABI v7 dùng thư viện; màn hình
  demo push 4 loại, sticky, đổi vị trí trên/dưới, show all, chạm thẻ để đóng;
  Roboto Regular/Bold (Google Fonts, OFL 1.1) nhúng offline bằng
  `tools/gen_font.py` (4-bit alpha) và nối vào thư viện qua `TextHook`
  (`src/popup_font.rs`); icon 64×64 BGRA sinh bằng `tools/make_icon.py`; test
  release/debug/arm64 trong `tests/test_project.py`.
- `product/vqeafengine/test_vqe_packages.py`, `docs/VQE.md`, `docs/README.md`,
  `docs/RUST_LIBRARIES.md`: cập nhật số gói/thành viên bundle và liên kết tài liệu.

## Thư viện Rust + đóng gói `.vqe` — tài liệu và prompt (2026-12-17)

### Tài liệu / prompt

- `docs/RUST_LIBRARIES.md`: quy ước cho mọi thư viện mới hoặc cập nhật — code
  Rust `no_std` tại `libs/<tên>/rust/<tên>.rs`, header C tại
  `framework/application_api/qeaf_<tên>.h`, docs `docs/<TÊN>.md`, đăng ký một
  `spec(...)` trong `framework_specs()` của `sdk/tools/vqe.py` (dùng `extra_copy`
  để gói kèm nguồn Rust), rồi `sdk/tools/vqe.py pack` sinh
  `dist/vqe/vqeafengine-<tên>-0.1.0.vqe` (`kind: "header"`) và tự thêm vào
  bundle `org.vqeafengine` y như VQGraphies. Kèm quy tắc Rust không panic, chọn
  ABI thấp nhất đủ dùng, không nhúng font dạng pixel (text qua hook font Google
  Fonts), quy trình tạo mới/cập nhật, lệnh kiểm chứng và bảng lỗi thường gặp.
- `ai/prompts/rust-library-vqe-prompt.md`: prompt dán nguyên văn (điền
  `<TÊN_THƯ_VIỆN>` và `[TẠO MỚI | CẬP NHẬT]`) giao việc tạo/cập nhật thư viện
  Rust, bắt buộc đóng gói lại `.vqe` và tự kiểm chứng.
- `ai/README.md`, `docs/README.md`, `docs/VQE.md`,
  `ai/skills/qeafengine-agent/SKILL.md` (+ bản mirror `.agents/`): trỏ tới tài
  liệu và prompt mới.
- `sdk/tools/vqe.py`: đóng gói `button-effects` (`qeaf_button_effects.h` +
  `src/effects.rs`), `pack` sinh 16 gói `.vqe` + bundle chứa đủ 15 payload.

## Bỏ giới hạn dung lượng khi build `.qeapp` (2026-12-17)

### SDK / compiler

- `sdk/qeapp/package.py`, `sdk/compiler/qecompile.py`: trần kích thước gói và
  số entry mặc định đổi từ `512 KiB` / `32` thành `QEAPP_HARD_CEILING` (4 GiB —
  trần cứng chống zip bomb, thực tế là không giới hạn). Dự án build ra `.qeapp`
  không còn bị chặn dung lượng/số entry; `VQEAF_QEAPP_MAX_BYTES` /
  `VQEAF_QEAPP_MAX_ENTRIES` vẫn đặt được ngân sách nhỏ hơn khi cần (`0` = không
  trần), thông báo lỗi ghi rõ biến và giá trị.
- `sdk/qeapp/device.py`: `qeaf validate --device` bỏ kiểm tra 32 entry / 512 KiB
  (LinuxViolet `qeaf-install` chưa từng áp các con số này); vẫn kiểm manifest
  qua parser `sed`/`strstr`, entry < 128 byte, icon 64×64 BGRA, module arm64 và
  entry có trong gói. Bỏ hằng `MAX_ENTRIES`/`MAX_BYTES`.
- `product/vqeafengine/patch_sdk_limits.py`: bản vá SDK cũ (fallback cho
  checkout cũ) áp cùng mặc định không trần.
- Test `test_sdk.py`: +2 test — gói >512 KiB và >32 entry vẫn validate/qua
  device; đặt `VQEAF_QEAPP_MAX_BYTES` vẫn áp trần (68 test).

### Tài liệu / prompt

- `docs/OS_ALIGNMENT.md`, `docs/ARM64.md`, `docs/VQEA_FORMAT.md`,
  `docs/GAME_3D.md`, `docs/VQGRAPHIES.md`, `README.md`, `sdk/cli/README.md`,
  `sdk/templates/hello-qeapp/README.md`, `examples/doom-qeapp-native/README.md`:
  bỏ mô tả trần 512 KiB/32 entry, nêu rõ build phát triển không giới hạn dung
  lượng; cập nhật `qeaf-sim` ABI v9 / arena 8 MiB trong `docs/GAME_3D.md`.
- Prompt/skill: `ai/prompts/sdk-os-integration-prompt.md`,
  `ai/skills/qeafengine-agent/{PROMPT,SKILLS}.md`, `references/troubleshooting.md`
  và bản sao `.agents/skills/qeafengine-agent/*` — bỏ trần 512 KiB/32 entry,
  sửa `qeaf-sim.exe` ABI v6 → ABI v2–v9 (nguồn `sdk/simulator/win32`).

## Định dạng thư viện `.vqe` (2026-12-17)

### SDK / compiler

- `sdk/tools/vqe.py` (mới): bộ đóng gói/kiểm/giải `.vqe` (VQE format 1, theo
  `docs/VQE.md` của VQGraphies) — `pack`, `list`, `verify`, `extract`,
  `resolve [--repo]`, `verify_consumers`.
  - 5 lớp VQGraphies dựng lại từ `libs/vqgraphies` bằng `zig cc -target
    x86_64-windows-gnu` + `zig ar` (giữ id/tên file/bố cục upstream):
    `org.vqgraphies.engine|vqg|qeaf|amber|vqeabi` (`vqgraphies-*-0.2.0.vqe`).
  - 8 gói header-only `org.vqeafengine.*` (kind mới `header`, bản 0.1.0) từ
    `framework/application_api`: `qeaf`, `material`, `game2d`, `game3d`,
    `gamepad-ui`, `media`, `net`, `os-services`, khai báo phụ thuộc theo chuỗi
    `#include`.
  - Bundle `org.vqgraphies`→`org.vqeafengine`:
    `vqeafengine-libraries-0.1.0.vqe` chứa `README.md`, `docs/VQE.md`,
    `docs/VQGRAPHIES.md`, `examples/smoke.c` (`sdk/tools/vqe_smoke.c`) và 13
    `payload/*.vqe`; `dist/vqe/SHA256SUMS.txt`.
  - `pack` kiểm từng gói (checksum, schema, đường dẫn, thành viên bundle), rồi
    `resolve` từng gói vào cây tạm và biên dịch probe consumer bằng
    `zig cc -I tree/include`; kiểm `zig ar t` không rỗng.
- `sdk/cli/qeaf.py`: lệnh `qeaf vqe ...` chuyển nguyên tham số cho
  `sdk/tools/vqe.py` (`--help` đi thẳng tới đó).
- `sdk/tools/vqe_smoke.c` (mới): consumer mẫu của bundle — kiểm `vqg_version`,
  vẽ AMBER và đếm 6377 điểm amber, theme QEAF, VQEABI với bảng v6 giả + bảng
  v9 (net suy giảm `-1`), và helper của các gói header (game2d, game3d,
  gamepad-ui, storage, time).
- `product/vqeafengine/test_vqe_packages.py` (mới, 13 test): pack vào thư mục
  tạm, verify 14 gói + `SHA256SUMS.txt`, kiểm manifest/bundle, chống sửa byte
  / entry lạ / tên `../` / thiếu file, luật `header` không có lib, resolve gói
  header, resolve bundle + biên dịch & chạy `examples/smoke.c`; đã thêm vào
  `run_windows.bat`.
- Tài liệu: `docs/VQE.md` (mới, tiếng Việt), cập nhật `docs/VQGRAPHIES.md`,
  `docs/README.md`, `sdk/cli/README.md`, `libs/vqgraphies/VENDOR.md`.
  `dist/vqe/` được `.gitignore`.

## Simulator `qeaf-sim.exe` ABI v9 dựng từ nguồn (2026-12-17)

- `sdk/simulator/win32/src/qeaf_sim.c`: front-end `qeaf-sim` (ABI v2..v9), giữ
  CLI/báo cáo/`--ui` của binary cũ; giải nén `.qeapp` bằng `CreateProcessA`
  (`tar.exe`) thay `system()`; sửa cảnh báo biên dịch (`LoadCursorA`,
  `net_errno` unused).
- `sdk/simulator/qesim.py`: `find_zig` từ toolchain SDK, `CORE_SOURCES` đủ 6
  nguồn → `build_simulator()` dựng `qeaf-sim.exe` khi thiếu/cũ bằng zig và nâng
  trần arena 8 MiB; `build_host()`; `png`/`screenshot` giữ nguyên.
- `sdk/cli/qeaf.py`: `qeaf simulate` dựng simulator từ nguồn (không còn nhánh
  ABI 6/7), luôn báo ABI 9; fallback bản có sẵn khi thiếu nguồn.
- `build/qeapp-simulator/qeaf-sim.exe`: thay bằng bản ABI v9 dựng từ nguồn,
  trần module arena 8 MiB (`sim_arena_bound.py --raise`).
- Test: `product/vqeafengine/test_sdk.py` (`SimulatorAvailabilityTests` mới),
  `examples/abi7-…`, `examples/abi9-…` (echo server loopback),
  `examples/vqeabi-demo-…` chuyển từ "simulator từ chối" sang "simulator chạy
  v7/v9"; `sdk/simulator/win32/README.md`, `CHANGELOG.md` cập nhật.
- Tài liệu ABI/VM/OS/NETWORK/KEYBOARD/GAME cập nhật: simulator là ABI v2..v9
  (v8 clipboard trong bộ nhớ tiến trình, IME headless; socket Winsock thật).

## Tích hợp thư viện VQGraphies (2026-12-17)

### SDK / compiler

- `libs/vqgraphies/` (mới): bản sao VQGraphies 0.2.0 (include, src, engine,
  docs, rust/qeaf) kèm `VENDOR.md`; thư viện tìm theo thứ tự
  `VQEAF_VQGRAPHIES` → `libs/vqgraphies` → `D://os-system//LibraryS//VQGraphies`.
- `sdk/compiler/vqg.py` (mới): danh sách 13 nguồn freestanding (VQE, QEAF,
  VQEABI, lifecycle, `vqeabi_rt.c`), nhúng Montserrat thành
  `vqeabi_font_bytes`/`vqeabi_font_size`, kiểm tra phiên bản.
- `sdk/compiler/qecompile.py`: `packaging/package.json` nhận
  `"libraries": ["vqgraphies"]`; `validate_packaging` kiểm tra mảng/trùng/tên
  lạ; `compile_native(..., libraries=)` biên dịch thư viện (nới cảnh báo `-w`)
  + font + `src/*.c` của app (vẫn `-Wall -Wextra -Werror`) và thêm include
  VQGraphies; `native_compile_command(..., includes=, strict=)`.
- `sdk/cli/qeaf.py`: `qeaf create --vqgraphies` (ngụ ý native, ABI 9, quyền
  `net.internet`, template mới `sdk/templates/hello-qeapp-vqgraphies`);
  `create` giữ các khoá thêm của template trong `packaging/package.json`
  (trước đây ghi đè làm mất `libraries`); `qeaf doctor` in VQGraphies.
- `examples/vqeabi-demo-qeapp-native` (mới): trang QEAF trên VQEABI ABI 9,
  card/nút/nhãn, `vqeabi_net_resolve("localhost")` trong `on_frame`; build
  x86_64 + arm64 bằng `qeaf build`; test build/inspect/validate/simulator từ
  chối/chạy host (skip nếu không có WSL).
- `examples/filemanager-qeapp-native/build.py`, `probe/run_probe.py` dùng
  `find_vqgraphies()`; `examples/filemanager-qeapp-rust/Cargo.toml` trỏ crate
  `qeaf` sang `libs/vqgraphies/rust/qeaf`; workspace `Cargo.toml` loại trừ
  crate này.
- `product/vqeafengine/test_sdk.py`: thêm `VqGraphiesIntegrationTests` (4 test)
  — resolver, header trùng framework, validate `libraries`, create + build
  `--vqgraphies` (66 test SDK đều qua).
- Tài liệu: [docs/VQGRAPHIES.md](docs/VQGRAPHIES.md); cập nhật
  [docs/README.md](docs/README.md).

### VQGraphies (upstream `D://os-system//LibraryS//VQGraphies`)

- VQEABI lên ABI v9: `include/vqeabi/qeaf_api.h` + `qeaf_native_abi.h` đồng bộ
  framework; `VQEABI_ABI_MAX 9`; `vqeabi_has_v9()`; kiểm tra kích thước bảng
  v9 khi init; 6 wrapper `vqeabi_net_resolve/open/state/send/recv/close`
  (`VQEABI_NET_TCP/UDP`, suy giảm `-1` trên v6–v8); `vqeabi_app.c` thông báo
  "ABI v6..v9".
- `tools/package/vqeabi_smoke.c`: mock bảng v9 + 164 kiểm tra; chạy thật bằng
  gcc UCRT64 (164/164 qua). `docs/VQEABI.md` cập nhật bảng v9 và giới hạn.
- `examples/qeaf_native/build.py`: `--abi 9`, manifest thêm `net.internet`;
  demo build được ABI 9 cho x86_64 (419 KB) và arm64 (397 KB).

## ABI v9 — kết nối internet (2026-12-17)

### SDK / compiler

- `sdk/cli/qeaf.py`, `sdk/qeapp/package.py`, `sdk/compiler/qen.py`,
  `sdk/compiler/qecompile.py`: chấp nhận `abi_version` **2–9**; thông báo lỗi
  đổi thành "2, 3, 4, 5, 6, 7, 8 or 9".
- `framework/application_api/qeaf_api.h`:
  - `qeaf_app_api_v9` là superset của v8 (kích thước **272 byte** trên arm64),
    giữ nguyên prefix v2–v8.
  - Thêm 6 callback: `net_resolve`, `net_open`, `net_state`, `net_send`,
    `net_recv`, `net_close`; enum `qeaf_net_kind_t` (TCP/UDP),
    `qeaf_net_state_t` (CLOSED/CONNECTING/OPEN), giới hạn
    `QEAF_NET_MAX_SOCKETS 8`, `QEAF_NET_MAX_IO 1 MiB` và mã lỗi
    `QEAF_NET_ERR_*` (-1..-11).
  - Helper `qeaf_api_supports_v9()` / `qeaf_api_v9()`.
- `framework/application_api/qeaf_native_abi.h`: thêm
  `QEAF_PERM_NET_INTERNET = 1u << 5` (quyền `net.internet`) và
  `QEAPP_IMPORT_API_V9 "qeaf_app_api_v9"`.
- `framework/application_api/qeaf_net.h` (mới): wrapper C
  `qeaf_net_resolve/open/state/send/recv/close`; host v6–v8 trả `-1`.
- `sdk/rust/src/api.rs`: thêm `ApiV9Raw`/`ApiV9` (layout 272 byte, assert
  `size_of`), các phương thức `net_*`, hằng `NET_*`/`NET_ERR_*`,
  `PERM_NET_INTERNET`, `permission_bit("net.internet")`; sửa lỗi biên dịch
  `ApiV8Raw` lồng struct con (nay liệt kê đủ field như v2–v7).
- `sdk/qeapp/package.py`: `KNOWN_PERMISSIONS` thêm `net.internet`.
- Rust `qeaf-format`/`qeaf-pack`: `import_by_abi` nhận 8/9, validate manifest
  và module nhận ABI 2–9, lọc import `(2..=9)`, test cập nhật theo.
- Runtime hỗ trợ ABI v9: **LinuxViolet `qeaf-run`** (`qeaf_host.c` thêm broker
  socket không chặn + `g_api_v9`/`qeaf_host_api_v9()`, `qeaf-run.c` chọn bảng
  v9, `qen_loader.c` nhận import `qeaf_app_api_v9`, `include/` đồng bộ
  header). `qeaf-sim.exe` vẫn v6-only; simulator build từ source tối đa v7.
- `examples/abi9-internet-qeapp-native` (mới): probe ABI v9 kiểm chứng
  resolve IPv4/localhost, TCP loopback echo, refused, giới hạn 8 socket, lỗi
  tham số và quyền `net.internet` (thiếu quyền → `-2`); `test-host.sh` thêm
  khối ABI9 (`ABI9_OK`, `ABI9_PERMISSION_OK`).
- Tài liệu: [docs/ABI_V9.md](docs/ABI_V9.md); cập nhật
  [docs/README.md](docs/README.md), [docs/NETWORK.md](docs/NETWORK.md).

## SDK 0.1.0 — ABI v8: dịch vụ hệ thống dùng chung (2026-12-16)

### SDK / compiler

- `sdk/cli/qeaf.py` và `sdk/compiler/qecompile.py`: chấp nhận
  `abi_version` **2–8** (trước đây 2–7).
- `sdk/compiler/qen.py`: thêm `ABI 8` / import `qeaf_app_api_v8`; header
  `.qen` vẫn 64 byte, `abi_version` byte 10.
- `framework/application_api/qeaf_api.h`:
  - `qeaf_app_api_v8` là superset của v7 (kích thước 224 byte trên arm64),
    giữ nguyên prefix v2–v7.
  - Thêm 10 callback: clipboard (`clip_set_text`, `clip_set_uri`,
    `clip_set_file`, `clip_peek`, `clip_count`, `clip_clear`), IME hệ thống
    (`ime_request`, `ime_poll`, `ime_cancel`) và `font_scale_percent`.
  - Helper `qeaf_api_supports_v8()` / `qeaf_api_v8()`; enum
    `qeaf_clip_kind_t` (TEXT/FILE/IMAGE/URI) và `qeaf_ime_kind_t`
    (TEXT/NUMERIC/PASSWORD).
- `framework/application_api/qeaf_native_abi.h`: thêm
  `QEAPP_IMPORT_API_V8 "qeaf_app_api_v8"`, mô tả ABI 2–8.
- `framework/application_api/qeaf_os_services.h` (mới): wrapper C cho
  clipboard/IME/font scale; trên host v6/v7 các thao tác trả `-1`/0 và font
  scale mặc định 100%.
- `sdk/rust/src/api.rs`: thêm `ApiV8Raw`/`ApiV8` (layout 224 byte), các
  phương thức clipboard/IME/font scale và kế thừa toàn bộ API v7.
- `sdk/compiler/qenlink.py`:
  - `QEN_IMAGE_BASE = 0x40000000`.
  - Chấp nhận `R_AARCH64_ABS64` / `R_X86_64_64` **trong data** (bảng con trỏ
    dữ liệu), cộng base khi link; từ chối ABS64 trong code.
- `sdk/qeapp/package.py`: chấp nhận `abi_version` **8** khi validate manifest
  và kiểm tra import `qeaf_app_api_v8`.
- `sdk/compiler/qecompile.py` / `sdk/qeapp/package.py`: giới hạn gói mặc định
  vẫn 512 KiB, có thể nâng bằng `VQEAF_QEAPP_MAX_BYTES` (ví dụ DOOM ~4.8 MiB).
- Runtime hỗ trợ ABI v8: **LinuxViolet `qeaf-run`**. `qeaf-sim.exe` prebuilt
  vẫn ABI v6-only; simulator build từ source hỗ trợ tối đa ABI v7, nên gói v8
  phải chạy bằng `qeaf-run-host` hoặc thiết bị.

### Header / thư viện mới

- `qeaf_os_services.h` — clipboard, bàn phím hệ thống, cỡ chữ hệ thống.
- Tài liệu: [docs/ABI_V8.md](docs/ABI_V8.md),
  [docs/KEYBOARD.md](docs/KEYBOARD.md),
  [docs/OS_SERVICES.md](docs/OS_SERVICES.md),
  [docs/OS_SERVICES_PROMPT.md](docs/OS_SERVICES_PROMPT.md),
  [docs/KEYBOARD_PROMPT.md](docs/KEYBOARD_PROMPT.md),
  [docs/ABI_V7.md](docs/ABI_V7.md). Skills agent `qeafengine-agent` (cả
  `ai/skills/` và `.agents/skills/`) cập nhật luật 13 và
  `references/os-services.md`.
- `examples/codeeditor-qeapp` chuyển sang ABI v8: bỏ bàn phím tự vẽ
  (`qeaf_keyboard.*` → `legacy/`), thêm toolbar soạn thảo `qeaf_toolbar.*`,
  nhập liệu `qeaf_ime_*`, clipboard dùng chung `qeaf_clip_*`, cỡ chữ theo
  `qeaf_font_scale_percent()`, nhấn giữ chọn từ + 2 handle kéo được + menu
  `CUT/COPY/PASTE/ALL`; lưu dự án `.qep` vào storage riêng (RAM fallback).
- `examples/abi8-os-services-qeapp-native` (mới): probe ABI v8 kiểm tra
  clipboard 4 loại/dedup/peek, font scale, và IME headless trả `-1`; chạy
  trong LinuxViolet `tools/qeaf/test-host.sh` (ABI8_OK).
- Mẫu/Tài liệu liên quan đã có: `qeaf_gamepad_ui.h`,
  `examples/gamepad-ui-qeapp-native/`, `examples/doom-qeapp-native/`.

### Máy ảo VQEAF — ảnh ROM VQE shell LinuxViolet (2026-12-17)

- `product/vqeafengine/app_overlay/os_assets/screens/`: thay bộ ảnh ROM bằng ảnh
  render **VQE shell** của LinuxViolet — giao diện chính hiện tại
  (`tools/shell-vq/*`, `tools/shell/preview.sh` →
  `out/vqg-demo/shell-{lock,home,apps,control,recents,settings,power}.ppm`,
  17/12). 1080×2340 PPM → 720×1560 PNG bằng LANCZOS 2/3. Còn **7 màn hình**
  (`apps`, `control`, `home`, `lock`, `power`, `recents`, `settings`); bộ 25
  ảnh classic `tools/launcher` (kể cả `home_apps`, `quick`, `store`…) nghỉ.
  Script: `tmp/update_rom_screens.py`; backup bộ cũ:
  `tmp/rom_screens_backup_launcher_20261217`.
- `OsLauncherView` viết lại theo shell VQE: 7 stage (`lock`→`home`→`apps`,
  `control`, `settings`, `recents`, `power`), tất cả đều tới được; vuốt lên từ
  dock mở ngăn ứng dụng, vuốt xuống từ thanh trạng thái mở trung tâm điều
  khiển, vuốt xuống trong ngăn ứng dụng về Home; trong trung tâm điều khiển:
  bánh răng / **Cài đặt** → `settings`, **Gần đây** → `recents`, **Nguồn** →
  `power`. Vùng chạm đo lại từ `screens_home.c` / `screens_system.c` (ô icon
  `x-16, y-16, 126×214`, dock 100/273/446/619 tại y 1448, pill 231..489 ×
  1252..1325, gear 624..704 × 106..182, nút rộng y 1032/1156).
- `prepare_app.py` `OS_SCREENS` còn 7 tên; `docs/VM.md` viết lại mục "QEAF OS
  trên màn hình máy ảo". `tmp/check_launcher.py` (offscreen Qt) kiểm 43 điểm:
  stage, vùng chạm, gutter trơ, cử chỉ, và `grab()` từng stage khớp PNG đã
  stage (mean|d| 0.3–1.6 so với 15–204 của bộ launcher cũ) → `LAUNCHER OK`.
- Test stale được sửa: `test_sdk` chờ thông báo ABI cũ (thiếu `or 8`);
  `test_qenlink_bss` đặt tên accessor theo `LIFECYCLE_EXPORTS`
  (`create`/`start`). Hai bộ `gamepad-landscape` và `abi7-timer-storage` gọi
  `wsl` nên bị sandbox chặn trên máy này (không liên quan thay đổi ảnh ROM).
- Đóng gói lại MSI 17/12 bằng `build_release.ps1` (overlay
  `build\app-20261217-064356`): `dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi`
  146.056.277 B, sha256 `4c2ba8cd…5576d7`; payload `VQEAFEngine.exe` 6.890.946 B
  `53773124…31bcb`; receipt `VQEAFEngine-1.0.0-x64.build.json` khớp. Kiểm cab
  (`tmp/verify_msi_screens.py`): exe + 7 PNG trong `cab*.cab` khớp hash overlay.
  Cài perMachine thay bản 16/12: ARP chỉ còn ProductCode
  `{D62B77B9-1EEE-4F34-88DA-472601821C05}`, exe đã cài đúng hash receipt, 7 ảnh
  ROM mới trong `C:\Program Files\VQEAFEngine\app\os_assets\screens`, smoke
  `VQEAFENGINE_SMOKE_EXIT=1` exit 0.

## ABI v7 — timer + app-private storage (2026-12-15)

- `qeaf_app_api_v7`: thêm `write_file`, `list_dir`, `remove_file`, `now_ms`
  (19 field, giữ 15 field v6).
- `on_tick(handle, now_ms, dt_ms)` tuỳ chọn; `qeaf_time.h`,
  `qeaf_storage.h`; mẫu `examples/abi7-timer-storage-qeapp-native/`.
- Runtime chọn bảng theo ABI module: v2–v6 nhận bảng v6, v7 nhận bảng v7.
- Storage sandbox `<app-dir>/data/`, write tối đa 1 MiB, kiểm tra path
  traversal.
- `qeaf-sim.exe` prebuilt v6-only; v7 chạy trên LinuxViolet `qeaf-run`.

## ABI v6 — Material UI

- `measure_text`, `draw_text_ex`, `fill_rounded_rect`, `draw_elevation`.
- Thang chữ Material, canvas 720×1560 (landscape 1560×720), `qeaf_ui.h`.
- Các module ABI 2–5 nhận bảng v6 tương thích ngược.

## ABI v5 / v4 / v3 / v2

- **v5**: `layout_split_weighted`.
- **v4**: `draw_text_weighted`.
- **v3**: `blit_pixels`, `read_file_part`.
- **v2**: `log_utf8`, `draw_text`, `request_permission`, `read_file`, `free`.

## Thư viện & mẫu (không đổi ABI)

- **Media libraries**: `qeaf_videoplayer.h` (QVF, video không tiếng),
  `qeaf_musicplayer.h` (model/UI, không audio); xem
  [docs/MEDIA_LIBRARIES.md](docs/MEDIA_LIBRARIES.md). Bản OS native dùng
  Chromium/FFmpeg/mpg123/aplay nằm ở LinuxViolet.
- **Gamepad UI**: `framework/application_api/qeaf_gamepad_ui.h` — joystick đa
  chạm + A/B/X/Y có glow/ripple/elevation; demo portrait/landscape và DOOM.
- **Game layers**: `qeaf_game.h` (2D), `qeaf_game3d.h` (2.5D/3D), xem
  [docs/GRAPHICS_LIBRARY.md](docs/GRAPHICS_LIBRARY.md).
- **DOOM native QEAPP**: `examples/doom-qeapp-native` — doomgeneric,
  shareware WAD, canvas 1560×720, không audio; cần runtime map QEN tại
  `0x40000000`, ABS64 data relocations và `read_file` ≥ 32 MiB.
- **ABI v7 probe**: `examples/abi7-timer-storage-qeapp-native/`.

## Bản OS & runtime liên quan

- LinuxViolet hỗ trợ runtime QEAF native ABI **v2–v8**; xem
  `D:/os-system/LinuxViolet/CHANGELOG.md` và `docs/qeaf.md`.
- Ảnh OS mới nhất: `D:/os-system/LinuxViolet/out/boot-novalinux.music-app.img`
  (SHA-256 `0ccaba55d14d9f9ee881dc32a282ce2620b1746b857a677d599af84dac84949f`).
- Chưa flash/test trên thiết bị thật tại thời điểm ghi.
