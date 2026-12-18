# Mục tiêu build arm64 (aarch64)

QEAF OS chạy trên **NovaLinux aarch64** thật (Redmi Note 7 Pro, `uname -m` =
`aarch64`), nên `.qeapp` phải có `native/arm64/app.qen` mới cài được. Tài liệu
này ghi lại cách build, và **ràng buộc GOT** — thứ từng làm mọi build arm64
dừng ở bước link với lỗi:

```
ERROR: aarch64 relocation type 311 is not position-independent (absolute/GOT)
```

## Chọn kiến trúc

Kiến trúc mặc định nằm trong `manifest.json` của **dự án**:

```json
{
  "architecture": ["arm64"],
  "entry": "native/arm64/app.qen"
}
```

`entry` phải khớp `architecture` — trình biên dịch từ chối gói có `entry`
`native/x86_64/...` nhưng `architecture: ["arm64"]`, vì trên thiết bị đường dẫn
đó không tồn tại.

Một dự án có thể build cho cả hai kiến trúc mà không sửa manifest trên đĩa:

```bat
python sdk/cli/qeaf.py build <du-an> --target arm64 --config release
python sdk/cli/qeaf.py build <du-an> --target x86_64 --config release
```

Kết quả:

- `build/releases/<ten>.qeapp` khi target trùng kiến trúc manifest;
- `build/releases/<ten>-<arch>.qeapp` khi target khác kiến trúc manifest.

Manifest **trong gói** được viết lại theo target (`architecture` + `entry`);
manifest trên đĩa không bị sửa. `--target aarch64` là alias của `arm64`.
Kiểm tra module bằng `qeaf.py inspect <goi>`: `arch=arm64 (1)` cho thiết bị,
`arch=x86_64 (2)` cho host simulator.

### Mặc định của template và example

Template tạo dự án (`template_qeapp_native`, `template_qeapp_rust`) mặc định
**arm64**, vì đó là kiến trúc duy nhất cài được lên violet. Các example hướng
thiết bị cũng vậy: `filemanager-qeapp-native`, `terminal-qeapp-native`,
`terminal-qeapp`, `shellui-qeapp`, `videoplayer-qeapp`, `game-qeapp-native`.

Ba example còn lại mặc định x86_64 vì chúng là demo cho `qeaf-sim`:
`codeeditor-qeapp`, `game3d-qeapp-native`, `productlist-qeapp`. Đây không phải
chặn arm64 — cả ba đã được build thử bằng `--target arm64` và cho module
`arch=arm64 (1)`, ABI 6, gói `device: installable on violet`; codeeditor còn
giữ sẵn module arm64 đã build. Muốn đưa một demo lên máy, dùng đúng một lệnh:

```bat
python sdk/cli/qeaf.py build examples\game3d-qeapp-native --target arm64 --config release
python sdk/cli/qeaf.py validate examples\game3d-qeapp-native\build\releases\vqeaf-game3d-demo-arm64.qeapp --device
```


Kiểm tra gói arm64 gồm hai bước, và **máy ảo host không nằm trong đó**: `qeaf
simulate` chỉ chạy module `x86_64` và sẽ từ chối gói arm64
(`host simulator executes x86_64 modules only`). Với arm64, dùng `qeaf validate`
rồi cài lên thiết bị thật — mục *Kiểm chứng trên thiết bị* bên dưới.

## Vì sao không có GOT thật

Một module `.qen` không có bước nạp lại địa chỉ. Loader trên thiết bị
(`qen_loader.c`) `mmap` module ở **địa chỉ bất kỳ**:

```c
uint8_t *map = mmap(NULL, map_len, PROT_READ | PROT_WRITE | PROT_EXEC,
                    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
```

rồi chép `code | rodata | data` vào và `mprotect` trang code thành RX. **Không
có bước áp relocation nào.** Vì vậy một bảng GOT chứa con trỏ tuyệt đối sẽ trỏ
sai ngay khi module được map — không phải "khó", mà là **không thể**, trừ khi
sửa loader của hệ điều hành.

GOT ở đây cũng **không cần thiết**: `qenlink` từ chối mọi symbol chưa định
nghĩa (`undefined symbol: ...`), nên mọi đích đều đã nằm trong chính image.

## Cách linker xử lý (relax, không materialise)

`qenlink.py` **giải** cặp relocation GOT của aarch64 thành phép tính địa chỉ
trực tiếp, đúng như nhánh x86_64 đã làm với `GOTPCREL`:

| Relocation | Mã gốc | Thành |
| --- | --- | --- |
| `R_AARCH64_ADR_GOT_PAGE` (311) | `adrp xN, :got:sym` | `adrp xN, sym` |
| `R_AARCH64_LD64_GOT_LO12_NC` (312) | `ldr xN, [xM, :got_lo12:sym]` | `add xN, xM, #lo12` |

Hai điểm dễ sai, cả hai đều đã từng sai trong bản nháp đầu:

1. **`ldr` phải đổi thành `add`.** Giữ nguyên `ldr` thì nó đọc 8 byte đầu của
   biến và trả về rác thay vì địa chỉ.
2. **`add` không scale immediate.** `ldr xN,[xM,#imm]` nhân `imm12` với cỡ truy
   cập (÷8 cho 64-bit), còn `add xN,xM,#imm` thì không. Dùng immediate đã scale
   cho `add` sẽ lệch đúng 8 lần — link thành công, chạy sai.

`link_objects()` trả thêm khoá `got_relaxed` liệt kê mọi cặp đã giải, để test
kiểm tra **địa chỉ tính ra** chứ không chỉ kiểm tra "link được".

> `adrp` và `ldr` đi kèm **không** nhất thiết nằm cạnh nhau — compiler chèn
> lệnh khác vào giữa. Linker vá từng relocation tại offset riêng nên vẫn đúng;
> chỉ những công cụ kiểm tra giả định hai lệnh liền kề mới sai.

## Hai lỗi arm64 đã gặp thật

1. **`R_AARCH64_PREL32` (261) trong `.rodata`.** Template thiết kế có bảng
   offset 32-bit PC-relative (`static const ...` / generated design). Linker cũ
   chỉ nhận `adrp/add` nên arm64 build dừng với
   `aarch64 relocation type 261 is not position-independent`. `qenlink` nay
   vá `PREL16/32/64` bằng `S + A - P` (dùng địa chỉ image, không phải offset
   blob). x86_64 không dùng dạng này nên lỗi chỉ lộ trên arm64.
2. **Giới hạn 256 export của loader.** `qenlink` từng export **mọi** hàm
   global; VQGraphies/neon-files có 368 hàm nên điện thoại báo
   `load failed: too many exports` dù module hợp lệ. Runtime chỉ tra
   `create/start/pause/resume/stop/destroy/on_input`; linker nay chỉ đưa các
   hook lifecycle vào bảng export. neon-files giảm 368 → 5 export và chạy
   được trên violet. Lưu ý: `qeaf-run` hiện chỉ gọi
   `create/start/stop/destroy/on_input`; `pause`/`resume` có trong bảng nhưng
   không được runtime gọi (xem [OS_ALIGNMENT.md](OS_ALIGNMENT.md)).

## Khi nào vẫn gặp GOT

Nếu một ngày linker gặp dạng GOT khác (ví dụ `ldrsw`, `GOTTPOFF`), nó **dừng
hẳn** thay vì đoán:

```
aarch64 GOT access at 0x... is not a 64-bit ldr; cannot relax it to a direct
address (a .qen module has no runtime relocation, so a real GOT entry cannot be
filled in)
```

Cách né, nếu không muốn mở rộng linker — đánh dấu **cả khai báo và định nghĩa**
là hidden:

```c
/* shared.h */
__attribute__((visibility("hidden"))) extern int vqeaf_cart_count[5];

/* data.c */
__attribute__((visibility("hidden"))) int vqeaf_cart_count[5] = {2, 0, 5, 1, 4};
```

Chỉ thêm `-fvisibility=hidden` vào **lệnh biên dịch là không đủ**: khai báo
`extern` trong header vẫn default-visible nên tham chiếu vẫn preemptible và GOT
vẫn sinh ra. Phải sửa ở cả hai chỗ.

## Rust: `abi_version` phải khớp **chính xác** bảng API

Với Rust, lỗi hay gặp không phải GOT mà là **lệch phiên bản bảng API**. Runtime
chọn bảng theo ABI của module: module 2–6 nhận bảng v6, module 7 nhận bảng v7.
`ApiTable::from_raw` từ chối nếu `header.abi_version != Self::VERSION`:

```rust
if size < core::mem::size_of::<$raw>() as u32 || abi_version != $version {
    return Err(ApiError::InvalidTable);
}
```

`create()` chính là chỗ kiểm tra đó, nên khi lệch, triệu chứng là **handle NULL**
chứ không phải lỗi rõ ràng:

```
qeaf-run: abi=5 code=1120 exports=13
qeaf-run: create() returned NULL
```

Gói vẫn build, ký và `validate` **sạch** — chỉ chết lúc chạy trên máy thật. Vì vậy
template Rust phải khai `"abi_version": 6` trong `manifest.json` **và** dùng
`type Api = ApiV6;` trong `main.rs`; hai chỗ này do
`RustTemplateAbiTests` ghim lại. Một dự án v7 phải dùng `ApiV7` và
`"abi_version": 7`; v7 nhận `now_ms`/storage và export `on_tick`.

> **Đây là khác biệt riêng của Rust, không phải quy tắc chung của ABI.**
> Module **C** khai `"abi_version": 5` vẫn chạy tốt trên cùng thiết bị
> (`abi=5`, `start() = 0`), vì runtime truyền bảng v6 cho nó và C chỉ đọc phần
> đầu. Rust kiểm tra phiên bản **chính xác** rồi mới trả handle, nên phải chọn
> `ApiV6`/`ApiV7` đúng manifest. Đừng "sửa" lỗi Rust bằng cách hạ ABI toàn cục.

Rust **không** sinh relocation GOT: đo trên module arm64 thật chỉ thấy
`PREL32` (261), `ADR_PREL_PG_HI21` (275), `ADD_ABS_LO12_NC` (277),
`LDST8/32/64_ABS_LO12_NC` (278/285/286), `CALL26/JUMP26` (283/282) — không có
311/312. Nghĩa là nhánh relax GOT chỉ cần thiết cho **C**.

## Kiểm chứng trên thiết bị

```bat
:: chuyển gói sang máy — xem ghi chú về kênh SSH bên dưới
D:\Program\Python\python.exe D:\os-system\LinuxViolet\tools\ssh-exec.py run ^
  "/usr/bin/qeaf-install /tmp/app.qeapp"
D:\Program\Python\python.exe D:\os-system\LinuxViolet\tools\ssh-exec.py run ^
  "QEAF_HEADLESS=1 /usr/bin/qeaf-run /opt/apps/<id>"
```

Kỳ vọng:

```
INSTALL-OK <id>
qeaf-run: abi=6 code=<n> exports=<n>
qeaf-run: start() = 0
```

### Chuyển tệp: `put` hoặc HTTP

`ssh-exec.py put` đã chuyển được các gói arm64 ~100–400 KiB trong phiên
14/12/2026. Nếu dropbear đóng kênh giữa chừng (`put: remote closed the channel
after 73728 bytes`) hoặc payload lớn trên kênh `run` ném `EOFError`, dùng HTTP:
phục vụ thư mục build trên cùng subnet `rndis0` (host `192.168.42.2`, thiết bị
`192.168.42.1`) rồi để thiết bị tự tải:

```bat
:: host
python -m http.server 8765 --bind 192.168.42.2

:: thiết bị
wget -q -O /tmp/app.qeapp http://192.168.42.2:8765/app.qeapp
md5sum /tmp/app.qeapp
```

Thiết bị có `wget` và `nc`; **không có** subsystem SFTP (`EOF during
negotiation`).

## Kiểm gói trước khi cài: `qeaf validate --device`

Hai trình đọc trên máy **không** phải trình đọc JSON của Python:

- `qeaf-install` (`rootfs-overlay/usr/bin/qeaf-install`) lấy `id`, `name`,
  `entry` bằng `sed` **theo từng dòng**; nếu thiếu `entry` hoặc file không tồn
  tại, nó lùi về `native/arm64/app.qen`;
- `qeaf-run` (`tools/qeaf/src/qeaf-run.c`) tìm `"entry"` bằng `strstr` phẳng,
  rồi thử `native/arm64/app.qen`, `native/aarch64/app.qen`,
  `native/arm64v8/app.qen`.

Vì vậy một `manifest.json` hợp lệ với SDK vẫn có thể cài sai trên máy. Từ bản
cập nhật `qeaf-verify`/`qeaf-install` mới, installer kiểm cả ZIP an toàn, HMAC/
Ed25519, manifest (id/name/version/entry/icon/ABI/arch/quyền), module `.qen` và
policy cập nhật trước khi giải nén; gói x86_64 bị từ chối với `ARCH_UNSUPPORTED`
và UI Files/Browser hiện màn hình lỗi thay vì cài xong mới chết ở `qeaf-run`.
Lệnh sau kiểm **hợp đồng thiết bị** của SDK (entry < 128 byte, icon 64×64 BGRA
= 16384 byte, module phải là arm64, chữ ký hợp lệ, entry phải có trong gói;
**không** giới hạn kích thước gói hay số entry):

```powershell
python sdk\cli\qeaf.py validate build\releases\demo.qeapp --device
```

Kết quả đạt: `device: installable on violet`.

> `qeaf-install`/`qeaf-verify` **không** từ chối gói lớn hay nhiều entry —
> LinuxViolet chỉ giải nén và chép, nên SDK cũng bỏ trần kích thước/số entry
> cho bản build phát triển (chỉ còn trần cứng chống zip bomb 4 GiB). Module
> `.qen` không còn trần 8 MiB (QEN1 `module_size` là uint32 ≈4 GiB); export
> vẫn ≤ 256 ở loader. Xem [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

**Nén:** SDK ghi entry **stored**. Bản `sdk/qeapp/device.py` và
`sdk/qeapp/package.py` chấp nhận **stored hoặc deflate**, vì `busybox unzip`
trên máy đọc cả hai và các script trong `D:\os-system\LinuxViolet\tools\qeaf`
(`make_test_packages.py`) ghi deflate. Phương thức khác (bzip2, lzma) bị từ chối
với `COMPRESSION_UNSUPPORTED`.

**Chữ ký:** `qeaf-run` chỉ kiểm cấu trúc module khi chạy; **`qeaf-install` →
`qeaf-verify` kiểm `SIGNATURE` HMAC-SHA256 bắt buộc và `PUBLISHER.SIG` Ed25519
nếu có trước khi giải nén**, lưu publisher fingerprint vào `.qeaf-install` và
áp policy cập nhật (cùng khóa, không hạ version). Với `.vqea` chạy trực tiếp,
`qeaf-run` chỉ kiểm `SIGNATURE` 64 hex và SHA-256 payload, không kiểm HMAC. Xem
[OS_ALIGNMENT.md](OS_ALIGNMENT.md).
