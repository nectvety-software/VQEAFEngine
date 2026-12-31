# ABI v14 — Bluetooth do host mở

ABI v14 là superset tương thích ngược của v13. Prefix v2–v13 giữ nguyên từng
byte. Bảng v14 dài **544 byte** trên arm64 (2×u32 + 67 con trỏ). Module v14
khai báo `abi_version: 14`, `min_api == 14` và import `qeaf_app_api_v14`.

## 1. Mục tiêu

Module không chạm HCI, BlueZ hay `/dev`. Host quét thiết bị Classic/SPP và
mở luồng RFCOMM thay app. Mọi lời gọi cần quyền mới **`bt.use`**
(`QEAF_PERM_BT_USE = 1u << 10`, bit 10), và đều không chặn.

| API Android | Tương đương QEAF | Header |
| --- | --- | --- |
| `BluetoothAdapter.startDiscovery` | `qeaf_bt_scan_start/scan_poll/scan_stop` | `qeaf_bluetooth.h` |
| `BluetoothAdapter.getBondedDevices`/info | `qeaf_bt_info` | `qeaf_bluetooth.h` |
| `BluetoothSocket.connect` + stream | `qeaf_bt_open/state/send/recv/close` | `qeaf_bluetooth.h` |

## 2. Bảng hàm thêm mới

```c
int (*bt_info)(char *out, size_t cap);
int (*bt_scan_start)(const char *name_filter);            /* handle 1..2 */
int (*bt_scan_poll)(int scan, char *out, size_t cap);     /* "ADDR\tName" */
int (*bt_scan_stop)(int scan);
int (*bt_open)(const char *address, uint16_t channel);    /* handle 1..4 */
int (*bt_state)(int conn);                                /* 0 chờ, 1 mở, <0 */
int (*bt_send)(int conn, const void *data, size_t len);
int (*bt_recv)(int conn, void *buffer, size_t cap);
int (*bt_close)(int conn);
```

Hằng số:

- `QEAF_BT_MAX_SCANS = 2`, `QEAF_BT_MAX_CONNECTIONS = 4`,
  `QEAF_BT_MAX_IO = 65536`.
- Trạng thái: `QEAF_BT_CONNECTING = 0`, `QEAF_BT_OPEN = 1`.
- Lỗi: `QEAF_BT_ERR_GENERIC(-1)`, `PERM(-2)`, `ARG(-3)`, `LIMIT(-4)`,
  `AGAIN(-5)`, `STATE(-6)`, `NOT_FOUND(-7)`, `UNAVAILABLE(-8)`,
  `REFUSED(-9)`, `CLOSED(-10)`, `DONE(-11)`.

## 3. Hành vi

- Thiếu `bt.use`: mọi lời gọi trả `-2` (kể cả `bt_close`).
- `bt_scan_start(filter)`: bắt đầu quét, trả handle ngay. `filter` NULL/rỗng
  nhận mọi thiết bị; lọc theo tên không phân biệt hoa thường.
- `bt_scan_poll`: trả một dòng `"AA:BB:CC:DD:EE:FF\tTên"` (độ dài > 0),
  `0` khi đang quét, `QEAF_BT_ERR_DONE` khi hết thiết bị, `-8` khi không có
  radio/adapter.
- `bt_open(address, channel)`: địa chỉ `AA:BB:CC:DD:EE:FF` (hoặc `-`), kênh
  1..30; `0` chọn kênh SPP 1. Trả handle ngay; app thăm dò `bt_state` tới
  `QEAF_BT_OPEN` hoặc lỗi dính.
- `bt_send`/`bt_recv`: trả số byte, `-5` khi chưa sẵn sàng, `0` khi peer
  đóng, `-10` khi bị ngắt.
- `bt_info`: dòng trạng thái adapter (`Bluetooth adapter ready` hoặc
  `Bluetooth adapter unavailable`).

## 4. Wrapper và hiện thực

- `framework/application_api/qeaf_bluetooth.h` bọc toàn bộ bảng v14; trên
  host v13 trở xuống trả `-1`.
- Windows host port (`sdk/simulator/win32/src/qeaf_services.inc`): Winsock
  `AF_BTH`/`BTHPROTO_RFCOMM` cho RFCOMM và `WSALookupServiceBeginW/
  NextW` (`NS_BTH`) cho quét. Không cần thư viện liên kết thêm ngoài
  `ws2_32`.
- Host không có radio Bluetooth: `bt_scan_start` trả `-8`, `bt_info` báo
  `unavailable`; mọi lời gọi khác vẫn kiểm tra tham số/handle bình thường.

## 5. Giới hạn

- Chỉ Classic RFCOMM/SPP; chưa có BLE GATT, pairing/bonding do app điều
  khiển, quyền theo thiết bị, hay truyền file OBEX.
- LinuxViolet `qeaf-run`/`qeaf-run-host` chưa có bảng v14.

## 6. Kiểm chứng

`examples/abi14-bluetooth-qeapp-native` trên `qeaf-run-host.exe` (máy không
có radio):

```
V14-CREATE abi=14
V14-INFO 29 Bluetooth adapter unavailable
V14-SCAN -8
V14-SCAN-BAD-HANDLE -3
V14-OPEN-BADMAC -3
V14-OPEN-BADCHAN -3
V14-OPEN-STATE 0
V14-CLOSE 0
V14-BAD-STATE -3
V14-SEND-CLOSED -3
V14-RECV-CLOSED -3
V14-CLOSE-BAD -3
```

Bỏ `bt.use` khỏi manifest: mọi dòng trả `-2`. Trên máy có radio, `SCAN`
trả handle > 0 và `SCAN-POLL` trả `1` (có thiết bị), `-11` (hết) hoặc `0`.
