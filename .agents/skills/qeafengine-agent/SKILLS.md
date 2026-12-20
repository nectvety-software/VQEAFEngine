# VQEAFEngine / QEAF — SKILLS

Cookbook thực thi cho AI agent. `PROMPT.md` là hợp đồng vận hành; file này là
các recipe cụ thể, đã chạy thật trên workspace này.

Không có MRE, không có `.vxp`, không có VXPEmu, không có `coremre`, không có
ARM GCC. Mọi recipe dưới đây chỉ dùng QEAPP + SDK QEAF + Rust tooling hiện có.

## Bản đồ lệnh nhanh

```powershell
cd D:\desktop-webapps\VQEAFEngine

# Trạng thái toolchain
.\.venv\Scripts\python.exe sdk\cli\qeaf.py doctor
cargo test --locked

# Tạo / build / kiểm tra / chạy
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create MyApp --native --arch x86_64
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build MyApp --config release
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate MyApp\build\releases\MyApp.qeapp
.\.venv\Scripts\python.exe sdk\cli\qeaf.py preview  MyApp\build\releases\MyApp.qeapp
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate MyApp\build\releases\MyApp.qeapp `
    --device violet --screenshot out.png

# Rust tooling (không phải runtime)
cargo run --locked -p qeaf-cli -- version
cargo run --locked -p qeaf-cli -- inspect  MyApp\build\releases\MyApp.qeapp --json
cargo run --locked -p qeaf-cli -- validate MyApp\build\releases\MyApp.qeapp
```

Chọn font app (mặc định **outline/TrueType**, không dùng pixel/bitmap font trừ
khi developer yêu cầu rõ ràng; phải theo cài đặt font/cỡ chữ của OS LinuxViolet
— xem Recipe 7): khai báo `manifest.json` → `"font": "kanit"` (hoặc combo
**Font** trong UI Designer) và **render outline thật** trong app
(`org.vqeafengine.fonts`/VQGraphies). `manifest.font` chỉ là metadata; cỡ chữ
app QEAF nhân theo `qeaf_font_scale_percent()`; xem
`ai/prompts/font-no-pixel-prompt.md` và `D:\os-system\LinuxViolet\docs\fonts.md`.

---

## Recipe 1 — Khảo sát trạng thái trước khi sửa

Không đoán. Ba lệnh dưới đây cho biết workspace có build và chạy được không:

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py doctor
cargo test --locked
Get-ChildItem build\qeapp-simulator
```

Kỳ vọng:

- `doctor` thấy Python, Zig, `rustc` và hai target `arm64`/`x86_64` của Rust.
- `cargo test --locked` xanh. Ngày 14/12/2026 workspace có **70 test**.
- `build\qeapp-simulator\qeaf-sim.exe` tồn tại. Đây là runtime host duy nhất.
- `sdk/` và `crates/` là hai thế giới khác nhau: `sdk/` là Python SDK đang
  build gói; `crates/` là bản port công cụ desktop.

`cargo test --offline` có thể lỗi resolution nếu cache registry thiếu crate
đúng version trong `Cargo.lock`. Khi đó dùng `--locked` hoặc `cargo fetch` rồi
thử lại; **không** sửa lockfile để chiều theo cache.

---

## Recipe 2 — Tạo QEAPP C native ABI v6

Cách nhanh nhất là để SDK scaffold:

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyApp" `
    --native --arch x86_64 --id org.example.myapp --package-name myapp
```

Hoặc copy `template_qeapp_native/`. Cấu trúc tối thiểu:

```text
project/
  manifest.json
  src/main.c
  assets/icon.rgba          64x64 BGRA = 16384 byte
  packaging/package.json
  build.py
  compiler/qecompile.py
```

`manifest.json` bắt buộc:

```json
{
  "format": "qeapp",
  "format_version": 2,
  "abi_version": 6,
  "runtime": "native",
  "id": "org.example.myapp",
  "name": "My App",
  "version": "1.0.0",
  "entry": "native/x86_64/app.qen",
  "icon": "assets/icon.rgba",
  "architecture": ["x86_64"],
  "permissions": ["ui.display"]
}
```

Quy tắc kiểm tra của SDK (sẽ chặn nếu sai):

| Trường | Điều kiện |
|---|---|
| `format` | đúng chuỗi `qeapp` |
| `format_version` | `2` |
| `runtime` | `native` |
| `abi_version` | 2–7, mới nhất là `7` (v6 vẫn mặc định để tương thích) |
| `architecture` | đúng **một** phần tử, `x86_64` trên host hiện tại |
| `entry` | đường dẫn tương đối an toàn, kết thúc `.qen` |
| `id` | dạng reverse-DNS, chỉ `[a-z0-9._-]` |
| `version` | semver `MAJOR.MINOR.PATCH` |
| `font` | id trong catalog hoặc bỏ trống |

Khung `src/main.c` tối thiểu:

```c
#include "qeaf_material.h"

static struct { const qeaf_app_api_v6 *api; } g_app;

void *create(const qeaf_app_api_v6 *api)
{
    if (api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_app.api = api;
    api->log_utf8("myapp: create");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    g_app.api->log_utf8("myapp: start");
    (void)g_app.api->fill_rounded_rect(0, 0, 720, 1560, 0, QEAF_MD_BACKGROUND);
    qeaf_md_app_bar(g_app.api, 132, "My App", "subtitle");
    return 0;
}

int stop(void *handle) { (void)handle; return 0; }
```

Bắt buộc: export `create`. Không dùng libc, `malloc`, syscall hay widget tree.

Build:

```powershell
cd "C:\Users\doxuanhop\Documents\VQEAF Projects\MyApp"
& "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe" build.py --config release
```

Compiler dùng `sdk/compiler/qecompile.py` và include
`framework/application_api`. Nếu báo `SDK not found`, đặt `VQEAF_SDK` trỏ
`sdk\cli\qeaf.py`.

---

## Recipe 3 — Tạo QEAPP Rust native (no_std)

App Rust chạy trong `.qen` dùng `sdk/rust/` và được scaffold bởi SDK. **Không**
dùng `cargo new`, không có crate `qeaf-api` trong repo hiện tại.

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyRustApp" `
    --rust --arch x86_64 --id org.example.rustapp --package-name my-rust-app
```

Lệnh trên copy `template_qeapp_rust/`, bao gồm một bản private của `sdk/rust`
trong `sdk/rust/` của dự án, và sinh stub `.qen` x86_64.

Cấu trúc chính:

```text
MyRustApp/
  manifest.json
  Cargo.toml               metadata cho editor; KHÔNG phải đường đóng gói
  src/main.rs              app entry, dùng #![no_std] + qeapp_app!
  sdk/rust/                bản copy API no_std
  native/x86_64/app.qen
  build.py
```

Build:

```powershell
cd "C:\Users\doxuanhop\Documents\VQEAF Projects\MyRustApp"
& "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe" build.py --config release
```

`qeaf.py build` gọi `sdk/compiler/qenrust.py`: tạo một crate `no_std` tổng hợp
từ `sdk/rust` + `src/main.rs`, chạy `rustc --emit=obj` cho
`x86_64-unknown-none` hoặc `aarch64-unknown-none`, rồi `qenlink.link_objects`.
`cargo build` không tạo `.qen`; đừng dùng nó để đóng gói.

Kiểm tra host cho API Rust (không cần simulator):

```powershell
cargo test --manifest-path sdk\rust\Cargo.toml
```

Manifest của project mặc định là arm64 cho thiết bị thật; máy host chỉ chạy
module x86_64 nên khi test/run trên host phải build `--target x86_64` (gói có
hậu tố `-x86_64`).

---

## Recipe 4 — Build, validate và chạy có bằng chứng

```powershell
cd D:\desktop-webapps\VQEAFEngine

# Build từ project
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "C:\...\MyApp" --config release

# Kiểm tra cấu trúc + chữ ký
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "C:\...\build\releases\myapp.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py preview  "C:\...\build\releases\myapp.qeapp"

# Chạy headless + ảnh panel
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate "C:\...\build\releases\myapp.qeapp" `
    --device violet --screenshot out.png
```

Output thật đã kiểm ngày 14/12/2026 (hash thay đổi theo app):

```text
QEAPP package valid
device: Redmi Note 7 Pro (violet) panel=1080x2340 canvas=720x1560 format=XRGB8888
state: destroyed
lifecycle: create start pause resume stop destroy
log (2):
  Hello Rust QEAPP: start
  ...
framebuffer: 720x1560 hash=0xa2a18615
outstanding allocs: 0
screenshot: out.png 1080x2340
```

Điều kiện để coi là PASS:

1. `validate` in `QEAPP package valid`.
2. `lifecycle` có đủ `create → start → pause → resume → stop → destroy` (thứ
   tự thực tế của simulator).
3. `framebuffer ... hash` khác `0x00000000` và khác canvas trắng.
4. Ảnh `out.png` mở được và đúng bố cục mong đợi.
5. `log` chứa dòng app tự phát, không chỉ log của runtime.

`qeaf.py simulate` không có cờ touch. Muốn kiểm input, dùng Recipe 5.

---

## Recipe 5 — Touch đúng toạ độ

Có hai hệ toạ độ, không thay thế nhau:

| Nơi | Hệ toạ độ |
|---|---|
| App `on_input(event)` | **canvas 720×1560** |
| `qeaf-sim --touches "x,y,pressed"` | **panel 1080×2340** = canvas × 1.5 |
| `qeaf.py simulate --screenshot` | ảnh panel 1080×2340 |

Ví dụ chạm nút ở canvas `(560, 1300)`:

```powershell
# panel: 560*1.5 = 840, 1300*1.5 = 1950
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" `
    --device violet --touches "840,1950,1;840,1950,0" --panel-fb tap.raw
```

Chứng minh touch có tác dụng bằng hai lần chạy:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet --fb before.raw
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet `
    --touches "840,1950,1;840,1950,0" --fb after.raw
```

Đọc dòng `framebuffer ... hash` và `input delivered` trong output. Hash phải
khác, `log` phải có đúng **một** dòng chuyển trạng thái. Nếu `input delivered`
tăng mà hash không đổi: app không xử lý sự kiện, thiếu `input.receive`, hoặc
template chỉ có một screen.

Lưu ý: `--fb` ghi framebuffer **canvas** dạng XRGB8888 theo thứ tự byte
**B, G, R, X**. Không dùng `--screenshot` để assert màu (đường đó ghi B,G,R vào
PNG RGB và làm sai màu); hãy đọc `--fb` và giải mã `(i+2, i+1, i)`.

Yêu cầu quyền: app chỉ nhận input khi manifest có `input.receive`.

---

## Recipe 6 — Material UI đúng thang chữ

Palette và thang chữ nằm trong `framework/application_api/qeaf_material.h`.
Dùng hằng số, không hardcode màu.

| Hằng số | Giá trị |
|---|---|
| `QEAF_MD_PRIMARY` | `rgb(11, 87, 208)` |
| `QEAF_MD_BACKGROUND` | `rgb(248, 250, 253)` |
| `QEAF_MD_SURFACE` | `#FFFFFF` |
| `QEAF_MD_ON_SURFACE` | `rgb(27, 27, 31)` |
| `QEAF_MD_ON_VARIANT` | `rgb(95, 99, 104)` |
| `QEAF_MD_OUTLINE` | `rgb(218, 220, 224)` |
| `QEAF_MD_ERROR` | `rgb(179, 38, 30)` |

Thang chữ (`QEAF_TEXT_SIZE_*`):

| Tên | px | Dùng cho |
|---|---|---|
| `CAPTION` | 16 | nhãn phụ, meta |
| `LABEL` | 20 | nhãn nút, chip |
| `BODY` | 24 | nội dung chính |
| `TITLE` | 32 | tiêu đề card |
| `HEADLINE` | 48 | tiêu đề màn hình |
| `DISPLAY` | 64 | hero |

Vẽ chữ phải dùng `draw_text_ex` (v6) để chỉ định rõ foreground/background —
`draw_text` cũ dùng màu mặc định và từng gây chữ trắng trên nền trắng.

```c
qeaf_md_text(api, 88, 224, "Large readable type", QEAF_TEXT_SIZE_TITLE,
             QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_SURFACE, QEAF_MD_SURFACE);
```

Thứ tự vẽ đúng: nền → elevation → card → text → button. Vẽ card sau text sẽ
che chữ. `qeaf_md_app_bar(api, 132, title, subtitle)` vẽ cả nền app bar và hai
dòng chữ; không vẽ thêm nền riêng bên dưới.

---

## Recipe 7 — Chọn font cho ứng dụng (catalog 15 family)

> **Quy tắc font mới (2026-12-20):** thiết kế UI mặc định dùng **font
> outline/TrueType**; **không dùng font pixel/bitmap/8×8/8×16**, kể cả
> `bitcount-single` hay face 8×8 runtime, **trừ khi nhà phát triển yêu cầu rõ
> ràng**. Chỉ đổi `manifest.font` **không** làm app đổi font; app phải render
> outline qua `org.vqeafengine.fonts` (`qeaf_fonts.h`) hoặc VQGraphies. Prompt
> đầy đủ: `ai/prompts/font-no-pixel-prompt.md`; rule ngắn:
> `references/font-rule.md`.
>
> **Theo cài đặt font của OS LinuxViolet (bắt buộc):**
> - **Cỡ chữ:** đọc `qeaf_font_scale_percent(api)` **một lần lúc khởi động**
>   (ABI v8; runtime đọc `/opt/state/font_scale`, mặc định 100, **kẹp
>   85–150**; ABI v6/v7 hoặc thiếu v8 trả `100`). Nhân mọi cỡ chữ Material
>   qua `qeaf_fonts_scaled_size(logical, percent)` / `fonts::scaled_size`
>   hoặc quy đổi ô 8 px tương đương. Không hard-code zoom riêng, không poll.
> - **Phông/độ đậm/nghiêng:** ABI v8/v9 **chưa** có API cho `font_family`,
>   `font_weight`, `font_italic`; `.qeapp` không được đọc trực tiếp
>   `/opt/state/font_*` và không được tuyên bố các cài đặt đó đã áp dụng —
>   dùng font outline riêng của app (`org.vqeafengine.fonts`/VQGraphies).
> - App native OS (nova-ui) dùng `nv_text`/`nv_textw` để toolkit tự áp scale
>   + family/weight/italic; không nhân đôi và không áp thêm `display_scale`
>   (zoom bố cục shell). Nguồn sự thật:
>   `D:\os-system\LinuxViolet\docs\fonts.md`.

Font của app **không** phải font của IDE. Nguồn sự thật duy nhất là
`fonts/font_catalog.json`; các nơi đọc nó:

| Nơi | Vai trò |
|---|---|
| `app/font_manager.py` | IDE + preview designer |
| `sdk/cli/qeaf.py` (`KNOWN_FONTS`, `validate_manifest`) | chặn font sai khi build/validate |
| `qeaf-sim.exe` | runtime host; hiện render bằng font mặc định, **chưa** đổi theo `manifest.font` (kiểm 14/12/2026) |

15 id, mặc định là `ubuntu`; `roboto` là fallback tiếng Việt. Sáu id gốc:
`google-sans-flex` · `roboto` · `ubuntu` · `kanit` · `prompt` ·
`bitcount-single` (pixel-style, **không dùng cho UI mặc định**); sau đó `montserrat` · `tiktok-sans` · `noto-sans-cuneiform` ·
`be-vietnam-pro` · `inter` · `open-sans` · `noto-sans` · `oswald` ·
`playfair-display`.

Cách chọn, theo thứ tự ưu tiên:

1. **UI Designer** → combo **Font** ở header. Ghi ngay `design/ui.json`,
   `manifest.json` và `src/ui_design.h` (`#define VQEAF_DESIGN_FONT`).
2. **Bằng tay**: thêm `"font": "kanit"` vào `manifest.json`.

Áp cỡ chữ OS khi vẽ outline (ví dụ C):

```c
#include "qeaf_os_services.h"
#include "qeaf_fonts.h"

int pct = qeaf_font_scale_percent(api); /* đọc một lần lúc khởi động: 85..150 */
qeaf_fonts_style_t st = qeaf_fonts_style(
    QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
    qeaf_fonts_scaled_size(24, pct), 0xFFFF, 0x0000);
int w = qeaf_fonts_measure(&st, "Xin chào");
```

Kiểm tra trên runtime: đặt `/opt/state/font_scale` = 85/150, gọi
`qeaf_font_scale_percent()` (hoặc chạy app trên `qeaf-run-host`) và xem cỡ chữ
nhân đúng; ở 85/100/150% bố cục không cắt chữ quan trọng.

Verify metadata và validation (host không đổi render):

```powershell
cd D:\desktop-webapps\VQEAFEngine
$py = ".\.venv\Scripts\python.exe"
$d = "tmp\font-proof\kanit"
if (Test-Path $d) { cmd /c rmdir /s /q $d }
& $py sdk\cli\qeaf.py create $d --native --arch x86_64 `
    --id org.example.fontkanit --package-name font-kanit
& $py -c "import json,pathlib,sys; p=pathlib.Path(sys.argv[1]); m=json.loads(p.read_text(encoding='utf-8')); m['font']=sys.argv[2]; p.write_text(json.dumps(m,indent=2)+chr(10),encoding='utf-8')" `
    "$d\manifest.json" kanit
& $py sdk\cli\qeaf.py build $d --config release
& $py sdk\cli\qeaf.py validate "$d\build\releases\font-kanit.qeapp"
& $py sdk\cli\qeaf.py simulate "$d\build\releases\font-kanit.qeapp" `
    --device violet --screenshot tmp\font-kanit.png
```

Kỳ vọng: build/validate OK, manifest trong gói có `"font": "kanit"`, ảnh mở
được. **`framebuffer ... hash` trên host không đổi khi đổi font** — đã kiểm với
`kanit` và `bitcount-single` (cùng hash). Đó là giới hạn của `qeaf-sim`, không
phải bằng chứng font đã áp dụng; đừng báo PASS font render dựa trên hash host.

Font sai bị chặn:

```text
ERROR: font must be one of: google-sans-flex, roboto, ubuntu, kanit, prompt, bitcount-single, montserrat, tiktok-sans, noto-sans-cuneiform, be-vietnam-pro, inter, open-sans, noto-sans, oswald, playfair-display
```

Quy tắc:

- Thêm family mới = thêm vào `font_catalog.json` **và** `KNOWN_FONTS` trong
  `sdk/cli/qeaf.py` **và** runtime thiết bị (và simulator nếu nó hỗ trợ font).
  Không đổi id đã phát hành.
- Trỏ vào file `.ttf` cụ thể không được: gói `.qeapp` không mang font; font
  render do runtime/thiết bị cung cấp.
- Python SDK từ chối id lạ; không dựa vào fallback im lặng.

---

## Recipe 8 — Virtual list view + cuộn + scrollbar

`.qen` không có widget tree và không có ticker, nên app tự giữ offset. Header
cung cấp toán học thuần:

```c
static qeaf_md_list_view_t g_list = { 0, 1200, 0 };  /* offset, view_h, content_h */

/* khi biết số dòng */
g_list.content_h = row_count * ROW_H;

/* khi có drag */
int y = qeaf_md_list_scroll(&g_list, dy);

/* khi vẽ */
int first, last;
qeaf_md_list_visible(&g_list, ROW_H, &first, &last);
for (int i = first; i < last; i++) {
    int y = LIST_Y + i * ROW_H - g_list.offset;
    qeaf_md_list_row(api, 48, y, 624, ROW_H, title, subtitle, colour);
}
qeaf_md_scrollbar(api, &g_list, 700, LIST_Y, g_list.view_h);
```

Quy tắc:

- Chỉ vẽ dòng trong `[first, last)`. Vẽ toàn bộ danh sách làm hỏng mục tiêu
  hiệu năng của runtime.
- `qeaf_md_list_scroll` đã clamp; không tự clamp lần nữa.
- Load-more: khi `offset + view_h` gần `content_h` (trong một `ROW_H`), tăng
  `content_h` và log `loaded more`. Không tăng vô hạn mà không có dữ liệu.
- Fling: cộng vận tốc giảm dần vào `offset` mỗi khung; dừng khi `|v| < 1`.
- Scrollbar chỉ vẽ khi `content_h > view_h`.

---

## Recipe 9 — Game 2D và 2.5D/3D

Hai header **header-only**, không thêm ABI, không sửa OS:

| Header | Nội dung |
|---|---|
| `framework/application_api/qeaf_game.h` | tile map, entity, sprite atlas, camera, D-pad, RNG, SFX |
| `framework/application_api/qeaf_game3d.h` | iso projection, camera + depth buffer, mesh, billboard, particle/flash/shake |

Game build ra `.qeapp` bình thường. ABI v6 **không có đồng hồ/audio**; engine
chạy theo `dt_ms` do app truyền vào, mỗi touch thường là một tick 16 ms. ABI v7
thêm `now_ms`/`on_tick` (LinuxViolet) và storage, nhưng không thêm audio.

```c
qeaf_g_begin(&game, api, 720, 1560);
qeaf_g_set_viewport(&game, qeaf_g_rect(0, 140, 720, 1160));
qeaf_g_tick(&game, 16);
```

Dự án mẫu:

- `examples/game-qeapp-native/` — platformer 2D.
- `examples/game3d-qeapp-native/` — ba scene 2.5D + 3D + FPS.
- `examples/fps-shooter-qeapp-native/` — FPS ABI v8: joystick, bắn, streaming map.

Test:

```powershell
.\.venv\Scripts\python.exe -m unittest product.vqeafengine.test_game
.\.venv\Scripts\python.exe -m unittest product.vqeafengine.test_game3d
.\.venv\Scripts\python.exe examples\game3d-qeapp-native\tests\test_demo.py
.\.venv\Scripts\python.exe examples\fps-shooter-qeapp-native\tests\test_project.py
```

Test biên dịch header với freestanding flags, kiểm tra không có undefined
symbol, rồi chạy assertion trên số và trên frame thật. Không báo PASS chỉ vì
header compile được.

Giới hạn arena: `qeaf_game3d.h` cần buffer màu + depth trong `.bss`. Nếu
simulator từ chối module quá lớn:

```powershell
python sdk\tools\sim_arena_bound.py --show build\qeapp-simulator\qeaf-sim.exe
```

`build_release.ps1` chạy `--raise` để nới bound của simulator đóng gói; test
`product/vqeafengine/test_sim_arena_bound.py` khoá hành vi này.

---

## Recipe 10 — Rust tooling workspace (`crates/`)

Đây là công cụ desktop (`std`), **không** phải runtime và **không** build `.qen`.
Binary `vqeaf` xử lý gói đã có module:

```powershell
cd D:\desktop-webapps\VQEAFEngine
cargo test --locked
cargo build --locked -p qeaf-cli
.\target\debug\vqeaf.exe version
.\target\debug\vqeaf.exe doctor
.\target\debug\vqeaf.exe inspect  "...\app.qeapp" --json
.\target\debug\vqeaf.exe validate "...\app.qeapp"
.\target\debug\vqeaf.exe package  "...\project" --config release
.\target\debug\vqeaf.exe vqea validate "...\demo.vqea"
```

Sáu crate:

| Crate | Vai trò |
|---|---|
| `qeaf-format` | `.qen` header/builder/validator, manifest |
| `qeaf-zip` | ZIP reader stored+deflated, raw inflate |
| `qeaf-sign` | SHA-256, HMAC-SHA256 |
| `qeaf-pack` | lắp `.qeapp`, ký, verify |
| `qeaf-vqea` | lắp/đọc/validate/extract `.vqea` |
| `qeaf-cli` | binary `vqeaf` |

Quy tắc:

- `vqeaf package` đóng gói project **đã có module**; nó không gọi `rustc` hay
  Zig. Muốn biên dịch C/Rust, dùng `qeaf.py build`.
- Golden fixture sinh từ Python SDK (`crates/*/tests/fixtures/`). Khi sửa
  format/pack/vqea, so byte với Python; Python là oracle.
- `cargo test --offline` có thể lỗi nếu cache thiếu crate trong lockfile. Dùng
  `--locked`, hoặc `cargo fetch` rồi thử lại.
- Không gộp `sdk/rust` (no_std) vào workspace `std`; `Cargo.toml` đã exclude nó.

---

## Recipe 11 — ABI v7 hiện tại và mở rộng tiếp

ABI v7, v8 và v9 đã tồn tại: v7 = prefix v6 + `write_file`/`list_dir`/
`remove_file` + `now_ms`; v8 = clipboard/IME/font scale (`qeaf_os_services.h`);
v9 = socket TCP/UDP do host mở (`qeaf_net.h`, quyền `net.internet`, bảng 272
byte, `ApiV9Raw`). Module 2–6 nhận bảng v6; 7/8/9 nhận bảng v7/v8/v9 tương ứng.
`qeaf-sim.exe` (dựng từ `sdk/simulator/win32`, bản Windows của host runtime)
nhận ABI v2–v9, arena mô-đun 256 MiB. Python/Rust SDK, `qenlink`, LinuxViolet
`qeaf-run` và package validators đều đã nhận tới 9.

Nếu cần revision **v10** (các bước dưới đây đã áp dụng cho v9):

1. Không sửa layout v6 hoặc v7 đã ship; giữ prefix byte-identical.
2. Thêm revision mới trong `framework/application_api/qeaf_api.h`.
3. Thêm `ApiV10Raw` liệt kê đủ field (không lồng struct con) trong
   `sdk/rust/src/api.rs`, kèm assert `size_of`.
4. Cập nhật `qen.py`, `qecompile.py`, `qeaf.py`, `package.py`, Rust
   `qeaf-format`/`qeaf-pack` và test tương ứng.
5. Cập nhật `qenlink` export, `qen_loader`, `qeaf_host`, `qeaf-run` (chọn bảng
   theo ABI) và test host/thiết bị. Không có runtime v8 thì gói v8 không chạy.
6. Test: `cargo test --manifest-path sdk\rust\Cargo.toml`, `cargo test
   --locked -p qeaf-format -p qeaf-pack`, `test_sdk.py`, và
   `bash tools/qeaf/test-host.sh`.

Kiểm tra nhanh sau khi sửa:

```powershell
cargo test --manifest-path sdk\rust\Cargo.toml
```

Nếu test kích thước fail, thứ tự field hoặc padding đã sai — dừng lại, không
build tiếp.

---

## Recipe 12 — Live design sync (designer ↔ IDE ↔ máy ảo)

Luồng: designer phát `designSaved` → `live_design_sync.on_design_saved` →
debounce 250 ms → dừng VM → build lại `.qeapp` → chạy lại.

Kiểm chứng bằng harness:

```powershell
$env:VQEAFENGINE_LIVE_SYNC_HARNESS = "1"
python product\vqeafengine\verify.py
```

Kỳ vọng: `LIVE_SYNC_OK embedded_preview=1 runtime_dialog=1 vm_reload=1 stopped_vm_guard=1`.

Khi sửa module này:

- Không build lại theo từng phím; phải debounce.
- Phải dừng VM trước khi ghi đè `.qeapp` đang chạy.
- Nếu build fail, giữ VM ở trạng thái dừng và hiện lỗi, không chạy gói cũ.
- `live_design_sync` phải nằm trong `hiddenimports` của `VQEAFEngine.spec`,
  nếu không bản đóng băng sẽ lỗi import.
- Đổi font trong designer cũng đi qua luồng này: `_on_font_combo` ghi
  `design/ui.json` + `manifest.json`, `_mark_dirty` → autosave →
  `designSaved` → rebuild. Không cần cơ chế riêng cho font.

---

## Recipe 13 — Run phải hiện đúng thiết kế, không phải màn hình mẫu

`template_qeapp_native/src/main.c` không được vẽ UI bằng tay. Nó chỉ gọi
`vqeaf_design_draw()`, nên khung trong máy ảo chính là `design/ui.json` đã biên
dịch. Nếu template quay lại vẽ mẫu cứng, Run sẽ hiện một giao diện khác design
và mọi thay đổi thiết kế trở nên vô nghĩa.

Khung xương đúng:

```c
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"     /* qeaf_input_event_t */
#include "ui_design.h"           /* do designer sinh */

static void redraw(void) { vqeaf_design_draw(g_app.api, g_app.screen); }

void on_input(void *handle, const qeaf_input_event_t *event) { /* ... */ redraw(); }
```

Bốn điều bắt buộc:

1. `manifest.json` phải có `"input.receive"`, nếu không runtime không gọi
   `on_input` (log simulator: `input.receive was not granted`).
2. `on_input()` phải tự vẽ lại — canvas immediate-mode, không có callback redraw.
3. `resume()` phải vẽ lại; simulator luôn gọi `pause` → `resume` sau `start`.
4. Toạ độ chạm của `qeaf-sim` là **panel 1080×2340**; app thấy **canvas
   720×1560**. Lẫn hai hệ này thì chạm rơi sai chỗ và không có gì xảy ra.

Ba lỗi làm khung lệch bản xem trước (đều đã từng xảy ra):

| Triệu chứng | Nguyên nhân | Sửa |
|---|---|---|
| Chữ nhỏ hơn preview ~20% | dùng line height thay vì em size | runtime nhân `height/units_per_em`; đừng truyền thẳng `size_px` |
| Chữ lệch trái 8 px | designer chừa 8 px **logic**, canvas 720 cho design 360 | truyền `pad` đã nhân tỉ lệ vào `ui_text` |
| Build fail `unused function 'ui_text'` | design chỉ có AppBar + Card, SDK dùng `-Werror` | `static QEAF_UNUSED inline` cho helper |

Kiểm chứng nhanh:

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate `
    "...\hello-qeapp-native.qeapp" --device violet --screenshot out.png
```

rồi so `out.png` với khung preview của designer; lề trái, bề rộng và chiều cao
chữ phải trùng. `product\vqeafengine\test_ui_design.py` khoá cả ba tính chất.

---

## Recipe 14 — Build và cài MSI

```powershell
cd D:\desktop-webapps\VQEAFEngine
powershell -ExecutionPolicy Bypass -File product\vqeafengine\build_release.ps1
```

Kết quả: `dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi` (một file, CAB nhúng).

Cài:

```powershell
Start-Process msiexec -Verb RunAs -PassThru -Wait `
  -ArgumentList '/i','D:\desktop-webapps\VQEAFEngine\dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi','/qn'
```

Quy tắc đã trả giá:

- Đối số truyền dạng chuỗi, **không** bọc nháy kép quanh đường dẫn → exit 1622.
- `build_release.ps1` dùng `$ErrorActionPreference='Continue'` vì PyInstaller
  và WiX ghi tiến trình ra stderr; `Stop` biến chúng thành lỗi giả.
- Mỗi lần build tạo work root mới `tmp\vqeafengine-release-<timestamp>`.
- `light.exe` hết đĩa (`LGHT0001`) → link lại từ `.wixobj` đã stage bằng
  `tmp\link_vqeaf_msi.ps1`, không build lại từ đầu.
- Cây OS (`D:\os-system\LinuxViolet`) có thể không có SDK CLI. Khi đó đặt
  `$env:VQEAF_OS_ROOT` trỏ vào
  `tmp\vqeafengine-release-*\stage` khớp bản đang cài, nếu không script dừng ở
  `VQEAF SDK not found`. Script tự dò cây OS mới nhất trong `tmp\` có đủ
  `sdk\cli\qeaf.py`, `framework\application_api\qeaf_api.h` và
  `build\qeapp-simulator\qeaf-sim.exe`, nên biến môi trường chỉ cần khi muốn ghim
  đúng một bản. Muốn cây OS dùng được thì **phải có `qeaf-sim.exe`** — stage của
  lần build bị lỗi giữa chừng thường thiếu.
- SDK đi kèm cây OS có thể **cũ hơn** engine. `build_release.ps1` tự gọi
  `product\vqeafengine\patch_sdk_font.py` để dạy bản Python kiểm tra
  `manifest.font`. Thiếu bước này bản Python cũ cho qua font sai (build xanh);
  đừng dựa vào `qeaf-sim` để phát hiện vì host hiện bỏ qua font.
- `build_release.ps1` cũng gọi `product\vqeafengine\patch_sdk_qenlink.py`.
  Linker QEN trong SDK phân giải relocation PC-relative bằng offset **blob**
  trong khi giá trị symbol là **image**; với `.text` thì trùng nên lỗi ẩn, nhưng
  mọi bảng con trỏ trong `.rodata` bị lệch đúng `len(code)`. Hậu quả thật:
  `static const char *names[]` của `vqeaf_design_screen_name` trỏ sai và tiến
  trình crash ở lần chuyển màn hình đầu tiên. Thiếu bước patch này, stage build
  xanh nhưng app chết khi chạm.
- `prepare_app.py` copy `font_catalog.json` cùng font vào overlay; nếu quên,
  bản đóng băng rơi về danh sách fallback và family mới biến mất.

Sau khi cài, xác nhận:

```powershell
Test-Path "C:\Program Files\VQEAFEngine\VQEAFEngine.exe"
Test-Path "C:\Users\Public\Desktop\VQEAFEngine.lnk"
Test-Path "C:\Program Files\VQEAFEngine\framework\application_api\qeaf_material.h"
Test-Path "C:\Program Files\VQEAFEngine\app\resources\fonts\font_catalog.json"
```

Kiểm tra bản cài thật sự build được và từ chối font sai:

```powershell
$env:VQEAF_SDK = 'C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py'
python build.py --config release     # font hợp lệ -> phải OK
# đổi manifest.font thành "comic-sans-9000" -> phải FAIL "font must be one of"
```

`verify.py` (chạy trong `build_release.ps1`) kiểm thêm đường thiết kế:
copy template, thêm màn hình thứ hai, sinh lại C, build, rồi chạm panel
`840,1950` và đòi log có `Screen2` **và** framebuffer hash đổi. Đúng ca này là
ca làm lộ lỗi relocation `.rodata` ở trên.

---

## Recipe 15 — Định nghĩa PASS (dùng chung)

Một thay đổi chỉ được báo PASS khi có **đủ** các mục sau, và mỗi mục là output
thật:

| Loại thay đổi | Bằng chứng tối thiểu |
|---|---|
| SDK / đóng gói | `qeaf.py validate` OK + `preview` JSON + test `test_sdk.py` / `test_vqea.py` |
| Rust tooling | `cargo test --locked` xanh + `vqeaf validate/inspect` trên gói thật |
| ABI | `cargo test --manifest-path sdk\rust\Cargo.toml` + assert `size_of` |
| Core / render | ảnh mở được + `framebuffer ... hash` + test clipping |
| Runtime / loader | lifecycle đủ bước + log app + hash |
| Input | hai lần chạy `qeaf-sim` với panel touch: hash/log đổi đúng một trạng thái |
| Font | `qeaf.py build/validate` chấp nhận id hợp lệ, từ chối id lạ; host `qeaf-sim` không đổi hash theo font — ghi rõ giới hạn, render thật kiểm trên thiết bị/runtime hỗ trợ |
| Game 2D/3D | `test_game.py` / `test_game3d.py` + test demo trên frame thật |
| IDE / overlay | smoke test exit 0 + ảnh chụp cửa sổ thật |
| Design → Run | ảnh panel khớp khung designer (lề trái, rộng, cao chữ); sửa design rồi build lại thì ảnh/hash đổi; design nhiều màn hình chạm được sang trang |
| MSI | file `.msi` tồn tại + SHA-256 + cài được + shortcut |

Không chấp nhận: "cargo check sạch", "ảnh trông đúng", "code hợp lý". Đó là
điều kiện cần, không phải bằng chứng.

## Recipe 16 — Dùng VQGraphies (VQEABI) trong app native

Khi app cần giao diện kiểu LinuxViolet (card, list, button, meter, skin, font
Montserrat thật) thay vì tự vẽ từng pixel bằng bảng v6:

1. Tạo dự án: `python sdk/cli/qeaf.py create <Tên> --vqgraphies [--arch x86_64]`
   (template `sdk/templates/hello-qeapp-vqgraphies`: ABI 9, quyền
   `ui.display`, `input.receive`, `net.internet`, `packaging/package.json` có
   `"libraries": ["vqgraphies"]`).
2. Trong `src/main.c` chỉ cần `vqeabi_app_descriptor()` trả descriptor tĩnh
   (điền trong hàm, không initializer con trỏ toàn cục — `qenlink` cấm
   relocation tuyệt đối) và `build(b)` dựng trang bằng `qeaf_rs_page`,
   `qeaf_card`, `qeaf_rs_label`, `qeaf_button`... rồi `vqeabi_set_root(b, page)`.
   Không viết `create()`/`libc.c` riêng: SDK đã link `vqeabi_app.c` và
   `vqeabi_rt.c`.
3. Font: SDK nhúng `libs/vqgraphies/engine/fonts/Montserrat-Medium.ttf` thành
   `vqeabi_font_bytes` / `vqeabi_font_size`; descriptor gán hai ký hiệu đó.
   Trong `build()` gọi `qeaf_rs_theme(true)`, `qeaf_rs_font_dir("engine/fonts")`,
   `qeaf_rs_animations(false)` như demo.
4. Build: `python sdk/cli/qeaf.py build <dự án> --target x86_64` (hoặc arm64).
   Gói ~417 KB (SDK không giới hạn dung lượng/số entry khi build), module ~400 KB,
   bss ~7,35 MiB (trần 256 MiB).
5. Chạy: `qeaf simulate <gói.qeapp>` dùng `qeaf-sim.exe` ABI v9 (dựng từ
   `sdk/simulator/win32`, `sim_abi = 9`) cho gói x86_64; hoặc `qeaf-run` trên
   máy. Log mong đợi: `vqg demo: create`,
   `font mounted: Montserrat-Medium.ttf (243180 bytes)`, `started`, dòng
   `vqg-demo: ui ...`, và `vqg-demo: localhost -> 127.0.0.1 (ABI v9)`.
6. Mạng: `vqeabi_net_resolve/open/state/send/recv/close` (ABI v9, cần
   `net.internet`); thăm dò `vqeabi_net_state()` trong `frame()` (chạy từ
   `on_tick`), không vòng chờ chặn UI. Host v6–v8 trả `-1`; thiếu quyền trả
   `-2`.
7. Kiểm chứng: `examples/vqeabi-demo-qeapp-native/tests/test_project.py`,
   `product/vqeafengine/test_sdk.py::VqGraphiesIntegrationTests`; thư viện gốc
   có `tools/package/vqeabi_smoke.c` (164 check, mock bảng v9).
