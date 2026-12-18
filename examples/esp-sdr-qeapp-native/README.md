# ESP-SDR — phân tích phổ & waterfall 1840–2790 MHz

QEAPP native mẫu (C freestanding, **ABI v8**, `org.vqeaf.espsdr`, gói `espsdr`)
chuyển từ [dieron/esp-sdr-lilka](https://github.com/dieron/esp-sdr-lilka)
(GPL-3.0): ứng dụng máy phân tích phổ bỏ túi cho Lilka v2 (ESP32-S3) dùng
ESPARGOS/esp-sdr. Giao diện cảm ứng dọc trên canvas 720×1560, font **Roboto
4-bit** nhúng (Google Fonts, OFL — không phải font pixel).

## Giới hạn cần biết trước: nguồn dữ liệu là MÔ PHỎNG I/Q

Trên Lilka, `sdr_rx.h` điều khiển chính radio Wi-Fi của ESP32-S3, đổ mẫu ADC
thô qua một đường không tài liệu (ESPARGOS/esp-sdr). Thiết bị chạy QEAPP
không có đường thu này (và ABI v6–v9 cũng không có quyền/API phần cứng
radio). Vì vậy app giữ **nguyên chuỗi DSP và điều khiển** của bản gốc nhưng
thay `sdr_capture()` bằng bộ tổng hợp I/Q tất định (`src/iqsim.c`):

- Mỗi khung là **16 380 mẫu `uint32`** đúng định dạng của bản gốc:
  bit 0–9 = I, bit 10–19 = **−Q**, bit 20–27 = chỉ số gain của mẫu
  (10 bit có dấu, `sext10()`).
- Nguồn phát dựng sẵn trong `EMITTERS[]`: 13 kênh Wi-Fi 2.4 GHz (ch 1/6/11
  mạnh nhất), BLE quảng bá 37/38/39 (nháy theo chu kỳ), Zigbee 15/20/25, lò vi
  sóng 2450 MHz (rộng, bật 60 % chu kỳ), SiriusXM 2332, Globalstar 2492,
  QO-100 2405, DECT 1890/1925, đường xuống LTE/PCS/5G (luôn bật) và đường lên
  điện thoại (thành cụm). Mỗi emitter là các tone phức có pha ngẫu nhiên theo
  bộ sinh xorshift64* cố định → **cùng một chuỗi khung mỗi lần chạy**.
- Mức chuẩn hoá ở gain 60: nền nhiễu ≈ **−62 dBFS/bin**, sóng Wi-Fi mạnh đỉnh
  ≈ **−22 dBFS** (khoảng 40 dB trên nền). Mã gain 10..80 tác động trước ADC
  10 bit, 0,5 dB/mã (−25..+10 dB quanh mốc 60); AGC cho chỉ số gain dao động
  49..79 mỗi snapshot — tái hiện đúng hiện tượng "vệt nước" mà README gốc cảnh
  báo.
- App **luôn hiển thị nhãn `MÔ PHỎNG I/Q`** trên thanh tiêu đề và ghi rõ trong
  bảng Trợ giúp: *"Đây là mô hình tín hiệu, không phải thu sóng thật."* Không
  có quyền mạng, không có API radio phần cứng.

## Tính năng đã chuyển (giữ theo `lilka_app.c`)

| Khối | Chi tiết |
| --- | --- |
| Dải tần | 1840–2790 MHz, chỉ thu (RX); dò liên tục ±1 MHz, giữ nút sau 12 lần lặp bước nhảy 5 MHz; thời gian ổn định 150 ms, khi giữ nút cập nhật mỗi 400 ms |
| Băng thông | 80 / 40 / 16 MHz (`SDR_RATE_80M/40M/16M`), phím B xoay vòng |
| DSP | FFT 1024 điểm tự viết (radix-2, thay `dsps_fft2r_fc32`), cửa sổ Hann, Welch trung bình 15 đoạn 1024 mẫu, trừ DC trung bình từng snapshot, notch DC/LO (`power[0..2]` và `power[N−1,N−2]` lấy trung bình hai bên), quy về dBFS, mỗi cột lấy max bin sau fftshift |
| Thang đo | Nền = bậc 25 (`sorted[W/4]`), làm trơn `+=0.08·(floor_now−floor_db)`, `bottom = floor − 10 + REF`, `top = bottom + 65`, vạch lưới mỗi 10 dB, nhãn dB ở mép phải |
| Giữ đỉnh | `peak_db` vẽ màu vàng, trắng nuốt khi đổi tần số/băng thông/gain hoặc tắt giữ đỉnh |
| Waterfall | Vùng 544 hàng × 720 cột; mỗi hàng = trung bình 3 khung theo chuẩn tuyến tính (`WF_AVG 3`), mã mức `clamp((db+128)·2, 1..255)` (0 = chưa có dữ liệu), bảng màu 7 điểm dừng, LUT tính lại theo `bottom/top` nên đổi REF là toàn bộ lịch sử đổi màu; xoá waterfall khi đổi tần số/băng thông/gain |
| Chỉ dấu Wi-Fi | Vạch nhỏ mỗi kênh, vạch lớn kênh 1/6/11 (hoặc mỗi hàng chẵn), vạch giữa DC/LO; nhãn kênh 1/6/11 trên đỉnh phổ; trục tần số chia 4 khoảng, nhãn MHz |
| 27 preset | ISM 2.4 GHZ, WIFI CH 1/6/11/13/14, BLE ADV 37/38/39, ZIGBEE 15/20/25, SIRIUSXM, GLOBALSTAR, QO-100 UP, LTE B3 DL, DECT, DECT 6.0, PCS UL/DL, LTE B1 UL/DL, AWS DL, LTE B40, LTE B7 UL/DL, 5G N41 (đúng tần số + span + ghi chú như bản gốc) |
| Gain | 60 (mặc định) → 70 → 80 → AGC → 10 → 20 → … → 60 |
| Tham chiếu | REF ±5 dB mỗi lần nhấn, đổi ngay `bottom/top` và cả bảng màu waterfall |
| Khác | Tạm dừng (`PAUSED` → `ĐANG DỪNG`), FPS trung bình EMA 0,1, đếm lỗi capture, nhật ký `stats` mỗi 2 s |

## Bố cục & điều khiển (chạm)

| Vùng (canvas 720×1560) | Nội dung |
| --- | --- |
| y 0..104 | Thanh tiêu đề: logo 4 cột phổ, "ESP-SDR", "PHỔ & WATERFALL 1.84–2.79 GHZ", chip **MÔ PHỎNG I/Q** |
| y 104..254 | Tần số lớn (vàng khi đang chờ dò), "MHz", tên preset / "TẦN SỐ TỰ CHỌN"; cột phải: SPAN, GAIN, REF, FPS, ĐANG DỪNG / GIỮ ĐỈNH |
| y 254..626 | Phổ 720 cột (đúng bằng W như bản gốc), thang 65 dB, vạch lưới + nhãn dB, kênh Wi-Fi 1/6/11 |
| y 626..672 | Trục tần số, vạch chia và nhãn MHz |
| y 672..1216 | Waterfall 544 hàng, hàng mới nhất ở trên |
| y 1216..1560 | Bàn phím cảm ứng 10 nút |

Nút điều khiển (toạ độ tâm để kiểm thử headless):

| Nút | Tâm (x, y) | Hành vi |
| --- | --- | --- |
| TẦN SỐ −1 MHz | (103, 1280) | Giảm 1 MHz, giữ để lặp (130 ms) rồi 5 MHz |
| TẦN SỐ +1 MHz | (274, 1280) | Tăng 1 MHz, giữ để lặp |
| THAM CHIẾU −5 dB | (445, 1280) | REF −5 dB |
| THAM CHIẾU +5 dB | (616, 1280) | REF +5 dB |
| BĂNG THÔNG | (103, 1394) | 80 → 40 → 16 → 80 MHz |
| KHUẾCH ĐẠI | (274, 1394) | 60 → 70 → 80 → AGC → 10 → … |
| GIỮ ĐỈNH | (445, 1394) | Bật/tắt (nút đổi màu xanh khi bật) |
| TẠM DỪNG | (616, 1394) | Dừng/chạy capture (nút đổi màu đỏ khi dừng) |
| DANH SÁCH PRESET | (189, 1503) | Mở danh sách 27 băng tần |
| TRỢ GIÚP | (531, 1503) | Mở bảng giới thiệu + nguồn dữ liệu |

- **Chạm vào phổ hoặc trục tần số** (y 254..672) để dò thẳng tới tần số tại vị
  trí chạm (làm tròn MHz, kẹp trong 1840..2790).
- **Danh sách preset**: 12 dòng mỗi trang, cao 70 px từ y=216 (dòng *i* có tâm
  y = 251 + 70·i, x = 300); chạm dòng để chọn và đóng danh sách. Nút
  `TRANG TRƯỚC` (148, 1119) / `ĐÓNG` (360, 1119) / `TRANG SAU` (572, 1119);
  trang 12 dòng (trang 3 chỉ còn 3 mục). Chạm ra ngoài danh sách cũng đóng.
- **Trợ giúp**: chạm bất kỳ đâu để đóng.

## Nhật ký cho kiểm thử headless

Chạy trong host runner (chạm được chèn sau `start()`, trước vòng tick):

```powershell
build\qeapp-host\qeaf-run-host.exe <thư-mục-đã-giải-nén-espsdr.qeapp>
# hoặc với biến môi trường
$env:QEAF_HEADLESS="1"; $env:QEAF_TEST_TICKS="25"; $env:QEAF_TICK_MS="100"
$env:QEAF_TEST_TOUCHES="189,1503,1;189,1503,0;572,1119,1;572,1119,0;300,251,1;300,251,0"
```

Dòng log (tiền tố `esp-sdr: `): `create (ABI v8, port of dieron/esp-sdr-lilka,
GPL-3.0)`, `start (source=sim-iq, presets=27, nfft=1024, range=1840-2790)`,
`gain manual N`, `gain agc`, `tuned N MHz span N`, `span N MHz`,
`ref offset N top N`, `peak on|off`, `pause`, `resume`, `preset N NAME MHz
span N`, `menu open|close`, `menu page N` (N = chỉ số dòng đầu trang),
`about open|close`, `tap tune N MHz`, `pause lifecycle`, `resume lifecycle`,
`stop`, và mỗi 2 s:

```
esp-sdr: stats mhz=2442 span=80 gain=fixed gainidx=60.0 floor=-62.1 top=-7.1 peak=-22.1 fps=10.0 frames=22 errors=0
```

Snapshot khung hình: đặt `QEAF_SNAPSHOT=<tệp.ppm>`.

## Build & kiểm thử

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\esp-sdr-qeapp-native" --config release --target x86_64
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "examples\esp-sdr-qeapp-native\build\releases\espsdr.qeapp"

# arm64 cho thiết bị LinuxViolet -> build\releases\espsdr-arm64.qeapp
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\esp-sdr-qeapp-native" --config release --target arm64

.\.venv\Scripts\python.exe examples\esp-sdr-qeapp-native\tests\test_project.py
```

Kết quả (bản 1.0.0):

| Gói | Kích thước | Module | SHA-256 |
| --- | --- | --- | --- |
| `espsdr.qeapp` (arm64, thiết bị) | 421 935 B | `native/arm64/app.qen` 400 440 B | `2a654bf7378ea21cdc9b15d7192327d791e8a5f2f4fd50359e85b8bac14b5764` |
| `espsdr-x86_64.qeapp` (host) | 380 474 B | `native/x86_64/app.qen` 359 000 B | `f6cf476f8274a9d4ef3e2ae2cb22b19c058c3495a7ea4c7fc6eae922009eb824` |

Cả hai qua `qeaf validate` → `QEAPP package valid`, chữ ký
`development-hmac-sha256`, `bss` ≈ 539 KB (arena 8 MiB). `tests/test_project.py`
gồm **11 test** (manifest/module, nguồn freestanding, font/icon, gói release +
debug, rebuild khi thiếu module, 6 kịch bản headless) và đã được thêm vào
`run_windows.bat test` ngay sau khối stryker.

## Khác biệt so với bản Lilka

- **Không thu sóng thật**: mọi khung đến từ `src/iqsim.c` (mô phỏng I/Q), có
  nhãn rõ ràng trên màn hình; không cần quyền mạng hay phần cứng radio.
- Màn hình dọc 720×1560 thay cho 280×240 ngang; 10 nút cảm ứng thay cho
  LEFT/RIGHT/UP/DOWN/A/B/C/D/START/SELECT và joystick.
- Bỏ chụp ảnh ra thẻ SD và giữ SELECT 1 s để thoát/OTA (ABI không có API ghi
  thẻ/khởi động lại); app thoát theo vòng đời chuẩn của hệ.
- Font 5×7 điểm ảnh thay bằng **Roboto 4-bit** (caption 18, body 24, title 32,
  display 52 chỉ gồm chữ số + dấu `-`) sinh từ `fonts/Roboto/static` bằng
  `tools/make_font.py`; chuỗi có dấu tiếng Việt.
- Ở chế độ headless dt = 100 ms nên FPS đo được là 10; trên thiết bị tick
  60 Hz, `FRAME_MS 35` cho ~20–28 snapshot/s như bản gốc.

## Cấu trúc thư mục

| Tệp | Vai trò |
| --- | --- |
| `manifest.json`, `packaging/package.json`, `project.qeapp.json` | Khai báo gói `org.vqeaf.espsdr` 1.0.0, ABI 8, quyền `ui.display` + `input.receive` |
| `src/main.c` | Toàn bộ DSP, giao diện, điều khiển, vòng đời (1 802 dòng) |
| `src/iqsim.c/.h` | `sdr_*` mô phỏng + bảng emitter, đóng gói mẫu 10 bit |
| `src/mathx.c/.h` | `sincos`, `log10f`, `pow10f`, `sqrtf`, `ceilf`, `roundf` freestanding (thay libm) |
| `src/font_data.c/.h` | Atlas Roboto 4-bit sinh tự động (303 code point) |
| `src/libc.c` | `memset`/`memcpy` tối thiểu |
| `tools/make_font.py`, `tools/make_icon.py` | Sinh lại font và `assets/icon.rgba` (64×64 BGRA) + `icon.png` 256×256 |
| `compiler/qecompile.py`, `build.py` | Cầu nối gọi SDK như các ví dụ khác |
| `tests/test_project.py` | 11 test tự động |

## Giấy phép

Đây là tác phẩm phái sinh từ **dieron/esp-sdr-lilka (GPL-3.0)** và chuỗi DSP,
bảng preset, hằng số giao diện được chuyển trực tiếp từ `lilka_app.c` của dự
án đó. Phát hành theo **GPL-3.0**; font Roboto theo **Apache License 2.0**
(trích từ Google Fonts, đóng gói dạng atlas 4-bit).
