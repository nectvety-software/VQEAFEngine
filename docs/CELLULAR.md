# Mạng di động: cơ chế và thư viện `qeaf_cellular.h`

Thư viện `.vqe` `org.vqeafengine.cellular` mô hình hoá phần phía ứng dụng của
một mạng di động, dựa trên hướng dẫn dựng mạng cellular riêng
[3gpp.cyyself.name](https://3gpp.cyyself.name/): SIM/eSIM, IMS cho Wi-Fi
Calling, EPC/5GC, LTE/VoLTE và chuyển mạng LTE ↔ Wi-Fi. Header C11
`framework/application_api/qeaf_cellular.h` có bản tham chiếu Rust `no_std` tại
`libs/cellular/rust/cellular.rs`.

**ABI v9 không có service modem, SIM, telephony hay audio.** Thư viện chỉ mô
hình trạng thái; một OS service sau này có thể điều khiển cùng struct. Driver
thật cho phần cứng nằm ở `D:\os-system\REDMI-NOTE-7-PRO\drives` (xem mục cuối).

## Cơ chế hoạt động

### 1. SIM/eSIM nhận diện thuê bao

Card giữ ba giá trị:

- **IMSI** — `MCC + MNC + MSIN`, ví dụ mạng test `001/01` + số thuê bao.
- **Ki** và **OPc** — khoá bí mật dùng trong thuật toán Milenage.

Khi đăng ký, mạng gửi `RAND`; card tính `RES`/`AUTN`. Mạng kiểm tra để biết SIM
có đúng là thuê bao của mình. Không bao giờ ghi log `Ki`/`OPc`; thư viện chỉ giữ
ICCID, tên profile, PLMN.

### 2. PLMN và nhận dạng mạng

- **MCC** (3 số) + **MNC** (2–3 số) = PLMN, ví dụ `001-01` là mạng dành cho test.
- Điện thoại tìm cell, đọc broadcast, rồi chọn mạng home hay roaming.
- Wi-Fi Calling resolve **ePDG FQDN** theo TS 23.003:
  `epdg.epc.mnc<MNC 3 số>.mcc<MCC 3 số>.pub.3gppnetwork.org`.
  `qeaf_cell_epdg_fqdn()` sinh chuỗi này.

### 3. Đăng ký mạng và core

LTE: điện thoại ↔ eNodeB ↔ EPC (MME, SGW, PGW). 5G: gNB ↔ 5GC (AMF, SMF, UPF).
Trạng thái phía app: `DEREGISTERED → SEARCHING → HOME/ROAMING`, hoặc `DENIED`,
`EMERGENCY`. APN mở bearer dữ liệu; khi có IP mới đăng ký IMS.

### 4. IMS, Wi-Fi Calling, LTE và handover

- Wi-Fi Calling dựng kênh IPsec tới **ePDG** qua Wi-Fi, rồi SIP REGISTER tới IMS.
- VoLTE đi qua LTE: IMS dùng bearer của mạng di động.
- Khi chuyển từ LTE sang Wi-Fi (hoặc ngược lại), phiên IMS được chuyển mà không
  rớt cuộc gọi. Thư viện mô hình bằng `qeaf_cell_handover()` + bộ đếm.
- Cuộc gọi/SMS chỉ chạy khi IMS đã đăng ký; SMS còn cần packet data.

### 5. eSIM

SM-DP+ giao profile qua activation code `LPA:1$<smdp>$<matching-id>`.
`qeaf_cell_parse_activation_code()` tách hai phần; `qeaf_cell_add_profile()` /
`qeaf_cell_enable_profile()` quản lý profile đang bật (chỉ một).

## API thư viện

| Nhóm | Hàm |
| --- | --- |
| PLMN | `qeaf_cell_plmn`, `_text`, `_digits`, `_parse`, `_equal`, `_is_test`, `_epdg_fqdn` |
| Tên/UI | `qeaf_cell_rat_name`, `_reg_name`, `_sim_name`, `_data_name`, `_ims_name`, `_call_name`, `_signal_bars`, `_signal_label` |
| Modem | `qeaf_cell_init`, `_insert_sim`, `_unlock_sim`, `_remove_sim`, `_airplane` |
| Mạng | `qeaf_cell_scan`, `_register`, `_register_denied`, `_signal` |
| Dữ liệu | `qeaf_cell_add_apn`, `_attach_data`, `_data_connected`, `_detach_data` |
| IMS/call/SMS | `qeaf_cell_ims_register`, `_ims_registered`, `_ims_deregister`, `_handover`, `_dial`, `_incoming`, `_answer`, `_hold`, `_hangup`, `_emergency`, `_send_sms`, `_receive_sms` |
| Khác | `qeaf_cell_tick`, `qeaf_cell_add_profile`, `_enable_profile`, `_parse_activation_code` |
| Driver dùng chung | `qeaf_cell_modem_step_name`, `_modem_next`, `qeaf_cell_call_init`, `_call_handle`, `_call_mute`, `_call_reset`, `qeaf_cell_jack_classify`, `_jack_button`, `_jack_name`, `qeaf_cell_set_audio_route`, `_apply_jack`, `qeaf_cell_sms_encoding_name` |

## Đối chiếu driver Redmi Note 7 Pro

Driver stack là Rust bare-metal trong
`D:\os-system\REDMI-NOTE-7-PRO\drives` (SM6150 / Snapdragon 675). App QEN không
bao giờ chạm register; thư viện chỉ dùng cùng từ vựng với service OS.

| Driver crate | Nội dung | Trong `qeaf_cellular.h` |
| --- | --- | --- |
| `drv-telephony` | MSS modem `0x4080000` qua GLINK/QRTR + QMI; UIM, VOICE, WDS, WMS, DMS; SMS PDU GSM7/UCS2; `Call` state machine | `QEAF_CELL_QMI_*`, `QEAF_CELL_MODEM_*`, `qeaf_cell_call_t`, `QEAF_CELL_SMS_*` |
| `drv-audio` | SoundWire, WCD9375 mixer path + MBHC jack, TAS2563 amp, LPASS AFE | `qeaf_cell_jack_*`, `QEAF_CELL_ROUTE_*`, `QEAF_CELL_MBHC_DEBOUNCE_MS` |

QMI service id khớp `drv-telephony::services`; thứ tự bring-up khớp
`ModemStep`; bảng chuyển trạng thái call khớp `Call::handle`; ngưỡng MBHC khớp
`drv-audio::wcd9375`.

## Cảnh báo an toàn của hướng dẫn

- Chỉ dùng PLMN test `001/01`, không dùng mã của nhà mạng thật.
- Chỉ dùng khoá SIM do mình tạo; không tái sử dụng khoá ví dụ.
- Base station LTE phải đặt trong lồng Faraday khi thử nghiệm.
- Mạng lab không gọi được 112/911.

## Kiểm thử

`product/vqeafengine/test_cellular.py` biên dịch probe C và harness Rust, so
từng dòng trace của cùng một kịch bản (PLMN/FQDN, bars, SIM/PIN, register,
data, IMS, handover, call, SMS, roaming, denied, emergency), kiểm các dòng
`c-only` (APN, eSIM, số gọi) và compile header freestanding cho x86_64 lẫn
aarch64. Chạy trong `run_windows.bat test`.
