# Định dạng thư viện `.vqe`

`.vqe` là định dạng gói thư viện chuẩn của họ QEAF — tương đương `.aar` /
`.jar` của Android — do **VQGraphies** định nghĩa
(`D:\os-system\LibraryS\VQGraphies\docs\VQE.md`) và được VQEAFEngine dùng cho
**mọi thư viện mình phát hành**. Một `.vqe` mang trọn một lớp thư viện: manifest,
header công khai, (tuỳ loại) archive tĩnh dựng sẵn, nguồn, tài nguyên và tài liệu,
để trình biên dịch tiêu thụ nó mà không cần cây mã nguồn.

Bộ đóng gói nằm ở `sdk/tools/vqe.py`; kết quả ghi vào `dist/vqe/`:

- **5 lớp VQGraphies** — cùng id, tên file, bố cục với gói gốc upstream, nhưng
  dựng lại từ bản sao `libs/vqgraphies/` bằng toolchain zig của SDK;
- **20 thư viện header-only** của framework (`framework/application_api/`) —
  `kind: "header"`, id `org.vqeafengine.<tên>`; riêng **QEAF JSON** lấy từ
  `libs/qeafjson/` (`org.vqeafengine.json`). `button-effects`, `box-shadow`,
  `popup-notify`, `http`, `radio`, `volume`, `fonts` và các thư viện khác đóng
  gói header C cùng nguồn Rust tham chiếu từ `libs/<tên>/rust/` (ví dụ
  `libs/volume/rust/` cho `volume`, `libs/fonts/rust/` cho `fonts`);
- **5 gói thành phần UI hệ điều hành NovaLinux** (đồng bộ từ LinuxViolet
  `tools/ui-kit/` qua `libs/novalinux-osui/vqe/`): `org.novalinux.clipboard`,
  `org.novalinux.gesture`, `org.novalinux.ui`, `org.novalinux.statusbar`,
  `org.novalinux.keyboard` — `kind: "component"`, static archive arm64 + header C
  + source + docs, cùng bundle `org.novalinux.osui` chứa 5 gói này;
- **1 bundle** `org.vqeafengine` — `vqeafengine-libraries-0.1.0.vqe` chứa toàn
  bộ 30 gói thành phần ở trên (5 lớp + 20 header + 5 UI OS) làm `payload/*.vqe`.

> Quy ước khi tạo thư viện mới hoặc cập nhật thư viện: viết bằng Rust tại
> `libs/<tên>/rust/` rồi tự đóng gói lại thành `.vqe` qua `sdk/tools/vqe.py pack`
> (không tạo ZIP tay) — xem [RUST_LIBRARIES.md](RUST_LIBRARIES.md) và prompt
> [`ai/prompts/rust-library-vqe-prompt.md`](../ai/prompts/rust-library-vqe-prompt.md).

## 1. Cấu trúc container

`.vqe` là file ZIP với `manifest.vqe.json` ở gốc, mở đầu bằng
`"format": "vqe"` (phiên bản định dạng 1):

```
manifest.vqe.json      danh tính, phụ thuộc, thành phần, mọi đường dẫn được khai báo
checksums.sha256       SHA-256 của mọi entry còn lại, dòng "<hash>  <path>"
include/               header công khai (include/vqe.h, include/<lớp>/*.h)
lib/                   archive tĩnh dựng sẵn (chỉ lớp engine/component)
src/                   mã nguồn lớp, để dựng lại từ nguồn
assets/                tài nguyên lúc chạy; assets[].install quy định nơi cài
docs/                  tài liệu của gói
examples/              ví dụ cho bên tiêu thụ (bundle)
payload/               (chỉ bundle) các file .vqe thành viên
```

`checksums.sha256` phủ `manifest.vqe.json` và mọi file khác trừ chính nó; chỉ
một byte đổi là `verify` thất bại.

### Manifest

Các trường giống hệt đặc tả upstream:

| Trường | Ý nghĩa |
| --- | --- |
| `format`, `format_version` | `"vqe"`, `1` (bắt buộc) |
| `id` | id reverse-DNS; phụ thuộc trỏ tới id này |
| `name`, `version` | tên hiển thị và phiên bản `X.Y.Z` |
| `kind` | `engine` (nền), `component` (lớp thành phần), `header` (chỉ header, của repo này), `bundle` (gói chứa các `.vqe` khác) |
| `description` | mô tả một dòng |
| `architecture`, `target` | kiến trúc archive chạy được, triple trình biên dịch đã dựng |
| `dependencies` | danh sách có thứ tự `{id, version}`; ràng buộc `=X.Y.Z`, `>=X.Y.Z` hoặc `X.Y.Z` trần |
| `components` | thành phần xuất ra: `name`, `symbol` (hàm hoặc mẫu `prefix_*`), `header`, `summary` |
| `include_dirs` | thư mục đưa vào đường dẫn include |
| `headers` | header công khai (mỗi file phải có trong gói) |
| `libs` | archive tĩnh: `group`, `path`, `type` (`static`), `system` (chỉ engine thêm `-lm`) |
| `assets` | file lúc chạy: `path` trong gói, `role`, `install` đích khi resolve |
| `docs`, `examples` | tài liệu và mẫu đi kèm |
| `members` | chỉ bundle: `{id, version, path}` của từng `payload/*.vqe`; file thành viên phải hợp lệ, không phải bundle lồng nhau, đúng id/version |

Khác biệt với upstream (VQE format 1, phần mở rộng tương thích ngược):

- thêm `kind: "header"` cho thư viện chỉ có header: bắt buộc có `headers`,
  **không** được có `libs`; `target` là `"any"`, `architecture` gồm
  `x86_64` và `arm64`;
- gói header và bundle mang phiên bản SDK (`0.1.0`), các lớp VQGraphies mang
  phiên bản VQGraphies (`0.2.0`, đọc từ `VQG_VERSION_STRING` trong
  `libs/vqgraphies/include/vqg/vqg_types.h`);
- lớp engine/component dựng bằng `zig cc -target x86_64-windows-gnu` (cùng
  toolchain SDK dùng để build `.qen`), không phải GCC MSYS2 như upstream.

## 2. Các gói được dựng

`python sdk/tools/vqe.py pack` dựng archive từng lớp rồi ghi 32 file vào
`dist/vqe/` cùng `SHA256SUMS.txt`:

| File | id | kind | phụ thuộc | lib | phiên bản |
| --- | --- | --- | --- | --- | --- |
| `vqgraphies-engine-0.2.0.vqe` | `org.vqgraphies.engine` | `engine` | — | `libvqe.a` | 0.2.0 |
| `vqgraphies-vqg-0.2.0.vqe` | `org.vqgraphies.vqg` | `component` | engine | `libvqg.a` | 0.2.0 |
| `vqgraphies-qeaf-0.2.0.vqe` | `org.vqgraphies.qeaf` | `component` | engine | `libqeaf.a` | 0.2.0 |
| `vqgraphies-amber-0.2.0.vqe` | `org.vqgraphies.amber` | `component` | engine, qeaf | `libamber.a` | 0.2.0 |
| `vqgraphies-vqeabi-0.2.0.vqe` | `org.vqgraphies.vqeabi` | `component` | engine, qeaf | `libvqeabi.a` | 0.2.0 |
| `vqeafengine-qeaf-0.1.0.vqe` | `org.vqeafengine.qeaf` | `header` | — | — | 0.1.0 |
| `vqeafengine-material-0.1.0.vqe` | `org.vqeafengine.material` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-button-effects-0.1.0.vqe` | `org.vqeafengine.button-effects` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-box-shadow-0.1.0.vqe` | `org.vqeafengine.box-shadow` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-http-0.1.0.vqe` | `org.vqeafengine.http` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-dynamic-components-0.1.0.vqe` | `org.vqeafengine.dynamic-components` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-popup-notify-0.1.0.vqe` | `org.vqeafengine.popup-notify` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-radio-0.1.0.vqe` | `org.vqeafengine.radio` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-design-materials-0.1.0.vqe` | `org.vqeafengine.design-materials` | `header` | qeaf, responsive | — | 0.1.0 |
| `vqeafengine-responsive-0.1.0.vqe` | `org.vqeafengine.responsive` | `header` | — | — | 0.1.0 |
| `vqeafengine-floating-view-0.1.0.vqe` | `org.vqeafengine.floating-view` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-plyr-0.1.0.vqe` | `org.vqeafengine.plyr` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-flubber-0.1.0.vqe` | `org.vqeafengine.flubber` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-game2d-0.1.0.vqe` | `org.vqeafengine.game2d` | `header` | qeaf, material | — | 0.1.0 |
| `vqeafengine-game3d-0.1.0.vqe` | `org.vqeafengine.game3d` | `header` | game2d | — | 0.1.0 |
| `vqeafengine-gamepad-ui-0.1.0.vqe` | `org.vqeafengine.gamepad-ui` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-media-0.1.0.vqe` | `org.vqeafengine.media` | `header` | qeaf, material | — | 0.1.0 |
| `vqeafengine-net-0.1.0.vqe` | `org.vqeafengine.net` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-os-services-0.1.0.vqe` | `org.vqeafengine.os-services` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-json-0.1.0.vqe` | `org.vqeafengine.json` | `header` | — | — | 0.1.0 |
| `vqeafengine-volume-0.1.0.vqe` | `org.vqeafengine.volume` | `header` | qeaf | — | 0.1.0 |
| `vqeafengine-fonts-0.1.0.vqe` | `org.vqeafengine.fonts` | `header` | qeaf | — | 0.1.0 |
| `novalinux-clipboard-0.1.0.vqe` | `org.novalinux.clipboard` | `component` | — | `libnova-clipboard.a` | 0.1.0 |
| `novalinux-gesture-0.1.0.vqe` | `org.novalinux.gesture` | `component` | — | `libnova-gesture.a` | 0.1.0 |
| `novalinux-ui-0.1.0.vqe` | `org.novalinux.ui` | `component` | gesture | `libnova-ui.a` | 0.1.0 |
| `novalinux-statusbar-0.1.0.vqe` | `org.novalinux.statusbar` | `component` | ui | `libnova-status.a` | 0.1.0 |
| `novalinux-keyboard-0.1.0.vqe` | `org.novalinux.keyboard` | `component` | ui, clipboard | `libnova-keyboard.a` | 0.1.0 |
| `novalinux-osui-0.1.0.vqe` | `org.novalinux.osui` | `bundle` | 5 gói NovaLinux trên | — | 0.1.0 |
| `vqeafengine-libraries-0.1.0.vqe` | `org.vqeafengine` | `bundle` | 30 gói trên (không gồm bundle con) | — | 0.1.0 |

Thứ tự phụ thuộc: `amber → qeaf → engine`, `vqeabi → qeaf → engine`,
`vqg → engine`; `material → qeaf`, `button-effects → qeaf`,
`box-shadow → qeaf`, `http → qeaf`, `dynamic-components → qeaf`, `popup-notify → qeaf`, `radio → qeaf`, `design-materials → qeaf, responsive`, `floating-view → qeaf`, `plyr → qeaf`, `flubber → qeaf`,
`game2d → material → qeaf`,
`game3d → game2d`, `gamepad-ui → qeaf`, `media → material → qeaf`,
`net → qeaf`, `os-services → qeaf`, `volume → qeaf`, `fonts → qeaf`.

### Lớp VQGraphies (dựng từ `libs/vqgraphies`)

| Gói | Thành phần | Nội dung |
| --- | --- | --- |
| engine | 5: `runtime`, `draw`, `font`, `display`, `path` | `include/vqe.h`, `lib/libvqe.a` (+`-lm`), `src/vqe*.c`, `vqe_internal.h`, `src/vendor/stb_truetype.h`, `assets/fonts/Montserrat-Medium.ttf` + `NOTICE.md` (cài vào `engine/fonts/`), `docs/ENGINE.md` |
| vqg | 19: `skin`, `paint`, `node`, `kit` + 15 widget `view_*` | `include/vqg/*.h` (7 header), `lib/libvqg.a`, `src/vqg*.c`, `src/vqg_look.h`, `docs/{GUIDE,API,LAYOUT,NAMING}.md` |
| qeaf | 18: `button` … `context_menu` | `include/qeaf/qeaf.h`, `qeaf_rs.h`, `lib/libqeaf.a`, `src/qeaf*.c`, `src/qeaf_internal.h`, `docs/QEAF.md` |
| amber | 14: `card`, `ring`, `rings`, `dial`, `bars`, `trend`, `slider`, `meter`, `toggle`, `pill`, `blob`, `tile`, `row`, `icon` | `include/amber/amber.h`, `lib/libamber.a`, `src/amber*.c`, `src/amber_internal.h`, `docs/AMBER.md` |
| vqeabi | 5: `bridge`, `lifecycle`, `runtime`, `app_api`, `module_abi` | `include/vqeabi/*.h` (5 header, gồm bản sao `qeaf_api.h` / `qeaf_native_abi.h`), `lib/libvqeabi.a`, `src/vqeabi*.c` (kể cả `vqeabi_rt.c` — cố ý không archive), `docs/VQEABI.md` |

Bố cục gói phẳng hoá giống gói upstream (`include/`, `src/`, `engine/fonts/`)
dù cây bản sao giữ engine ở `libs/vqgraphies/engine/`. Bản sao không có
`examples/` nên các gói lớp để `examples: []`.

### Thư viện header-only của framework

Mỗi gói `kind: "header"` chép header của mình vào `include/<tên>.h` (gốc
`include/`, không phải thư mục con) và khai báo phụ thuộc theo đúng chuỗi
`#include` trong header:

| Gói | Header | Thành phần |
| --- | --- | --- |
| `qeaf` | `qeaf_api.h`, `qeaf_native_abi.h`, `qeaf_drives_api.h` | `app_api` (bảng gọi ABI v1..v9), `module_abi`, `drives`; kèm `docs/ABI_V7..V9.md` |
| `material` | `qeaf_material.h` | `button`, `card`, `app_bar`, `text`, `list`, `scrollbar` |
| `popup-notify` | `qeaf_popup_notify.h` | `center`, `layout`, `draw`; nguồn Rust `src/popup_notify.rs`, kèm `docs/POPUP_NOTIFY.md` |
| `game2d` | `qeaf_game.h` | `frame`, `paint`, `atlas`, `tilemap`, `scene`, `camera`, `entity`, `anim`, `particles`, `input`, `joystick`, `dpad`, `button`; kèm `docs/GRAPHICS_LIBRARY.md` |
| `game3d` | `qeaf_game3d.h` | `frame`, `math`, `camera`, `raster`, `mesh`, `billboard`, `iso`, `particles`; kèm `docs/GAME_3D.md` |
| `gamepad-ui` | `qeaf_gamepad_ui.h` | `layout`, `feed`, `axis`, `buttons`, `draw` |
| `media` | `qeaf_videoplayer.h`, `qeaf_musicplayer.h` | `videoplayer`, `musicplayer`; kèm `docs/MEDIA_LIBRARIES.md` |
| `net` | `qeaf_net.h` | `resolve`, `open`, `state`, `send`, `recv`, `close`; kèm `docs/NETWORK.md`, `ABI_V9.md` |
| `os-services` | `qeaf_os_services.h`, `qeaf_storage.h`, `qeaf_time.h` | `clipboard`, `ime`, `font_scale`, `storage`, `time`; kèm `docs/OS_SERVICES.md`, `KEYBOARD.md`, `ABI_V7.md`, `ABI_V8.md` |
| `json` | `qeaf_json.h` | `parse`, `read`, `write`; nguồn ở `libs/qeafjson/`, kèm `docs/JSON.md` |
| `volume` | `qeaf_volume.h` | `state`, `levels`, `keys`, `touch`, `draw`; nguồn Rust `src/volume.rs` (`libs/volume/rust/`), kèm `docs/VOLUME.md` |
| `fonts` | `qeaf_fonts.h` | `families`, `style`, `measure`, `draw`; nguồn Rust `src/fonts.rs` (`libs/fonts/rust/`), kèm `docs/FONTS_LIBRARY.md` |

Lưu ý: `include/qeaf_api.h` (framework) và `include/vqeabi/qeaf_api.h` (bản
sao trong VQEABI) là hai bản sao **giống hệt nhau**, cùng guard
`VQEAF_QEAF_API_H`; một chương trình tiêu thụ cả hai không bị xung đột.

### Bundle

`vqeafengine-libraries-0.1.0.vqe` chứa `README.md`, `docs/VQE.md`,
`docs/VQGRAPHIES.md`, `examples/smoke.c` (nguồn `sdk/tools/vqe_smoke.c`) và
30 `payload/*.vqe` (gồm 5 gói UI OS `org.novalinux.*`). Bundle tự chứa:
`resolve` nó không cần file bên cạnh. `libs/novalinux-osui/vqe/` giữ bản sao
`.vqe` sinh từ LinuxViolet; `pack` tự chép vào `dist/vqe/` và thêm vào bundle;
bundle `novalinux-osui-0.1.0.vqe` resolve riêng 5 gói UI OS.

## 3. Lệnh

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-libraries-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/*.vqe
python sdk/tools/vqe.py extract dist/vqe/vqgraphies-amber-0.2.0.vqe build/amber-raw
python sdk/tools/vqe.py resolve dist/vqe/vqeafengine-libraries-0.1.0.vqe build/suite
python sdk/tools/vqe.py resolve dist/vqe/vqgraphies-amber-0.2.0.vqe build/amber --repo dist/vqe
```

| Lệnh | Công dụng |
| --- | --- |
| `pack` | dựng archive từng lớp, ghi 32 file `.vqe` + `SHA256SUMS.txt`, verify tất cả, rồi kiểm chứng consumer |
| `list` | tóm tắt manifest + liệt kê entry (như `jar tf`) |
| `verify` | kiểm container, manifest, checksum và đường dẫn được khai báo |
| `extract` | giải nén một gói vào thư mục rỗng |
| `resolve` | giải nén gói + mọi phụ thuộc thành một cây cho consumer; ghi `vqe-resolve.json` |

`pack` cần toolchain zig — lấy qua `sdk/compiler/toolchain.py` (`find_zig`),
hỗ trợ biến `VQEAF_ZIG` như các lệnh khác của SDK. Python chỉ dùng thư viện
chuẩn.

## 4. Kiểm chứng

`verify` (chạy lại cho từng gói, kể cả từng thành viên bundle trong `pack`):

- tên entry an toàn (không tuyệt đối, không `..`, `\`, dấu ổ đĩa), ZIP không
  trùng entry, không entry hỏng;
- `checksums.sha256` liệt kê đúng mọi entry còn lại, hash khớp;
- các trường manifest bắt buộc đúng kiểu; id reverse-DNS, phiên bản `X.Y.Z`,
  kind hợp lệ;
- mọi đường dẫn trong `components[].header`, `headers`, `libs`, `assets`,
  `docs`, `examples`, `members` đều tồn tại; `include_dirs` không rỗng;
  `install` của asset tương đối và an toàn;
- gói `header`: có header, không có `libs`; gói `engine`/`component`: có
  header và ít nhất một `libs`; bundle: có `members`, không có
  components/headers/libs, thành viên hợp lệ và không lồng nhau.

`verify_consumers` sau khi ghi đủ gói:

1. `resolve` từng file `.vqe` trong `dist/vqe/` (trừ chính bundle — bundle
   resolve 19 thành viên) vào cây tạm;
2. biên dịch một probe C chỉ với `-I <tree>/include` bằng
   `zig cc -target x86_64-windows-gnu -std=c11`, probe `#include` mọi header
   công khai của gói (bundle: tất cả header của mọi gói);
3. với mỗi `libs` trong manifest, `zig ar t` phải liệt kê được object.

## 5. Tiêu thụ

`resolve` giải nén gói và phụ thuộc vào một cây sẵn sàng build, xếp thư viện
theo thứ tự phụ thuộc phụ thuộc-trước-nhà-cung-cấp:

```
build/suite/
  include/           header công khai gộp của mọi gói đã resolve
  lib/               libvqeabi.a libamber.a libqeaf.a libvqg.a libvqe.a
  src/               nguồn các lớp (dựng lại từ nguồn trên mọi target)
  engine/fonts/      asset cài theo `assets[].install`
  docs/, examples/, README.md
  vqe-resolve.json   id/phiên bản đã resolve, include_dirs, libs, thứ tự link
```

Link thư viện phụ thuộc trước thư viện cung cấp:

```sh
zig cc -target x86_64-windows-gnu -std=c11 -O2 -I build/suite/include \
    build/suite/examples/smoke.c \
    build/suite/lib/libvqeabi.a build/suite/lib/libamber.a \
    build/suite/lib/libqeaf.a build/suite/lib/libvqg.a \
    build/suite/lib/libvqe.a -lm -o build/smoke.exe
build/smoke.exe    # chạy từ build/suite để engine/fonts được tìm thấy
```

`examples/smoke.c` kiểm `vqg_version()`, vẽ trang AMBER và đếm điểm ảnh amber,
nạp theme QEAF, cho VQEABI chạy trên bảng ABI v6 giả và chấp nhận bảng ABI v9
(lưới `vqeabi_net_*` trả `-1` khi ô trống), và gọi thử vài helper inline của
các gói header (game2d, game3d, gamepad-ui, storage, time).

Cây resolve chỉ có phần của những gì được yêu cầu: resolve
`vqeafengine-material-0.1.0.vqe --repo dist/vqe` ra `qeaf_api.h`,
`qeaf_material.h` và `vqe-resolve.json` không có `libs`; resolve
`vqgraphies-qeaf-0.2.0.vqe` ra `include/vqe.h`, `include/qeaf/` và
`lib/{libqeaf.a,libvqe.a}`.

## 6. Giới hạn

- Định dạng 1 chỉ có archive tĩnh (`"type": "static"`); không có gói thư viện
  động và không tách object theo hàm.
- Mỗi gói một `target`; archive dựng sẵn ở đây là `x86_64` (`x86_64-windows-gnu`
  của zig), gói header là `"any"`. Target khác (như arm64) dựng lại từ `src/`.
- `checksums.sha256` phát hiện hỏng/sửa byte, **không** chống giả mạo gói: chưa
  có chữ ký (`.vqea` có HMAC/Ed25519, xem `SIGNING.md`).
- Ràng buộc phiên bản chỉ `=`, `>=` hoặc trần; mỗi cây resolve một phiên bản
  cho mỗi id (hai gói khác nhau cùng id là lỗi xung đột).
- Phụ thuộc chỉ resolve từ `payload/` của bundle, file cạnh gói gốc, hoặc
  `--repo`; chưa có registry từ xa.
- Gói `.vqe` hiện là **chuẩn đóng gói/phát hành** thư viện của SDK; bước build
  `qeaf build` cho dự án bật `libraries: ["vqgraphies"]` (xem
  `VQGRAPHIES.md`) vẫn biên dịch trực tiếp từ `libs/vqgraphies` và
  `framework/application_api` qua `sdk/compiler/vqg.py`.
