# VQEAF Store

Ứng dụng cửa hàng ứng dụng (QEAPP native, **ABI v9**) cho QEAF OS, dựng theo
cấu trúc dự án mẫu `template_qeapp_native` của **VQEAFEngine**. Danh mục ứng
dụng được đồng bộ từ **Airtable** và nhúng vào module; app có thể tự tải lại
danh mục qua socket TCP của ABI v9. Nút **Cài đặt** yêu cầu dịch vụ cửa hàng
(`tools/catalog_server.py`, chạy trên host/thiết bị) tải `.qeapp` và cài thật
lên hệ điều hành (`/opt/apps/<id>` qua `/usr/bin/qeaf-install`, hoặc trình cài
đặt portable viết cùng bố cục khi không có `qeaf-install`), giống Google Play /
App Store. Chữ trong app dùng **Roboto (Google Fonts) 4-bit khử răng cưa** kèm
đầy đủ dấu tiếng Việt ở cỡ 22 px / 30 px, không dùng font pixel.

## Kiến trúc

```text
Airtable (REST/HTTPS)
        │  token + base/table id (connect.txt hoặc connect.enc)
        ▼
tools/airtable_sync.py          ← HOST: sdk/net HttpClient (có TLS)
        │  data/catalog.json    (giữ nguyên tiếng Việt UTF-8)
        │  src/store_data.c     (catalog + icon RGB565 nhúng sẵn)
        ▼
tools/catalog_server.py         ← DỊCH VỤ CỬA HÀNG (host/thiết bị): HTTP thuần
        │  /catalog.txt  /installed  /install  /status  /uninstall
        │  tải .qeapp → /usr/bin/qeaf-install (hoặc portable) → /opt/apps/<id>
        ▼
VQEAF Store QEAPP (ABI v9)       ← socket TCP do host mở qua qeaf_net.h
```

Hai lý do phải có tầng host:

1. App `.qeapp` không có `socket`/syscall - mọi kết nối đi qua broker của
   runtime (ABI v9, quyền `net.internet`), và **ABI không có lời gọi nào để cài
   gói**: việc tải + cài do dịch vụ cửa hàng trên host làm, app chỉ gửi yêu cầu
   và theo dõi tiến trình.
2. **ABI v9 không có TLS/HTTPS** (`docs/ABI_V9.md`), nên app không thể gọi
   thẳng `api.airtable.com` (bắt buộc HTTPS). Airtable vẫn do công cụ host lo;
   app tải catalog qua HTTP thuần từ bridge trên LAN.

Khi không có mạng, app dùng catalog nhúng sẵn (offline fallback); trạng thái
"đã cài" vẫn khôi phục được từ `/installed` (đọc từ `<apps-dir>`) khi khởi động
lại.

## Cấu trúc dự án

```text
manifest.json                 QEAPP native, abi_version 9, quyền ui.display/input.receive/net.internet/storage.read
assets/store.conf             cấu hình host/port dịch vụ cửa hàng (mặc định 127.0.0.1:8099)
src/main.c                    giao diện + scheduler socket không chặn (on_tick)
src/store_config.h            parser/validate host:port, store.conf và data/store.json
src/store_data.h              interface catalog ổn định
src/store_data.c              SINH TỰ ĐỘNG từ Airtable (đừng sửa tay)
src/font_data.h/.c            Roboto 4-bit khử răng cưa (22/30 px, tiếng Việt), sinh bởi tools/make_font.py
tools/airtable_sync.py        đồng bộ Airtable → JSON + C (giữ dấu tiếng Việt), tải icon, tải .qeapp
tools/make_font.py            raster hoá Roboto (Google Fonts, OFL) thành font alpha 4-bit
tools/catalog_server.py       dịch vụ cửa hàng: catalog + cài/gỡ thật lên hệ điều hành
data/catalog.json             cache lần đồng bộ gần nhất
assets/icon.png|icon.rgba      icon của chính app
packaging/package.json        tên artifact: vqeaf-store
compiler/qecompile.py         launcher dùng compiler dùng chung của SDK
build.py                      build project
tests/                        test project (build thật) + test công cụ host
connect.enc                   API = <baseId>/<tableId>, TOKEN đã mã hoá DPAPI (KHÔNG đóng gói)
connect.txt                   bản rõ tuỳ chọn (cũng KHÔNG đóng gói)
```

## Yêu cầu

- Windows x64, Python 3.11+
- VQEAFEngine SDK + toolchain Zig (`qeaf toolchain install` nếu chưa có)
- Trỏ SDK bằng biến môi trường khi build/test:

```powershell
$env:VQEAF_SDK = "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py"
```

## Đồng bộ Airtable

Thông tin kết nối nằm trong `connect.txt` (hoặc bản mã hoá `connect.enc`, xem
mục bảo mật bên dưới):

```text
API = app7L3FDYlhIdzIgh/tble5TvMN7pjDQDQD
TOKEN = pat...
```

Base hiện có hai bảng cùng schema (`games`, `apps`). Gộp cả hai:

```powershell
python tools\airtable_sync.py pull --table tblkUdQ2AM9tKpGkr:Games --table tble5TvMN7pjDQDQD:Apps
```

Chỉ đồng bộ bảng trong `connect.txt`:

```powershell
python tools\airtable_sync.py pull
```

Lệnh khác:

```powershell
python tools\airtable_sync.py list --offline
python tools\airtable_sync.py download "Flappy Bird" --out downloads
```

`pull` tải mọi record (phân trang), **giữ nguyên văn bản tiếng Việt có dấu
(UTF-8)** vì app dùng font Roboto 4-bit riêng, tải icon PNG và giải mã thành
RGB565, rồi ghi `data/catalog.json` + `src/store_data.c`. Token không bao giờ
được ghi vào hai tệp này.

### Schema Airtable được hỗ trợ

| Trường | Bắt buộc | Ý nghĩa |
| --- | --- | --- |
| `Name` | có | tên ứng dụng |
| `describe` | không | mô tả (hiển thị ở màn hình chi tiết) |
| `URL_Downloads` | không | link `.qeapp` (tải bằng `download`) |
| `app_icon` | không | URL PNG; nhúng vào app tối đa 96×96 |
| `screenshots` | không | nhiều URL, mỗi dòng một URL; đồng bộ nhúng tối đa 3 thumbnail vào app |
| `Category`, `Version` | không | nếu bảng có thêm cột này thì được dùng; không có thì lấy nhãn bảng / `1.0.0` |

## Cài đặt thật lên hệ điều hành (dịch vụ cửa hàng + ABI v9)

Manifest khai báo `abi_version: 9`, quyền `net.internet` và `storage.read`
(đọc file cấu hình trong package). App dùng
`qeaf_net_resolve/open/state/send/recv/close` (`framework/application_api/qeaf_net.h`)
theo mô hình không chặn, điều khiển từ `on_tick()`; mỗi lúc chỉ một yêu cầu
đang bay, hết `\nEND` hoặc server đóng kết nối mới đóng và mở yêu cầu kế tiếp.

### Địa chỉ dịch vụ (không hardcode trong code)

Thứ tự ưu tiên khi xác định `host:port`:

1. `VQEAF_STORE_ADDR` trên runtime host (`qeaf-run-host` / `qeaf-run`): khi biến
   môi trường này có giá trị, `read_file("assets/store.conf")` trả về địa chỉ đó
   (dùng cho test và khi chạy bridge ở máy khác). Thiết bị không đặt biến này.
2. `data/store.json` trong thư mục dữ liệu app (nếu có):
   `{"host":"192.168.1.20","port":8099}` hoặc `{"addr":"192.168.1.20:8099"}`.
3. `assets/store.conf` trong gói: mỗi dòng `host=...`, `port=...`,
   `addr=host:port`, hoặc một dòng `host:port`; dòng bắt đầu bằng `#` là chú
   thích. File mặc định chỉ có chú thích nên vẫn dùng giá trị mặc định.
4. Mặc định biên dịch: `127.0.0.1:8099`, đổi được lúc build mà không sửa code:

```powershell
$env:VQEAF_CFLAGS='-DSTORE_NET_HOST=\"192.168.1.20\" -DSTORE_NET_PORT=8099'
python build.py --config release --sdk ..\..\sdk\cli\qeaf.py
```

(`VQEAF_CFLAGS` được compiler chèn vào lệnh `zig cc`; trong shell POSIX dùng
`VQEAF_CFLAGS='-DSTORE_NET_HOST="192.168.1.20" -DSTORE_NET_PORT=8099'`.)

Giá trị sai (host rỗng/ký tự lạ, cổng ngoài 1..65535, thiếu `:`) không bị âm
thầm thay bằng mặc định: app báo `config` kèm tên file và lý do, đồng thời
không gửi yêu cầu mạng. Khi đổi cấu hình rồi bấm **Thử lại** / mở lại màn hình
dịch vụ, app đọc lại file, đóng socket cũ (nếu có) và mở lại từ địa chỉ mới.

Vì ABI v9 **không có lời gọi cài gói**, app không tự giải nén `.qeapp` được.
`tools/catalog_server.py` là dịch vụ cửa hàng đứng thay PackageInstaller:

| Endpoint | Ý nghĩa |
| --- | --- |
| `GET /health` | health check ngắn: `{"ok":true,"version":"2.0","apps":N}` (JSON) |
| `GET /catalog.txt` | danh mục cho giao diện (giao thức `VQSTORE 2`, có id) |
| `GET /installed` | các app đã cài thật trên hệ thống (`/opt/apps/<id>/.qeaf-install`) |
| `POST /install?id=<key>` | tải `.qeapp` + cài lên hệ điều hành (GET cùng URL cũng chạy) |
| `GET /status?id=<key>` | tiến trình cài: `state`, `percent`, `message` |
| `POST /uninstall?id=<key>` | gỡ app đã cài qua cửa hàng |

Luồng cài: bấm **Cài đặt** ở danh sách hoặc trang chi tiết → app gửi
`POST /install?id=<mã danh mục>` → dịch vụ tải `download_url` vào `downloads/`
→ chạy `/usr/bin/qeaf-install <pkg>` nếu thiết bị có installer của LinuxViolet
(cùng chữ ký, bố cục `/opt/apps/<id>` và giữ `data/` như ứng dụng Tệp và trình
duyệt) và chuyển tiếp các dòng `STAGE verify|structure|extract|register|finalize`,
`META …`, `INSTALL-OK <id>`, `ERROR <CODE> <thông điệp>` thành tiến trình; nếu
host không có `qeaf-install` (Windows/WSL khi test) thì dùng **trình cài đặt
portable** ghi cùng bố cục thư mục (`manifest.json`, `run.sh`, `app.conf`,
`.qeaf-install` với `installer=store-portable`, `catalog_id=<id>`). App hỏi
`GET /status?id=` mỗi 250 ms và hiển thị **Đang chờ… / Đang tải… n% / Đang cài
đặt… n%** ngay trên nút; xong thì snackbar **Đã cài đặt <tên>** và nút đổi
thành **Mở** (viền xanh), trang **Đã cài** liệt kê app thật trên hệ thống. Nút
**Gỡ cài đặt** gửi `POST /uninstall?id=`, dịch vụ xoá `/opt/apps/<id>` và trả
`OK`. Trạng thái công việc lưu ở `<state-dir>/store-state.json`; `/installed`
chỉ trả về gói còn thật sự tồn tại trong `<apps-dir>` nên khởi động lại app vẫn
thấy đúng trạng thái đã cài.

Định dạng dây (`text/plain`):

```text
VQSTORE 2
<mã danh mục>|<tên>|<nhóm>|<phiên bản>|<url tải xuống>|<số ảnh chụp>
END

VQSTORE-INSTALLED 1
<mã danh mục>|<mã gói>|<tên>|<phiên bản>
END

VQSTORE-JOB 1
state=<idle|queued|downloading|verifying|extracting|registering|finalizing|done|error>
percent=<0..100>
message=<thông điệp tiếng Việt>
END
```

Chạy dịch vụ trên máy host/thiết bị:

```powershell
python tools\catalog_server.py                  # 127.0.0.1:8099
python tools\catalog_server.py --host 0.0.0.0   # để điện thoại truy cập được
python tools\catalog_server.py --print          # chỉ in wire format catalog
```

Tuỳ chọn: `--cache <catalog.json>`, `--downloads <thư mục>`,
`--apps-dir <thư mục>` (mặc định `/opt/apps` trên Linux, `%LOCALAPPDATA%\VQEAFStore\apps`
trên Windows; env `VQEAF_APPS_DIR`), `--state-dir <thư mục>` (mặc định
`/opt/state`; env `VQEAF_STORE_STATE_DIR`), `--installer <đường dẫn>|portable|auto`
(auto = `/usr/bin/qeaf-install` nếu có, không thì portable), `--verbose`.

### Health check, lỗi kết nối và màn hình Dịch vụ cửa hàng

- Khi mở app (và khi mở màn hình **Dịch vụ cửa hàng** hoặc bấm **Thử lại**),
  app gọi `GET /health` không chặn với timeout ngắn 2,5 s; chỉ khi health OK mới
  xếp hàng `/installed`/`/catalog.txt`. Giao diện không bị treo trong lúc chờ.
- Khi lỗi, thẻ cảnh báo (banner) phía trên thanh điều hướng và snackbar hiển
  thị **địa chỉ đang gọi**, **mã lỗi** và **gợi ý sửa**; nút **Thử lại** trên
  banner/màn hình dịch vụ kiểm tra lại ngay. Chạm avatar góc phải (hoặc chạm
  banner) mở màn hình **Dịch vụ cửa hàng**: địa chỉ hiện tại, nguồn cấu hình,
  trạng thái `/health` (`Đã kết nối · v2.0 · N ứng dụng` / `Đang kiểm tra…` /
  `Không kết nối · <mã>`), chi tiết lỗi, gợi ý cấu hình PC và nút **Thử lại /
  Đóng**.
- Mã lỗi:

| Mã | Khi nào | Gợi ý |
| --- | --- | --- |
| `refused` | không có process lắng nghe, sai cổng, không phân giải được host | chạy `catalog_server.py` (hoặc kiểm tra IP/port) rồi **Thử lại** |
| `timeout` | kết nối/response không xong trong 2,5 s | kiểm tra cùng Wi-Fi, firewall, địa chỉ dịch vụ |
| `bad-response` | HTTP không 2xx, body không phải JSON `/health` hợp lệ, `ok` khác `true`, hoặc server sai phiên bản | kiểm tra/cập nhật `catalog_server.py` |
| `config` | `assets/store.conf`/`data/store.json` sai định dạng hoặc port ngoài 1..65535 | sửa file cấu hình rồi **Thử lại** |

- Lỗi mạng không làm mất catalog nhúng: app vẫn duyệt/tìm kiếm danh mục offline
  bình thường. Log chỉ ghi địa chỉ, mã lỗi, phiên bản và số app; không ghi token
  hay nội dung phản hồi nhạy cảm.
- Khi không có ABI v9, nút **Tải lại** báo `Cần ABI v9 để kết nối dịch vụ cửa hàng`.

### Điện thoại LinuxViolet gọi dịch vụ trên PC

Ảnh Alpine của LinuxViolet không có Python 3 nên `catalog_server.py` không chạy
được ngay trên điện thoại (chưa có dịch vụ native thay thế; mặc định
`127.0.0.1:8099` được giữ để dành cho dịch vụ trên máy sau này). Trong lúc đó:

1. Trên PC cùng mạng Wi-Fi, từ thư mục `examples/VQEAFStore`:

```powershell
python tools\catalog_server.py --host 0.0.0.0 --port 8099
```

Server in ra `listening: http://0.0.0.0:8099`, địa chỉ `/health`, `/catalog.txt`
và gợi ý IP LAN dạng `LAN (phone/PC): http://192.168.x.x:8099 -> assets/store.conf host=... port=8099`.
2. Mở firewall PC cho TCP 8099 (Windows Defender Firewall: cho phép Python hoặc
   rule inbound TCP 8099).
3. Trên điện thoại, đặt IP LAN của PC vào cấu hình app (không sửa code): thêm
   `data/store.json` hoặc sửa `assets/store.conf` để `host=192.168.x.x`,
   `port=8099` (hoặc một dòng `192.168.x.x:8099`). Với app đã cài trong ảnh,
   cách nhanh nhất là tạo `/opt/apps/org.vqeaf.store/data/store.json`:
   `{"host":"192.168.x.x","port":8099}` rồi mở lại app/bấm **Thử lại**.
4. App gọi `/health`; nếu PC không bật server hoặc firewall chặn, app báo
   `timeout`/`refused` kèm đúng địa chỉ để sửa. Khi app được cài mới từ gói đã
   sửa `assets/store.conf`, cấu hình đó đi theo gói.

## Ứng dụng mặc định của NovaLinux

Bản build arm64 release (`build/releases/vqeaf-store.qeapp`,
`org.vqeaf.store`, ABI v9) được **nhúng sẵn trong ảnh NovaLinux** như ứng dụng
mặc định của hệ thống (từ 2026-12-17):

- Package nằm ở
  `D:/os-system/LinuxViolet/rootfs-overlay/usr/share/qeaf/preload/vqeaf-store.qeapp`
  (sha256 `caa43904d584f0f8f3efbfcc56e30fd6728d8f0a42ee38f4d0f7b34c545b7638`,
  1.037.570 B; bản 2026-12-19 thêm cấu hình địa chỉ, `/health`, banner/màn hình
  dịch vụ và mã lỗi).
- Mỗi lần boot, `/usr/bin/qeaf-preload` (chạy sau khi mount `/opt`, trước khi
  `nova-shell` khởi động) cài gói vào `/opt/apps/org.vqeaf.store` bằng
  `/usr/bin/qeaf-install` với `QEAF_INSTALLER=preload` (thêm `system=1` trong
  `.qeaf-install`) và ghi marker `/opt/state/preload/org.vqeaf.store`.
  VQEAF Store xuất hiện trên Màn hình chính với icon trong gói; là app hệ
  thống nên không có "Gỡ cài đặt" trong UI và được cài lại nếu bị xoá.
- Cập nhật bản mặc định: build lại bản arm64 (`build.py --config release`),
  chép đè file trong `rootfs-overlay/usr/share/qeaf/preload/` rồi build lại
  ảnh LinuxViolet (`build/make_rootfs.sh` + `build/build_boot.sh`).
- Trên thiết bị app chạy được ngay (danh mục nhúng sẵn, UI Roboto 4-bit).
  Dịch vụ `tools/catalog_server.py` là Python 3 nên **không có** trong ảnh
  Alpine; khi thiếu dịch vụ ở `127.0.0.1:8099`, app hiển thị banner/màn hình
  chẩn đoán nêu địa chỉ, mã lỗi (`refused`/`timeout`/`bad-response`/`config`) và
  gợi ý sửa; cài/gỡ thật chờ dịch vụ. Trỏ tới PC cùng Wi-Fi theo hướng dẫn
  `catalog_server.py --host 0.0.0.0` ở trên.

## Build, chạy, kiểm thử

Build bản arm64 cho thiết bị:

```powershell
python build.py --config release
```

Build bản x86_64 cho host và chạy thử với runtime native Windows
(`sdk/simulator/win32/build/qeaf-run-host.exe`, ABI 2-9, không cần WSL):

```powershell
python "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py" build "D:\desktop-webapps\VQEAFEngine\examples\VQEAFStore" --config release --target x86_64
python tools\catalog_server.py                  # cửa sổ 1: dịch vụ cửa hàng
# cửa sổ 2: chạy app headless và chụp màn hình
$env:QEAF_HEADLESS = "1"; $env:QEAF_TEST_TICKS = "30000"; $env:QEAF_TICK_MS = "1"
$env:QEAF_SNAPSHOT = "$env:TEMP\store.ppm"
D:\desktop-webapps\VQEAFEngine\sdk\simulator\win32\build\qeaf-run-host.exe <thư-mục-đã-giải-nén-qeapp>
```

`QEAF_TEST_TOUCHES="x,y,down;x,y,up"` gửi chạm giả lập ngay sau `start()` (toạ độ
canvas 720×1560), `QEAF_TEST_TICKS`/`QEAF_TICK_MS` chạy đồng hồ giả lập; gói
`.qeapp` là zip nên giải nén ra thư mục rồi truyền thư mục đó cho host.

Ngoài ra vẫn dùng được `tools\run_host.ps1` (WSL/LinuxViolet runtime) - xem
README trong `sdk\simulator\win32` cho bản port native Windows.

> **Máy ảo VQEAF của IDE vẫn chỉ chạy ABI v6**: `qeaf-sim.exe` là binary đóng
> sẵn và source của nó (`platform/violet/**`, `framework/simulator/**`) đã
> không còn trong VQEAFEngine nên không thể nâng cấp nó. Runtime đầy đủ ABI
> 2-9 nằm ở `D:\os-system\LinuxViolet\tools\qeaf` (dùng qua `run_host.ps1`
> hoặc `qeaf-run` trên thiết bị).

### Chạy trong Máy ảo VQEAF (ABI v6)

Vì máy ảo chỉ hỗ trợ ABI v6, script `tools\build_vm.ps1` tạo biến thể ABI v6 từ
cùng `src/` (manifest riêng trong `build\vm-project`, **không sửa**
`manifest.json` của dự án):

```powershell
python "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py" build "D:\desktop-webapps\VQEAFEngine\examples\VQEAFStore" --config release --target x86_64   # main ABI v9
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_vm.ps1
# -> build\vm\vqeaf-store-vm-x86_64.qeapp
```

Chạy gói đó trong máy ảo: mở **Run Máy ảo VQEAF** rồi bấm **Nạp .qeapp** trong
cửa sổ máy ảo và chọn `build\vm\vqeaf-store-vm-x86_64.qeapp` - nút Run của IDE
luôn build dự án chính (ABI v9) nên máy ảo sẽ từ chối gói đó. Hoặc mở cửa sổ
máy ảo độc lập bằng một lệnh:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_vm.ps1 -Run
```

Bản VM (ABI v6) vẫn có catalog nhúng, giao diện mới và font tiếng Việt, nhưng
không có mạng v9 nên không cài/gỡ thật được; nút **Tải lại** báo
`Cần ABI v9 để kết nối dịch vụ cửa hàng`.

Kiểm thử:

```powershell
python -m unittest discover -s tests -v
```

Bộ test gồm `tests/test_project.py` (build arm64 thật), `tests/test_sync.py`,
`tests/test_catalog_server.py` (endpoint `/health`, catalog, cài/gỡ, giao thức
installer), `tests/test_store_config.py` (unit parse/validate địa chỉ bằng C
host compiler + kiểm tra `VQEAF_CFLAGS`), và `tests/test_store_service.py`
(integration chạy headless với server thật ở port tạm: `/health`, catalog, cài
đặt, `VQEAF_STORE_ADDR`, lỗi `refused`/`timeout`/`bad-response`/`config`, màn
hình Dịch vụ cửa hàng). Trên POSIX cần trỏ runtime host qua
`QEAF_HOST_RUNNER=/duong/dan/qeaf-run-host`; trên Windows test dùng sẵn
`sdk/simulator/win32/build/qeaf-run-host.exe`.

## Giao diện

Bố cục theo phong cách **Google Play Store** (nền trắng, thẻ thương hiệu nhiều màu,
nút hành động xanh lá dạng viên thuốc):

- **Trang chủ**: thanh tìm kiếm dạng viên thuốc (`UI_SOFT`) kèm logo tam giác
  Play nhiều màu + avatar xanh, chữ gợi ý **Tìm ứng dụng & trò chơi**; hàng chip
  lọc **Tất cả / Ứng dụng / Trò chơi** (chip đang chọn nền xanh nhạt
  `UI_GREEN_SOFT`); thẻ nổi bật 672×300 mang màu thương hiệu của từng app (nhãn
  **NỔI BẬT**, tên, danh mục, mô tả 2 dòng, nút **Xem ngay**) vuốt ngang để lật
  trang, có dấu chấm phân trang (tối đa 6 chấm, chấm đang chọn giãn thành viên
  thuốc xanh); tiêu đề mục (**Gợi ý cho bạn / Ứng dụng nổi bật / Trò chơi nổi
  bật**); danh sách ứng dụng bo góc có ô icon 96 px, tên, `nhóm • vX`, mô tả rút
  gọn và nút **Cài đặt** (viên thuốc xanh lá, icon tải xuống) hoặc **Mở** (viền
  xanh) khi đã cài; đang cài thì nút thành **Đang chờ… / Đang tải… n% / Đang cài
  đặt… n%**.
- **Chi tiết**: header màu thương hiệu (vòng tròn accent, nút quay lại tròn có
  mũi tên, ô icon 128 px) nối vào tấm nội dung trắng bo góc trên; tên app, dòng
  `nhóm • Miễn phí` màu xanh lá, thẻ thống kê 3 cột (**Thể loại / Phiên bản /
  Ảnh chụp**), cặp nút **Cài đặt** hoặc **Gỡ cài đặt** và **Yêu thích** (chọn
  thì nền xanh nhạt `UI_GREEN_SOFT`, icon bookmark); phần cuộn được gồm dải ảnh
  chụp màn hình cuộn ngang (thumbnail bo góc 16 px, không có ảnh thì hiện bìa đồ
  hoạ theo màu thương hiệu), mục **Giới thiệu** (mô tả tự xuống dòng, tối đa 8
  dòng) và **Liên kết tải xuống** (link màu xanh dương, tối đa 3 dòng); thanh
  hành động đáy luôn cố định với nút **Cài đặt / Gỡ cài đặt** toàn chiều rộng.
- **Đã cài**: tiêu đề **Đã cài đặt**, dòng `N ứng dụng đã cài trên hệ thống`,
  danh sách các app thật đã cài cùng nút **Mở**; trống thì có trạng thái rỗng.
- **Thanh điều hướng đáy** 3 mục **Cửa hàng / Đã cài / Tải lại** (thành **Đang
  tải** khi đang có yêu cầu mạng): mục đang chọn có viên thuốc nền xanh nhạt sau
  icon và nhãn xanh đậm; mục **Tải lại** xếp hàng làm mới catalog + danh sách đã
  cài qua dịch vụ cửa hàng (ABI v9).
- **Snackbar** nổi màu tối `UI_SNACK` ở đáy màn hình cho mọi phản hồi (đã cài,
  đã gỡ, yêu thích, lỗi mạng, đã tải n) và tự ẩn sau 2,6 s trong `on_tick`.
- App không có icon bitmap trong catalog sẽ dùng ô chữ cái bo góc màu thương
  hiệu (lấy đúng chữ cái Unicode đầu tiên của tên, kể cả chữ có dấu) để không bị
  chìm trên nền trắng hay trùng màu header/bìa.
- **Font chữ**: runtime chỉ có face 8×8 và bỏ qua `manifest.font`, nên app tự
  mang **Roboto (Google Fonts, SIL OFL)** từ `fonts/Roboto/static/` dưới dạng
  **glyph alpha 4-bit khử răng cưa** trong `src/font_data.c`: face body 22 px
  (regular + bold, ô 27 px, ascent 21) và face title 30 px (bold, ô 37 px,
  ascent 29), 303 code point gồm đủ chữ tiếng Việt dựng sẵn (Ă Đ Ơ Ư, thanh
  ngang/lưỡi liềm, dấu hỏi/ngã/nặng), dấu câu và ký hiệu ₫ €. Chữ được giải mã
  UTF-8, trộn theo bảng LUT 16 mức vào nền rồi blit từng dòng qua
  `api->blit_pixels` (một lệnh blit cho mỗi dòng chữ, tối đa 720×48 px); bảng
  glyph chọn hoàn toàn bằng code (không bảng con trỏ trong data) nên `.qen` nạp
  được không cần relocation. Sinh lại bằng `tools/make_font.py` (cần PySide6 và
  fontTools, ví dụ Python của VQEAFEngine `.venv`). **Không dùng font pixel.**

Các khối dựng sẵn trong `src/main.c`: `fill_rounded_rect` (bo góc không khử răng
cưa), `blit_pixels` (icon/ảnh chụp RGB565, ghép mask bo góc lúc vẽ vì API không
có alpha), `text`/`text_center`/`text_right` (vẽ chữ alpha 4-bit), `fit_text`
(rút gọn theo pixel với `…`), `wrap_text`/`wrap_lines` (xuống dòng tham lam theo
code point cho mô tả/link), palette `UI_*` và bảng màu thương hiệu
`k_brand_bg[6]` / `k_brand_accent[6]`. Kéo danh sách để cuộn dọc, kéo ngang trên
dải ảnh chụp để cuộn ảnh, kéo ngang trên thẻ nổi bật để chuyển trang.

## Giới hạn đã biết

- Cài/gỡ thật chỉ hoạt động khi app nói được với dịch vụ cửa hàng (ABI v9, có
  mạng tới `catalog_server.py`). Không có dịch vụ thì app vẫn duyệt catalog nhúng
  và hiển thị banner/màn hình chẩn đoán kèm địa chỉ + mã lỗi + gợi ý; trạng thái
  "đã cài" được đọc lại từ dịch vụ mỗi lần mở app, không lưu trong app.
- **Không có dịch vụ Python trên điện thoại**: ảnh Alpine không có Python 3;
  `catalog_server.py` phải chạy trên PC (`--host 0.0.0.0`) và app trỏ tới IP LAN
  của PC, hoặc chờ dịch vụ native trong OS tương lai (khi đó giữ mặc định
  `127.0.0.1:8099`).
- **Không có TLS trong ABI v9** → app không gọi được Airtable trực tiếp;
  chỉ tải được catalog và yêu cầu cài qua HTTP thuần từ dịch vụ cửa hàng.
- Tải `.qeapp` do dịch vụ cửa hàng thực hiện trên host (dùng `urllib`, có
  `--timeout`, mặc định 30 s); app chỉ chờ và hỏi tiến trình mỗi 250 ms, tự bỏ
  yêu cầu sau 45 s không có dữ liệu.
- Mỗi lúc app chỉ có một yêu cầu mạng đang bay và một lượt cài đặt; bấm **Cài
  đặt** cho app khác khi đang cài sẽ báo đang cài ứng dụng khác.
- Ảnh chụp màn hình được nhúng dưới dạng thumbnail RGB565 (160 px rộng, tối đa
  6 ảnh/app, hiển thị thành dải cuộn ngang bo góc ở trang chi tiết); URL gốc
  vẫn nằm trong `data/catalog.json`. Điều chỉnh bằng `--shot-width` /
  `--shot-max` khi pull.
- Giới hạn dung lượng gói đã được gỡ trong SDK hiện tại (mặc định không giới
  hạn, chỉ còn hard guard 4 GiB chống zip bomb); `.qeapp` của dự án hiện
  khoảng 1 MB (phần lớn là bảng font 4-bit).
- Credentials: `connect.txt`/`connect.enc` chứa token - đừng commit/chia sẻ
  (đã có trong `.gitignore`). Không file nào được đóng gói vào `.qeapp` (có
  test kiểm tra điều đó).

## Bảo mật thông tin kết nối

`connect.txt` được thay bằng bản mã hoá `connect.enc` bằng **Windows DPAPI**
(khoá suy ra từ tài khoản Windows đang đăng nhập): bản mã không mở được ở máy
hoặc người dùng khác, không có mật khẩu nào lưu kèm. `airtable_sync.py` tự
giải mã khi `connect.txt` không tồn tại; biến môi trường
`AIRTABLE_API`/`AIRTABLE_TOKEN` vẫn được ưu tiên.

```powershell
python tools\connect_vault.py encrypt --remove   # tạo connect.enc, xoá bản rõ
python tools\connect_vault.py show              # xem (token bị che)
python tools\connect_vault.py decrypt           # khôi phục connect.txt
```

DPAPI bảo vệ bản sao lưu/khoá máy khác hoặc người dùng khác - nó không chống
được mã độc chạy dưới chính tài khoản của bạn (như mọi giải pháp mã hoá at-rest).

Lịch sử thay đổi: [CHANGELOG.md](CHANGELOG.md).
