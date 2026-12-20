# Nhật ký thay đổi

## 2026-12-19 - Dịch vụ cửa hàng: cấu hình địa chỉ, /health, chẩn đoán lỗi

- Tách địa chỉ dịch vụ khỏi code: `src/store_config.h` đọc/validate
  `host`/`port`/`addr` từ `assets/store.conf` rồi `data/store.json`; mặc định
  `127.0.0.1:8099`; build override `-DSTORE_NET_HOST=\"...\" -DSTORE_NET_PORT=...`
  qua `VQEAF_CFLAGS`; runtime host override bằng env `VQEAF_STORE_ADDR`.
  Manifest thêm quyền `storage.read` để đọc file cấu hình.
- App: health check `GET /health` không chặn (timeout 2,5 s) khi mở app/mở màn
  hình dịch vụ/Thử lại; banner lỗi và màn hình **Dịch vụ cửa hàng** (chạm avatar
  hoặc banner) hiển thị địa chỉ hiện tại, trạng thái, mã lỗi
  `refused`/`timeout`/`bad-response`/`config` và gợi ý sửa; nút **Thử lại**;
  đổi cấu hình sẽ đóng socket cũ rồi mở lại; vẫn giữ catalog nhúng khi lỗi.
- `tools/catalog_server.py`: thêm `GET /health` trả JSON
  `{"ok":true,"version":"2.0","apps":N}`; in URL thực tế khi khởi động; với
  `--host 0.0.0.0` in gợi ý IP LAN và dòng cấu hình `assets/store.conf`.
- Test: thêm `tests/test_store_config.c/.py` (parse/validate địa chỉ, JSON,
  `VQEAF_CFLAGS`) và `tests/test_store_service.py` (integration server thật ở
  port tạm: health, catalog, cài đặt, env override, refused/timeout/
  bad-response/config); cập nhật `tests/test_catalog_server.py`.
- Runtime host (`qeaf_host.c`) hỗ trợ `VQEAF_STORE_ADDR`; vòng test tick của
  `qeaf-run` nhường CPU định kỳ để socket I/O thật chạy kịp (snapshot không đổi).
- Tài liệu README: địa chỉ, health check, bảng mã lỗi, hướng dẫn PC
  `--host 0.0.0.0` + firewall + cấu hình phía điện thoại, giới hạn không TLS /
  không có Python trên điện thoại.
- Build/validate: arm64 `vqeaf-store.qeapp` sha256
  `caa43904d584f0f8f3efbfcc56e30fd6728d8f0a42ee38f4d0f7b34c545b7638`;
  x86_64 sha256 `6a2dff3ae7a20d0f9ca97b0ebd8711d9227354eb66c035f8b31e6e7dafebdd02`;
  cả hai `qeaf validate` OK.

## Chưa phát hành - 2026-12-17 (cài đặt thật lên hệ điều hành + font tiếng Việt)

Nút **Cài đặt** không còn chỉ đổi trạng thái trong phiên chạy: app gửi yêu cầu
tới dịch vụ cửa hàng và gói `.qeapp` được cài thật lên `/opt/apps/<id>` như
Google Play / App Store. Toàn bộ chữ trong app chuyển sang Roboto 4-bit khử
răng cưa kèm dấu tiếng Việt, cỡ lớn hơn.

### Thêm

- `tools/catalog_server.py` trở thành dịch vụ cửa hàng: thêm `/installed`,
  `POST /install?id=`, `GET /status?id=`, `POST /uninstall?id=`; giao thức
  `VQSTORE 2` (có mã danh mục), `VQSTORE-INSTALLED 1`, `VQSTORE-JOB 1`
  (`state`, `percent`, `message`); trạng thái lưu ở
  `<state-dir>/store-state.json`; `/installed` chỉ trả gói còn tồn tại trong
  `<apps-dir>`.
- Luồng cài: tải `.qeapp` vào `downloads/` → chạy `/usr/bin/qeaf-install` của
  LinuxViolet (chuyển tiếp `STAGE … / META … / INSTALL-OK / ERROR` thành tiến
  trình) hoặc **trình cài đặt portable** ghi cùng bố cục (`manifest.json`,
  `run.sh`, `app.conf`, `.qeaf-install` với `installer=store-portable`,
  `catalog_id=<id>`) khi host không có `qeaf-install`; gỡ cài đặt xoá thư mục
  app và trả `OK`.
- `src/main.c`: scheduler mạng đơn luồng (một yêu cầu mỗi lúc: cài → trạng
  thái mỗi 250 ms → catalog → đã cài), nút hành động theo tiến trình
  (**Đang chờ… / Đang tải… n% / Đang cài đặt… n%**), nút **Gỡ cài đặt**, tab
  **Đã cài** lấy từ hệ thống, khôi phục trạng thái đã cài khi mở lại app, mục
  **Tải lại** xếp hàng làm mới catalog + danh sách đã cài.
- `tools/make_font.py`: sinh font alpha 4-bit từ Google Fonts Roboto
  (`fonts/Roboto/static`, OFL) — face body 22 px (regular + bold, ô 27 px,
  ascent 21) và face title 30 px (bold, ô 37 px, ascent 29), 303 code point có
  đủ tiếng Việt dựng sẵn, dấu câu và ₫ €; bảng glyph chọn bằng code (không con
  trỏ trong data) để `.qen` nạp không cần relocation.
- `src/main.c`: bộ vẽ chữ UTF-8 dùng glyph 4-bit — `utf8_decode`, LUT trộn 16
  mức, `text`/`text_center`/`text_right` (mỗi dòng một lệnh `blit_pixels`),
  `fit_text` cắt theo code point với dấu `…`, `wrap_text` xuống dòng theo code
  point.
- `tests/test_sync.py` kiểm tra văn bản tiếng Việt được giữ nguyên trong
  `data/catalog.json` và `src/store_data.c`; `tests/test_catalog_server.py`
  kiểm tra các endpoint cài/gỡ mới (39 test).

### Thay đổi

- Toàn bộ chuỗi giao diện sang tiếng Việt có dấu và cỡ chữ lớn hơn (body
  22 px, tiêu đề 30 px): **Tìm ứng dụng & trò chơi**, chip **Tất cả / Ứng dụng /
  Trò chơi**, **Gợi ý cho bạn / Ứng dụng nổi bật / Trò chơi nổi bật**, **Xem
  ngay**, **Cài đặt / Mở / Gỡ cài đặt / Yêu thích**, **Giới thiệu**, **Liên kết
  tải xuống**, **Đã cài đặt**, **Cửa hàng / Đã cài / Tải lại**, snackbar tiếng
  Việt.
- `tools/airtable_sync.py` giữ nguyên tiếng Việt UTF-8 khi đồng bộ (bỏ bước
  chuẩn hoá về ASCII cho font 8×8 cũ).
- Ô chữ cái đại diện app lấy đúng code point Unicode đầu tiên của tên (kể cả
  chữ có dấu), không chỉ ASCII.
- Nút **Tải lại** luôn xếp hàng yêu cầu làm mới thay vì bị bỏ qua khi đang có
  yêu cầu mạng khác.
- Timeout không hoạt động mạng nâng lên 45 s; yêu cầu mạng đầu tiên được phát
  trong `on_tick` (có mốc thời gian thật) thay vì trong `start()`.
- Phân phối làm **ứng dụng mặc định của NovaLinux**: gói arm64
  `vqeaf-store.qeapp` (sha256 `6f0fd790…56a3`) nằm trong ảnh ở
  `rootfs-overlay/usr/share/qeaf/preload/`; `init` chạy
  `/usr/bin/qeaf-preload` mỗi lần boot để cài vào `/opt/apps/org.vqeaf.store`
  (preload + app hệ thống, xem `README.md` mục "Ứng dụng mặc định của
  NovaLinux").

### Kiểm chứng

- Build + ký + validate `.qeapp` cho cả x86_64 và arm64.
- 39/39 unit test pass.
- Chạy thật trên host native Windows (`sdk/simulator/win32/build/qeaf-run-host.exe`,
  ABI v9) với `tools/catalog_server.py` trên 127.0.0.1:8099 và gói demo:
  - khởi động đọc `/installed` (rỗng) → nút **Cài đặt** dạng đặc;
  - chạm nút **Cài đặt** → `POST /install` → hỏi `/status` → `store: install
    done` → `downloads/demo.qeapp` + `apps/org.example.demo/{manifest,
    run.sh, app.conf, .qeaf-install}` với `installer=store-portable`,
    `catalog_id=recF3iIbE4vpUpvPA`; nút đổi sang **Mở** (viền xanh);
  - mở lại app: trạng thái đã cài khôi phục từ `/installed`; trang chi tiết
    hiện **Gỡ cài đặt**; tab **Đã cài** liệt kê app;
  - gỡ qua dịch vụ (`POST /uninstall` → `OK`): thư mục app bị xoá, `/installed`
    rỗng, mở lại app nút trở về **Cài đặt** dạng đặc;
  - chạm **Tải lại**: log `store: catalog 1` rồi `installed updated`, danh
    sách chuyển sang catalog trực tuyến (mô tả dự phòng "Dữ liệu trực tuyến -
    xem chi tiết").
- Đo hộp mực (PIL) trên ảnh chụp từng màn hình: chiều rộng chữ khớp metrics
  Roboto của Google Fonts (tìm kiếm 228 px so với 231 px, tên dòng 112 px so
  với 112 px, tiêu đề chi tiết 156 px so với 157 px), không chữ nào vượt khung
  (mô tả dòng ≤ 372 px, thân chi tiết ≤ 656 px, thẻ thống kê 2 hàng không
  chồng lấn), nút đặc/viền phân biệt đúng theo trạng thái cài đặt.

## Chưa phát hành - 2026-12-17 (giao diện Play Store)

Viết lại toàn bộ phần giao diện trong `src/main.c` theo phong cách Google Play
Store (giữ nguyên catalog, mạng, font và mô hình trạng thái).

### Thay đổi

- **Trang chủ**: thanh tìm kiếm dạng viên thuốc kèm logo Play nhiều màu và avatar;
  chip lọc **Tat ca / Apps / Games**; thẻ nổi bật mang màu thương hiệu từng app
  (vòng tròn accent, ô icon trắng, nút **Xem ngay**), vuốt ngang để chuyển trang,
  dấu chấm phân trang có chấm active giãn dài; danh sách app bo góc với ô icon
  96 px, tên, `nhom - vX`, mô tả và nút **Cai dat** (viên thuốc xanh lá) hoặc
  **Mo** (viền xanh).
- **Chi tiết**: header màu thương hiệu có nút quay lại tròn và ô icon 128 px; tấm
  nội dung trắng bo góc với tên, `nhom - Mien phi`, thẻ thống kê 3 cột; nút
  **Cai dat / Go cai dat** và **Yeu thich** (trạng thái chọn nền xanh nhạt); dải
  ảnh chụp cuộn ngang (ảnh bo góc, tự sinh bìa đồ hoạ khi app không có ảnh);
  mục **Gioi thieu** (tự xuống dòng) và **Lien ket tai xuong**; thanh hành động
  cố định ở đáy.
- **Da cai**: danh sách ứng dụng đã cài kèm nút **Mo**, có trạng thái rỗng.
- **Điều hướng**: thanh đáy 3 mục **Cua hang / Da cai / Tai lai** (Huy khi đang
  tải) với viên thuốc xanh nhạt cho mục đang chọn; snackbar tối ở đáy màn hình
  tự ẩn sau 2,6 s.
- Chữ được cắt theo pixel (`fit_text`) và xuống dòng tham lam (`wrap_text`) thay
  cho cắt ký tự; icon/ảnh chụp được ghép mask bo góc khi vẽ.
- App thiếu icon bitmap dùng ô chữ cái màu thương hiệu (tự đảo thành ô trắng chữ
  màu thương hiệu trên header/bìa cùng màu để không bị chìm).

### Kiểm chứng

- Build + ký + validate `.qeapp` cho cả x86_64 và arm64.
- 32/32 unit test pass (`VQEAF_SDK` trỏ tới `sdk/cli/qeaf.py`).
- Chạy trong `qeaf-sim.exe` (ABI v9, thiết bị violet): chụp framebuffer và đối
  chiếu từng màn hình (trang chủ, chi tiết có ảnh chụp, chi tiết có bìa tự sinh,
  trạng thái đã cài/yêu thích, tab Da cai, cuộn ngang dải ảnh chụp).

## Chưa phát hành - 2026-12-17

Tổng hợp toàn bộ quá trình dựng VQEAF Store trên VQEAFEngine.

### Thêm

- Dự án QEAPP native theo cấu trúc `template_qeapp_native`: `manifest.json`,
  `src/main.c`, `compiler/qecompile.py`, `build.py`, `packaging/`,
  `assets/`, `tests/`.
- Giao diện cửa hàng immediate-mode: thanh tiêu đề, tab Kham pha/Da cai,
  danh sách cuộn có icon, màn hình chi tiết, nút cài đặt.
- `tools/airtable_sync.py`:
  - đồng bộ Airtable qua `sdk/net` (phân trang);
  - gộp nhiều bảng (`--table ID:Nhãn`), hỗ trợ games + apps;
  - chuẩn hoá tiếng Việt về ASCII cho font runtime 8x8;
  - tải `app_icon` (PNG), giải mã bằng stdlib, nhúng RGB565 vào module;
  - ghi `data/catalog.json` + sinh `src/store_data.c`;
  - lệnh `list`, `download <tên>`.
- `manifest.json` chuyển sang **ABI v9**, thêm quyền `net.internet`.
- Mạng trong app qua `qeaf_net.h`: state machine socket không chặn trong
  `on_tick`, nút Lam moi/Huy tải catalog runtime, tối đa 24 app.
- `tools/catalog_server.py`: HTTP bridge phục vụ catalog (giao thức
  `VQSTORE 1`).
- `tools/run_host.ps1`: chạy package trên runtime ABI 2-9 (WSL/LinuxViolet),
  hỗ trợ touches, ticks, `-CatalogServer`, xuất PNG.
- `tools/build_vm.ps1`: build biến thể ABI v6 (cùng source, manifest riêng
  trong `build\vm-project`) để chạy trong Máy ảo VQEAF; `-Run` mở luôn cửa sổ
  máy ảo độc lập.
- Font chữ Roboto của LinuxViolet: `tools/make_font.py` raster hoá
  `Roboto-wd75.ttf` thành bitmap font 1-bit nhúng trong `src/font_data.c`; app
  tự vẽ chữ bằng các đoạn ngang (runtime bỏ qua `manifest.font`).
- Dải ảnh chụp màn hình ở màn hình chi tiết: `airtable_sync.py pull` tải và
  thu nhỏ ảnh chụp từ Airtable thành thumbnail RGB565 (96 px rộng, tối đa 3
  ảnh/app) nhúng vào module; tuỳ chọn `--shot-width`, `--shot-max`,
  `--no-screenshots`.
- Giao diện dựng lại theo wireframe: trang chủ có carousel nổi bật + chấm
  chuyển trang, vòng tròn danh mục lọc (Tat ca/Apps/Games), danh sách phẳng;
  chi tiết có ảnh lớn, bottom sheet với công tắc cài đặt/yêu thích, dải ảnh
  chụp và nút hành động; tab Da cai dạng lưới 3 cột; thanh chấm điều hướng ở
  đáy. Thêm trạng thái Yeu thich (trong phiên chạy).
- Giới hạn dung lượng gói đã được gỡ trong SDK hiện tại: thumbnail ảnh chụp
  nâng lên 160 px, nhúng tối đa 6 ảnh/app, test không còn nới giới hạn cho gói
  debug.
- Bottom sheet ở màn hình chi tiết cuộn được (kéo trong sheet); nút hành động
  và grabber cố định.
- `tools/connect_vault.py`: mã hoá `connect.txt` thành `connect.enc` bằng
  Windows DPAPI (khoá theo tài khoản Windows), lệnh `encrypt --remove`,
  `decrypt`, `show` (che token). `airtable_sync.py` tự giải mã khi
  `connect.txt` không có; env `AIRTABLE_API`/`AIRTABLE_TOKEN` vẫn ưu tiên.
- Test: `tests/test_project.py` (build thật), `tests/test_sync.py`,
  `tests/test_catalog_server.py`.

### Sửa

- **Crash máy ảo (access violation) khi mở app**: catalog sinh ra mảng
  `store_app_t` chứa con trỏ tuyệt đối trong data; `.qen` không có relocation
  lúc nạp nên con trỏ sai khi module nạp ở địa chỉ khác. Đổi sang các hàm
  truy cập (`store_app_name(i)`, `store_app_icon(i, ...)`) trả giá trị từ code
  (PC-relative), không còn bảng con trỏ trong data.
- `draw_list` vẽ đè vùng chrome khi cuộn: vẽ danh sách trước rồi mới vẽ thanh
  trên/dưới để che phần tràn.
- Timeout tải mạng chuyển thành "không hoạt động quá 15 s" (reset khi kết nối
  mở và khi có dữ liệu mới).
- `tools/airtable_sync.py` tự dùng CA bundle của certifi khi Windows store
  thiếu root (lỗi `CERTIFICATE_VERIFY_FAILED` với Cloudinary).
- `create()` chấp nhận bảng ABI >= 6 thay vì bắt buộc v9, để cùng source chạy
  được trong Máy ảo VQEAF (v6) và trên runtime mạng (v9); nút **Lam moi** báo
  `Can ABI v9 de tai catalog` khi host không có bảng v9.
- Log khởi tạo ghi đúng ABI thực tế (`store: create abi=N`) thay vì luôn ghi
  "ABI v9"; thêm log `store: net open` / `store: net needs abi v9` để chẩn đoán.

### Thay đổi

- Icon ứng dụng lấy từ hình cửa hàng VQEAFStore (chuyển sang 64×64 BGRA cho
  runtime), áp dụng cho cả bản ABI v9 và biến thể máy ảo ABI v6.
- DOOM/Terminal/Flappy Bird/Code Editor lấy từ Airtable; icon thật hiển thị
  trong danh sách.
- `.gitignore` bỏ qua `connect.txt`, `build/`, `native/`, `downloads/`.
- README mô tả kiến trúc, giới hạn (không TLS trong ABI v9), cách build/chạy.

### Kiểm chứng

- 23/23 unit test pass.
- `.qeapp` arm64 (thiết bị) và x86_64 (host) build + ký + validate thành công.
- Chạy thật trên `qeaf-run-host` (ABI 9): tải catalog qua TCP, cài/gỡ trong
  phiên, chuyển tab, mở chi tiết.
- Tải và validate `vqeaf-flappy-bird_ay55lt.qeapp` từ `URL_Downloads`.

### Giới hạn

- Trạng thái cài đặt chỉ trong bộ nhớ phiên chạy.
- ABI v9 không có TLS nên app không gọi trực tiếp Airtable; Airtable vẫn do
  công cụ host đồng bộ, app tải catalog qua HTTP bridge.
- Ảnh screenshots chỉ có URL trong `data/catalog.json`, không nhúng vào app.
