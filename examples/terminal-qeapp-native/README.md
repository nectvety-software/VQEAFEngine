# Terminal QEAPP native

Ứng dụng terminal kiểu QEAPP native trên **ABI v6**, canvas 720×1560:

- nhập lệnh dạng văn bản với con trỏ, backspace, enter;
- bàn phím ảo theo chuẩn QEAF OS `nova-kb`: 10/9/9/6, SHIFT, 123/ABC,
  EN/VI Telex, space bar rộng, RET;
- nhận phím host qua `qeaf-sim --keys` (mã evdev, cùng bảng `qeaf_keymap.c`);
- lịch sử lệnh, lệnh `help`, `ver`, `about`, `clear`, `echo`, `api`, `perms`,
  `cat`, `pwd`, `whoami`, `date`, `uname`, `run`, `keys`, `sandbox`, `exit`;
- mọi số liệu runtime (API size/ABI, permission) đọc từ bảng API, không hardcode.

> **Đây không phải shell của Windows/QEAF OS.** ABI v6 không có `exec`, process
> spawn, shell hay syscall. Các lệnh `run`/`host` chỉ giải thích giới hạn này.
> App là một terminal **sandbox** chạy lệnh nội bộ; muốn chạy lệnh hệ điều hành
> thật phải làm một host-side tool ngoài `.qeapp`.

## Bàn phím QEAF OS

Layout lấy từ `D:\os-system\LinuxViolet\tools\ui-kit\nova-kb.c` và keymap từ
`out\codeeditor-arm64\src\qeaf_keymap.c`:

- 4 hàng **10 / 9 / 9 / 6** key, đơn vị 2 half cho chữ, 3 half cho
  SHIFT/DEL/RET, 8 half cho space.
- Hàng chữ có gợi ý phím số/ký hiệu phía trên (`q`→1, `a`→-, `z`→@…).
- `SHIFT` đổi chữ hoa; `123`/`ABC` đổi trang ký hiệu; `EN`/`VI` bật Telex.
- Telex được port từ `nova-kb.c`; `echo chao` + `f` → `echo chào`.
- Raster chữ của ABI v6 là ASCII/8×8, nên ký tự Việt hiện `?` trên màn hình
  (giống ảnh keyboard VI hiện tại của OS); command buffer và log vẫn giữ UTF-8.
- Trang `123` dùng `EN/VI` ở slot `gallery/EMO` của launcher vì terminal không
  có picker ảnh; `SHIFT`/`DEL`/`RET` dùng nhãn chữ (chuẩn keyboard code editor)
  thay cho icon.
- Toolbar 7 icon của launcher là chrome của launcher, không phải phần nhập liệu;
  terminal dùng đúng key grid và bỏ toolbar đó.

## Build và chạy

Từ thư mục gốc repo:

```powershell
# Gói cho điện thoại NovaLinux violet (mặc định arm64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\terminal-qeapp-native --config release
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate examples\terminal-qeapp-native\build\releases\terminal-qeapp-native.qeapp --device
```

`qeaf-sim` chỉ chạy module x86_64, nên muốn xem trong máy ảo host hãy build
target x86_64 (manifest trên đĩa vẫn là arm64):

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\terminal-qeapp-native --target x86_64 --config release
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate examples\terminal-qeapp-native\build\releases\terminal-qeapp-native-x86_64.qeapp --device violet --screenshot terminal.png
```

`qeaf simulate` không có cờ nhập phím. Để gõ lệnh có script, chạy simulator trực
tiếp với `--keys`:

```powershell
# gõ "help" rồi Enter: h=35 e=18 l=38 p=25 Enter=28
.\build\qeapp-simulator\qeaf-sim.exe `
  examples\terminal-qeapp-native\build\releases\terminal-qeapp-native-x86_64.qeapp `
  --device violet --keys "35,18,38,25,28" --fb terminal-help.raw
```

`--keys` nhận mã phím Linux/evdev, mỗi mã là một sự kiện key-down. Mở cửa sổ
máy ảo để dùng bàn phím ảo:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe `
  examples\terminal-qeapp-native\build\releases\terminal-qeapp-native-x86_64.qeapp `
  --device violet --ui
```

### Ví dụ mã phím

| Lệnh | `--keys` |
|---|---|
| `help` + Enter | `35,18,38,25,28` |
| `ver` + Enter | `47,18,19,28` |
| `clear` + Enter | `46,38,18,30,19,28` |
| `perms` + Enter | `25,18,19,50,31,28` |

### Chạm bàn phím ảo

`qeaf-sim --touches` nhận **toạ độ panel 1080×2340** (canvas × 1.5). Ví dụ gõ
`help` + Enter bằng cách chạm (h, e, l, p, RET):

```powershell
--touches "638,1923,1;270,1761,1;953,1923,1;1005,1761,1;978,2247,1"
```

Shift và trang ký hiệu:

```powershell
# SHIFT + h + RET -> "H"
--touches "86,2085,1;638,1923,1;978,2247,1"

# 123 + 1 + RET -> "1"
--touches "86,2247,1;60,1761,1;978,2247,1"
```

Telex: `VI` + `echo chao f` + RET → `echo chào` (log UTF-8; màn hình ASCII):

```powershell
--touches "218,2247,1;270,1761,1;428,2085,1;638,1923,1;900,1761,1;585,2247,1;428,2085,1;638,1923,1;113,1923,1;900,1761,1;428,1923,1;978,2247,1"
```

## Kiểm thử

```powershell
.\.venv\Scripts\python.exe -m unittest examples\terminal-qeapp-native\tests\test_project.py -v
```

Test build/validate gói và 9 ca project: `--keys` gõ `help`; bàn phím ảo gõ
`help`; `SHIFT`; trang `123`; và Telex `VI` + `echo chao f` → `echo chào`.
Mỗi ca kiểm log `terminal: cmd …`, `input delivered` và framebuffer hash.

## Icon

- `assets/icon.png` — 512×512 RGBA preview.
- `assets/icon-64.png` — 64×64 preview.
- `assets/icon.rgba` — 64×64 BGRA runtime icon, alpha preserved (16384 bytes).

Icon được vẽ bằng pipeline của **VPEPixel** (`make_nova_app_icons.icon_terminal`
+ `make_vqeaf_aurora_icons.draw_tile`, ghép tile pastel với glyph terminal
glossy). Source VPE565 có thể mở lại trong VPEPixel:

```text
C:\Users\doxuanhop\Documents\VPE Pixel\tile\nova_apps\terminal_app_512.vpe
C:\Users\doxuanhop\Documents\VPE Pixel\tile\nova_apps\terminal_app_128.vpe
```

Generator dùng trong phiên này:
`D:\desktop-webapps\VPEPixel\temp\make_terminal_app_icon.py`.

## Giới hạn

- **Không có exec/shell/process**: ABI v6 chỉ có vẽ, input, permission và
  `read_file`; không thể chạy `dir`, `ipconfig`, `cmd.exe` từ `.qeapp`.
- **Không có clock**: `date` báo đúng là ABI v6 không có `now_ms()`.
- **`cat` là probe**: `storage.read` được cấp nhưng runtime có thể vẫn từ chối
  `read_file`; app in kết quả thật thay vì bịa nội dung file.
- **Telex + raster ASCII**: engine tạo UTF-8 đúng, nhưng `draw_text_ex` của ABI
  v6 chỉ có face 8×8 ASCII nên ký tự Việt hiện `?`; command buffer/log vẫn đúng.
  Đây cũng là giới hạn thấy trong ảnh keyboard VI của OS hiện tại.
- **Thiết bị**: shell hiện không chuyển key events vào `.qeapp`; trên thiết bị
  dùng bàn phím ảo. Host simulator dùng `--keys` hoặc bàn phím ảo.
