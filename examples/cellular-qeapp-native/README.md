# Carrier Lab (QEAF cellular demo)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) dùng thư viện `vqeafengine-cellular`
(`framework/application_api/qeaf_cellular.h`, gói `org.vqeafengine.cellular`):
PLMN/ePDG FQDN, SIM/eSIM, đăng ký mạng, RAT, signal, APN/data, IMS Wi-Fi
Calling, call/SMS, handover, jack tai nghe và các mã QMI / modem-step dùng
chung với driver stack Redmi Note 7 Pro.

Chữ UI dùng `qeaf_fonts.h` (Inter, fallback Roboto).

**Không phát cuộc gọi/SMS thật và không điều khiển radio:** ABI v9 không có
modem/SIM/telephony/audio service. App chỉ chạy model và ghi log.

## Bố cục

- `src/main.c` — UI + touch + tick; `src/libc.c` — memcpy/memset.
- `manifest.json` — `org.vqeaf.cellular-lab`, ABI v8, quyền `ui.display` +
  `input.receive`.
- `build.py`, `compiler/qecompile.py` — build qua SDK chung.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\cellular-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\cellular-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "70"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\cellular.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\cellular-qeapp-native\build\releases\cellular-lab-x86_64.qeapp
```

## Điều khiển (canvas 720×1560)

| Vùng | Hành động |
| --- | --- |
| Hai dòng Networks (`y≈494/564`) | đăng ký home `001-01` hoặc roaming `310-260` |
| Lưới 12 nút (`y` từ 610) | airplane, scan, register, roaming, data, IMS, Wi-Fi Call, dial, answer/incoming, hangup, SMS send, SMS recv |
| 4 chip (`y≈885`) | RAT LTE/NR, jack (2000/100/10 ohm), route audio, SMS GSM7/UCS2 |

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\cellular-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng đúng API, và
snapshot headless cho airplane, roaming, data, IMS, dial, jack, call và mốc
thời gian connected.
