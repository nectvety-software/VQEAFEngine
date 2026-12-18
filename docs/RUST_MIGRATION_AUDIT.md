# M0 — Repository Audit: VQEAFEngine → Rust Edition

**Ngày:** 13/12/2026 · **Repo:** `D:\desktop-webapps\VQEAFEngine` · **HEAD:** `3095f88`
**Cập nhật:** 14/12/2026 — xác minh lại source; các điểm đã đổi kể từ audit đầu nằm ở §A.
**Phạm vi:** M0 (audit). Không xóa Python, không viết lại IDE, không đổi ABI/format.

> Mọi kết luận dưới đây đến từ **chạy thật** hoặc **đọc source**, không từ tài liệu cũ.
> Ba chỗ tài liệu hiện hành **sai** được ghi ở §1.

---

## 0. Tóm tắt cho người quyết định

Tin tốt lớn nhất: **pipeline Rust → `.qen` → `.qeapp` đã chạy được thật**, không phải viết mới.

```
template_qeapp_rust  --qeaf build-->  .qeapp 40 KB  --qeaf-sim-->  render "Hello from Rust"
                     rustc x86_64-unknown-none / aarch64-unknown-none
```

Đã kiểm chứng trong phiên audit này: build x86_64 ✅, build arm64 ✅ (byte code AArch64 thật),
chạy trên simulator ✅ (`framebuffer hash=0x581f2bcd`, `outstanding allocs: 0`).

Tin xấu: cái **không** tồn tại là toàn bộ phần "Edition" — không có Cargo workspace,
không có crate nào của IDE/CLI/packager. Chỉ có **một** crate `qeaf-sdk` 999 dòng dùng cho
*ứng dụng*, không dùng cho *công cụ*. Khoảng cách từ đây đến §16 của prompt là ~9 milestone.

Ba phát hiện cần xử lý trước khi tin bất kỳ tài liệu nào (chi tiết §1):

| # | Tài liệu nói | Thực tế |
|---|---|---|
| 1 | `ai/agents/README.md`: repo **CHƯA có remote** | `origin` trỏ `nectvety-software/VQEAFEngine.git`, **tồn tại thật**, `ls-remote` trả `refs/heads/master` khớp HEAD |
| 2 | Prompt §14.14: chạy `check-repo-identity.ps1` trước commit | Script **exit 1** trên máy này: PowerShell không thấy `git` → gate không chạy được, không phải "pass" |
| 3 | `sdk/cli/vqea.py:50` trích `crates/vqeaf-pkg` cho giới hạn thiết bị | `crates/` **không tồn tại**, không có trong git history. Trích dẫn trỏ vào thứ đã biến mất |

---

## 1. Cấu trúc thực tế

### 1.1 Cây đang chạy

| Thư mục | Vai trò | Trạng thái |
|---|---|---|
| `app/` | Vỏ IDE Python + PySide6, **dùng chung với VXPEngine** | chạy được, 120 file / 10.572 dòng |
| `product/vqeafengine/build/app/` | Overlay sản phẩm sinh bởi `prepare_app.py` | **đây mới là bản ship** |
| `sdk/cli/` | `qeaf.py` (737) + `vqea.py` (831) | chạy được |
| `sdk/compiler/` | `qen.py` (322), `qenlink.py` (445), `qecompile.py` (338), `qenrust.py` (129), `toolchain.py` | chạy được |
| `sdk/rust/` | Crate `qeapp-sdk` 0.1.0, no_std, 999 dòng | **crate Rust duy nhất** |
| `sdk/simulator/` | `qesim.py` + `scanout.py` (chỉ build helper) | source C **đã mất** |
| `sdk/net/` | `http/rest/services` 904 dòng | chạy được |
| `framework/application_api/` | `qeaf_api.h`, `qeaf_game.h`, `qeaf_game3d.h`, `qeaf_material.h` | nguồn ABI |
| `template_qeapp_rust/` | Mẫu IDE dùng để scaffold | chạy được (đã kiểm) |
| `template_qeapp_native/`, `template_qeapp/` | Mẫu C và declarative | chạy được |

### 1.2 Những thứ prompt giả định có mà **không** có

> **14/12/2026:** toàn bộ `sdk/` và chính tài liệu này đang **untracked** (`git status`:
> `?? sdk/`, `?? docs/RUST_MIGRATION_AUDIT.md`). HEAD `3095f88` không chứa chúng. "Có trên
> đĩa" không đồng nghĩa "đã ở trong repo" — đừng xóa hay ghi đè như thể chúng đã được commit.

```
Cargo.toml                      -- KHÔNG có (không có workspace gốc)
rust-toolchain.toml             -- KHÔNG có
crates/                         -- KHÔNG có (kể cả trong git history)
rust/                           -- KHÔNG có (đã xóa 03/12 theo MEMORY.md)
apps/vqeaf-engine/              -- KHÔNG có
templates/rust-qeapp/           -- KHÔNG có; thật ra là template_qeapp_rust/ ở root
sdk/simulator/*.c               -- KHÔNG có; qeaf-sim.exe là binary đóng sẵn
```

`crates/vqeaf-pkg` đáng chú ý riêng: `sdk/cli/vqea.py` vẫn trích nó làm **nguồn sự thật**
cho giới hạn thiết bị (`DEVICE_MAX_BUNDLE` 16 MiB / 96 entry), kèm ghi chú rằng binary
`vqeaf-pkg` "chỉ quảng cáo .qeapp và chặn install sau
`install-disabled-until-verifier-is-implemented`". Nghĩa là: **con số giới hạn thiết bị
hiện không có gì cưỡng chế** — chúng mô tả một reader đã từng được viết trong một crate
không còn tồn tại. Bất kỳ ai port `.vqea` sang Rust cần biết điều này trước, để không
tưởng mình đang port một thứ đang chạy trên máy thật.

### 1.3 `app/vxp_runner.py` — file VXP trong repo VQEAF

726 dòng, mô tả "VXPEngine projects (MRE VXP, coremre)", dùng `VXPEMU_EXE` và
`MRE_SDK_DIR`. Trông như vi phạm quy tắc 9/10, nhưng:

* `app/main.py:46` import nó → `app/` là **vỏ dùng chung**, phải giữ để IDE cũ còn mở được.
* `product/vqeafengine/build/app/main.py` **không** import nó (grep rỗng) → bản ship **sạch**.

Kết luận: để nguyên. Đây là di sản của vỏ dùng chung, không phải tính năng VQEAF.
Đừng "dọn" nó khỏi `app/` — sẽ làm gãy IDE nguồn.

---

## 2. ABI v6 — Đã xác minh

`framework/application_api/qeaf_api.h:305-328`, struct `qeaf_app_api_v6`, **đúng 15 entry**:

```
v2  size, abi_version, log_utf8, draw_text, request_permission, read_file, free
v3  blit_pixels, read_file_part
v4  draw_text_weighted
v5  layout_split_weighted
v6  measure_text, draw_text_ex, fill_rounded_rect, draw_elevation
```

Đặc tính ràng buộc mọi thiết kế Rust SDK:

* **Freestanding**: `.qen` không có libc, không allocator, không syscall.
  `qenlink` từ chối symbol chưa định nghĩa → `malloc`/`printf`/`sin` **không link được**.
* ABI **v7** thêm `write_file`/`list_dir`/`remove_file`, `now_ms` và export
  tuỳ chọn `on_tick`. SDK Rust có `ApiV7` và hook `on_tick`; module v7 nhận
  bảng v7, module v6 vẫn nhận bảng v6.
* **Không có**: audio, network, `request_frame`/`sleep`. Timer là `now_ms` +
  `on_tick`, không phải thread hay background task.
* `qeaf-sim.exe` vẫn là ABI v6 vì source C đã mất; test v7 chạy trên
  LinuxViolet `qeaf-run-host`/thiết bị.

→ **Rust SDK không được hứa audio, network, background task.** Timer/storage
chỉ hứa khi manifest là ABI v7 và runtime tương ứng tồn tại.

---

## 3. Compiler Rust — Trạng thái thật (quan trọng nhất)

### 3.1 Kiến trúc đang có

`sdk/compiler/qenrust.py` **không** dùng Cargo. Nó dựng một wrapper `lib.rs` tổng hợp:

```rust
#![no_std]  #![no_main]
#[panic_handler] fn panic(_:&core::panic::PanicInfo)->!{loop{}}
#[path="sdk_src/lib.rs"] mod qeapp;  use qeapp as qeapp_sdk;
#[path="app_src/main.rs"] mod app;
fn main() {}
```

rồi `rustc --crate-type bin --emit=obj --target <T> --cfg qeapp_combined_crate`,
sau đó `qenlink.link_objects([obj], arch)` → `qen.build_module(...)` → `validate_module`.

Cờ đáng chú ý: `-C panic=abort`, `-C relocation-model=pic`, `-C codegen-units=1`,
`-C debuginfo=0`, và `-C target-feature=+strict-align` **chỉ cho arm64** (AArch64 fault
khi truy cập lệch; x86 thì không).

### 3.2 Bằng chứng chạy thật (phiên này)

| Kiểm tra | Kết quả |
|---|---|
| `rustc --version` | 1.100.1 |
| target `x86_64-unknown-none` | **đã cài** |
| target `aarch64-unknown-none` | **đã cài** |
| `qeaf build` (x86_64) | `compiled 1 sources, signed and validated` → 40 KB `.qeapp` |
| chạy trên `qeaf-sim` | `Rust QEAPP v6: start/stop`, 4 draw, `hash=0x581f2bcd`, `allocs: 0` |
| `qeaf build` (arm64, qua manifest) | thành công |
| header module arm64 | `magic=QEAF-QEN1 arch=1 abi=6 code=1760 rodata=96 data=16 bss=0` |
| byte code arm64 | `00000014 fe0f1ef8 f44f01a9` = `stp x29,x30` — **AArch64 thật** |

Kết luận: **M3 không phải "xây compiler", mà là "làm cho nó dùng được"**. Phần lõi đã đúng.

### 3.3 Blocker thật của M3 (xếp theo mức chặn)

| # | Blocker | Bằng chứng | Ảnh hưởng |
|---|---|---|---|
| B1 | ~~**`build` không có cờ `--target`**~~ **đã sửa 14/12** | Nay `qeaf build --target arm64|aarch64|x86_64`; manifest trong gói được viết lại, manifest trên đĩa giữ nguyên | Prompt §5.2; build chéo không cần sửa tay |
| B2 | ~~**Arch lấy từ manifest lúc build, không từ CLI**~~ **đã sửa 14/12** | `qecompile.py` nhận `target`, canonicalize `aarch64`→`arm64`; mỗi lần build một arch, cùng source | Build được cả hai gói từ một project |
| B3 | ~~**Không có cờ `--debug`/`--release`**~~ **đã rõ** | `qeaf build --config release|debug|all` (`qeaf.py`); không có cờ riêng `--debug`/`--release` | Chấp nhận được; `--target` đã có |
| B4 | **Nhánh `build_stub` rơi âm thầm** | `qecompile.py:250` cũ: không source & không `.qen` → module **rỗng**, build vẫn báo thành công | Vi phạm **quy tắc 5/6**. **Đã sửa trong phiên audit này** → nay `raise ValueError` |
| B5 | `TARGETS` chỉ có `x86_64`/`arm64` | `qenrust.py:10-13` | Không có `armv7`, không có target tuỳ biến |
| B6 | Không có build cache / incremental | `tempfile.TemporaryDirectory` mỗi lần, `codegen-units=1` | Prompt §4.2 "khi khả thi" — chấp nhận được nhưng chậm |
| B7 | Không có `.cargo/config`, không có linker script | dùng wrapper + qenlink thay thế | **Đây là điểm đúng**, đừng "sửa" bằng cách thêm Cargo: `.qen` không phải ELF |

### 3.3.1 ~~Bẫy UX đo được: `create --rust` mặc định ra arm64~~ — ĐÃ ĐỔI LẠI 14/12

> **Trạng thái cuối 14/12:** `qeaf.py` đặt `default="arm64"`, vì arm64 là kiến
> trúc duy nhất cài được lên NovaLinux violet; `x86_64` chỉ dành cho
> `qeaf-sim` và đạt được bằng `build --target x86_64` (không sửa manifest).
> Đoạn dưới là lịch sử của bản audit 13/12, khi default còn là arm64 và
> simulator từ chối gói đó; nó giải thích vì sao từng có giai đoạn default
> x86_64, nhưng default đó đã bị đảo lại theo yêu cầu arm64-first.

```
qeaf create FreshApp --rust              → architecture ["arm64"], entry native/arm64/app.qen
qeaf create FreshX   --rust --arch x86_64 → architecture ["x86_64"], entry native/x86_64/app.qen
qeaf build FreshApp --target x86_64      → FreshApp-x86_64.qeapp (manifest trên đĩa vẫn arm64)
```

Hệ quả thực tế, đã chạy thử trong audit:

```
$ qeaf build FreshApp && qeaf-sim FreshApp.qeapp
ERROR: host simulator executes x86_64 modules only (package is arm64)
```

Người mới dùng làm đúng theo hướng dẫn (§9: `vqeaf new HelloRust --template rust-qeapp`)
sẽ nhận project **không chạy được trên simulator** mà máy họ đang có, và thông báo lỗi
không nói cách sửa. Với `--arch x86_64` thì chạy ngay: `Hello from Rust QEAPP v6`.

Đề xuất khi đó (13/12) là `create` mặc định **x86_64** (arch của simulator đi
kèm), và `--arch arm64` nói rõ "chạy trên thiết bị thật". Ngày 14/12, khi arm64
được đưa thành đường chính, default đã đảo lại **arm64**; muốn chạy simulator
thì build `--target x86_64`. `--arch x86_64` vẫn dùng được cho project chỉ
nhắm host.

### 3.4 Vì sao *không nên* chuyển sang Cargo cho module

`qenlink` là linker PIC tối giản cho `.qen`: nó **relax GOT** (`x86_64`: 311 GOTPCREL →
địa chỉ trực tiếp; 312 `ldr`→`add` cho arm64), gộp section thành `code|rodata|data|bss`,
và bỏ mọi thứ khác. Một `cargo build` sinh ELF đầy đủ với `.eh_frame`, `.comment`,
relocation chưa giải quyết — `qenlink` **không** nhận. Giữ `rustc --emit=obj` là quyết
định kỹ thuật đúng, không phải nợ kỹ thuật.

Cargo vẫn nên dùng cho **công cụ** (`vqeaf` CLI, IDE, packager) — nơi chạy trên desktop,
có std, có crate ecosystem. Hai thế giới khác nhau, đừng trộn.

---

## 4. `.qeapp` và `.vqea`

### 4.1 `.qeapp`

| Thành phần | Giá trị thật |
|---|---|
| Định dạng | ZIP, **`ZIP_STORED`** (`qecompile.py:302`) |
| Manifest | `format_version: 2`, `runtime: "native"`, `abi_version: 6` |
| Entry | `native/<arch>/app.qen` |
| Ký | entry `SIGNATURE` 64 byte, header `VQEAF-QEAPP-V1`, key `VQEAF-QEAPP-DEV-KEY-2026` |
| Trần **file** | image cũ: `QEAPP_MAX_FILE` = **2 MiB**; LinuxViolet không còn trần |
| Trần **module** | image cũ: `QEAPP_NATIVE_MAX` = **8 MiB**; LinuxViolet loader bỏ trần, simulator repo này 256 MiB |
| Trần store trên máy | `QEAPP_STORE_MAX_PACKAGE` = **512 KiB** |

`ZIP_STORED` nghĩa là `ENTRY_MAX_UNCOMPRESSED` 512 KiB **không áp dụng** cho native module
(nhánh đó chỉ chạy khi `method != 0`). Nhưng **store trên máy vẫn 512 KiB** — đây là trần
thật khi cài lên điện thoại. Gói 40 KB hiện tại còn rất xa.

### 4.2 `.vqea` — đặc tả cần bảo toàn

```
manifest.vqea.json  +  payload .qeapp (đã ký)  +  fonts/  +  advanced/  +  SIGNATURE
```

Chữ ký (`vqea.py:171-180`) — **thứ tự này không được đổi**:

```python
digest = hmac.new(DEV_KEY, SIG_HEADER, sha256)
for name in sorted(entries):
    if name == SIGNATURE_NAME: continue
    digest.update(name.encode('utf-8')); digest.update(b'\0')
    digest.update(struct.pack('<I', len(data)));  digest.update(data)
hexdigest()
```

Tức là: HMAC-SHA256 trên chuỗi `(tên NUL độdài_LE32 nội_dung)` của **mọi entry trừ
SIGNATURE**, sắp theo tên tăng dần. Bất kỳ port Rust nào cũng phải sinh **đúng chuỗi byte**
này, nếu không `.vqea` cũ sẽ fail verify.

Giới hạn: `MAX_BUNDLE_SIZE` 16 MiB / 96 entry / `MAX_ENTRY_SIZE` 16 MiB; hard cap chống
zip bomb 4 GiB / 2 GiB **không bao giờ nới**.

### 4.3 `qen` — layout

`QEAF-QEN1`, header 64 byte, rồi `code | rodata | data | imports | exports`.
**`.bss` không nằm trong file**; loader zero-fill. Trường: `bss_size` ở offset 33,
`payload_hash` FNV-1a 32 ở 49, `min_api` ở 53.

---

## 5. Bảng chuyển đổi: Python → Rust

| Module hiện tại | Dòng | Đề xuất | Lý do |
|---|---|---|---|
| `sdk/compiler/qen.py` | 322 | **Rust `qeaf-qen`** — ưu tiên 1 | Định dạng nhị phân thuần, không phụ thuộc; test dễ; là nền cho mọi thứ khác |
| `sdk/compiler/qenlink.py` | 445 | **Rust `qeaf-linker`** — ưu tiên 1 | Đọc ELF64, relax GOT, gộp section. `goblin` làm được; cần test golden theo arch |
| `sdk/cli/vqea.py` phần sign | ~60 | **Rust `qeaf-signing`** — ưu tiên 1 | `hmac`+`sha2`; phải khớp byte-exact với Python |
| `sdk/cli/vqea.py` phần zip | ~200 | **Rust `qeaf-vqea`** — ưu tiên 2 | `zip` crate; giữ nguyên giới hạn |
| `sdk/cli/qeaf.py` (737) | 737 | **Rust `qeaf-cli`** — ưu tiên 2 | `clap`; đây là mặt tiền, làm sớm để dùng hằng ngày |
| `sdk/compiler/qecompile.py` | 338 | **Rust `qeaf-packager`** — ưu tiên 3 | Orchestration; gọi `rustc`/`zig` qua process |
| `sdk/compiler/qenrust.py` | 129 | **Rust `qeaf-compiler`** — ưu tiên 3 | Chỉ là orchestrate `rustc`; port nhỏ |
| `app/signing_service.py` | 397 | **giữ, gọi qua CLI** — ưu tiên 4 | Có UI state + trust store; FFI không đáng |
| `app/main.py` | 4256 | **Rust `qeaf-ui` (egui)** — M7 | Việc lớn nhất; chỉ làm sau khi CLI chạy |
| `app/project_store.py`/`project_template.py` | 574 | **Rust `qeaf-project`** — M7 | Scaffold + registry |
| `app/qeapp_runner.py` | 318 | **Rust `qeaf-simulator`** — M7 | Chỉ là spawn process + đọc stdout |
| `sdk/simulator/qesim.py` | — | **giữ Python** | Source C đã mất; chỉ còn build helper. Đừng port thứ không có source |
| `sdk/net/` | 904 | **giữ** tới khi có lý do | Không nằm trong §16 tiêu chí |
| `app/vxp_runner.py` | 726 | **giữ nguyên** | Di sản vỏ dùng chung, không thuộc VQEAF |

### 5.1 Nguyên tắc "không xóa trước khi có test tương đương" (quy tắc 8)

Cách làm đề xuất: mỗi crate Rust có một bộ **golden fixture** sinh từ Python **trước khi**
port. Ví dụ `qeaf-qen`: dùng `qen.build_module` của Python sinh 12 module mẫu (mỗi arch,
mỗi abi_version, có/không bss, có/không exports) → lưu vào `tests/fixtures/`. Rust phải
sinh ra **byte y hệt**. Chỉ khi đó mới được sửa Python để gọi Rust.

---

## 6. Kiến trúc mục tiêu (đề xuất, có điều chỉnh so với prompt)

Prompt §3 đề xuất 18 crate. Thực tế **không nên** tạo 18 crate rỗng. Đề xuất gộp:

```
VQEAFEngine/
├── Cargo.toml                 (workspace, [workspace.members])
├── rust-toolchain.toml        (ghim channel, tránh lệch 1.100.1)
├── crates/
│   ├── qeaf-format/           # qen + qeapp manifest + vqea (gộp 3 crate nhỏ)
│   ├── qeaf-linker/           # qenlink port
│   ├── qeaf-pack/             # sign + build .qeapp/.vqea (gộp signer+packager+vqea)
│   ├── qeaf-cli/              # binary `vqeaf`
│   └── qeaf-ui/               # IDE (M7, tạo sau)
├── sdk/rust/                  # GIỮ NGUYÊN: crate no_std cho ứng dụng
├── template_qeapp_rust/       # GIỮ NGUYÊN
└── sdk/ (Python)              # GIỮ tới M8, làm oracle
```

Lý do gộp: `qeaf-abi`+`qeaf-core`+`qeaf-manifest` hiện chỉ là vài trăm dòng; tách 18 crate
làm tăng ma sát build mà không tăng giá trị. Có thể tách lại sau khi crate lớn lên.

**Tách bạch quan trọng**: `sdk/rust/` (no_std, chạy trong `.qen`) **không bao giờ** được
gộp vào workspace dùng `std`. Đó là hai target khác nhau.

### 6.1 Framework UI

Đề xuất **egui/eframe** cho M7:

* Thuần Rust, không cần C++ toolchain → build trên Windows dễ hơn Slint.
* Immediate mode phù hợp panel-heavy IDE (build log, inspector) hơn retained.
* `eframe` đóng gói đơn file `.exe` sẵn.
* Rủi ro: accessibility yếu (prompt §8 có nêu). Cần đo trước khi cam kết.

---

## 7. Roadmap — điều chỉnh theo thực tế

Prompt xếp M1→M9. Với audit này, **thứ tự nên đổi**: format trước CLI, vì CLI cần format.

| M | Nội dung | Điều chỉnh |
|---|---|---|
| **M0** | Audit | ✅ xong (tài liệu này) |
| **M1** | Workspace + `qeaf-format` (qen/manifest) | Golden fixture từ Python trước khi viết Rust |
| **M2** | `qeaf-cli` + `doctor` + `inspect` | Sớm hơn prompt một bước: cần để test M1 |
| **M3** | **Sửa compiler đang có** (B1-B4) | Không viết mới. Thêm `--target/--debug`, bỏ `build_stub` |
| **M4** | `qeaf-pack` `.qeapp` | So byte với `qecompile.py` trên cùng input |
| **M5** | `.vqea` + sign | **Verify chéo**: gói Rust ↔ validate Python và ngược lại |
| **M6** | Rust SDK mở rộng | Đã có nền; bổ sung `graphics`/`assets`, tài liệu |
| **M7** | IDE egui | Sau khi CLI ổn định |
| **M8** | Thay Python từng bước | Chỉ khi golden test xanh |
| **M9** | Release | CI + checksum |

### 7.1 Việc phải làm **trước** M1 (dọn nợ nhận thức)

> **14/12/2026:** cả 5 việc đã xong trong working tree; M1 có thể bắt đầu.

1. ~~**Sửa `ai/agents/README.md`**~~ — **xong**: README nay ghi remote tồn tại và đúng.
2. ~~**Sửa `check-repo-identity.ps1`**~~ — **xong**: có `Resolve-Git` fallback; chạy
   14/12 trả `KET QUA: qua het kiem tra - co the push`, exit 0.
3. ~~**Sửa comment `vqea.py:50`**~~ — **xong**: comment nay ghi `crates/vqeaf-pkg` không
   tồn tại và `DEVICE_MAX_*` là specification, không phải kiểm tra đang chạy.
4. ~~**Chốt số phận `build_stub`**~~ — **đã làm trong phiên audit**: `qecompile.py` không
   còn rơi vào stub; thiếu source + thiếu module nay là `ValueError` (§B4). `qeaf create`
   vẫn ghi stub để project mới build được ngay, đó là chủ ý đúng của scaffolding.
5. ~~**Đổi default arch của `create` sang arm64**~~ — **xong 14/12 (arm64-first)**:
   `qeaf.py` default `arm64`, help text nói rõ `x86_64` chỉ cho `qeaf-sim` và đạt
   được bằng `build --target x86_64`.

---

## 8. Ma trận rủi ro

| Rủi ro | Mức | Giảm thiểu |
|---|---|---|
| Port `.vqea` lệch thứ tự ký → gói cũ fail | **Cao** | Golden test: gói Python sinh → Rust verify, và ngược lại |
| `qenlink` port sai GOT relax → module chết im lặng | **Cao** | Test theo arch; loader không relocation nên lỗi rất khó thấy |
| Rust SDK hứa timer/audio mà ABI không có | **Cao** | §2: chỉ 15 entry. Ghi giới hạn vào docs, không thêm API giả |
| egui không đạt yêu cầu accessibility | Trung bình | Đo ở M7 trước khi cam kết; fallback Slint |
| Phình crate → build chậm | Trung bình | Gộp như §6; chỉ tách khi >2.000 dòng |
| Agent sau xóa `origin` vì tin README cũ | **Cao** | Việc #1 §7.1 |
| `build_stub` lọt vào release | Trung bình | Việc #4 §7.1 |

---

## 9. Tiêu chí hoàn thành M0

- [x] Audit source tree thực tế
- [x] Audit ABI v6 (15 entry, xác minh từ header)
- [x] Audit `.qeapp` (zip/STORED, manifest v2, trần 2/8 MiB/512 KiB)
- [x] Audit `.vqea` (HMAC-SHA256, thứ tự ký, giới hạn)
- [x] Audit compiler/linker (`qenrust` chạy thật, 2 target)
- [x] Audit simulator (binary đóng sẵn, source mất)
- [x] Xác định module Python chuyển được / phải giữ
- [x] Xác định blocker `.qen` (B1–B7)
- [x] Sơ đồ kiến trúc mục tiêu
- [x] Roadmap + task từng milestone
- [x] Ghi nhận 3 chỗ tài liệu sai

**14/12/2026: cả 5 việc ở §7.1 đã xong** trong working tree; M1 có thể bắt đầu.

---

## 10. Phụ lục — lệnh tái lập

```bash
# xác minh Rust pipeline (đã chạy trong audit này)
cp -r template_qeapp_rust /tmp/HelloRust && rm -rf /tmp/HelloRust/build
.venv/Scripts/python.exe sdk/cli/qeaf.py build /tmp/HelloRust
./build/qeapp-simulator/qeaf-sim.exe /tmp/HelloRust/build/releases/*.qeapp

# đổi arch: sửa manifest.json architecture[0] + entry, KHÔNG có cờ CLI (blocker B1)
# kiểm module:
python -c "import zipfile,struct;q=zipfile.ZipFile('...').read('native/arm64/app.qen');print(q[:9],q[10],q[11])"

# toàn bộ test hiện có
run_windows.bat test          # 237 test
```

---

## A. Xác minh lại 14/12/2026 (sau audit 13/12 và phiên arm64)

HEAD vẫn là `3095f88`; không có commit mới. Các kết luận cấu trúc của audit vẫn đúng,
nhưng working tree đã thay đổi ở những điểm sau (đều nằm ngoài git):

| Điểm | Trạng thái cuối 14/12 | Bằng chứng |
|---|---|---|
| `create --arch` default | **arm64** (arm64-first; x86_64 chỉ cho simulator) | `sdk/cli/qeaf.py`, help nói rõ `--target` cho host |
| `build` flags | `--config release|debug|all`, `--stored`, **`--target arm64|aarch64|x86_64`** | `sdk/cli/qeaf.py`; `qecompile.py` canonicalize alias |
| `qeaf inspect` | Có; in manifest + header `.qen` (arch/ABI/sizes/exports), `--json` | `sdk/cli/qeaf.py` |
| `qecompile.py` build_stub | Không còn rơi vào stub; raise `ValueError` | `sdk/compiler/qecompile.py` |
| `qenlink` arm64 | Nhận `PREL16/32/64`; chỉ export lifecycle hooks (loader cap 256) | `sdk/compiler/qenlink.py` |
| `vqea.py` comment `crates/vqeaf-pkg` | Đã sửa thành "specification, not a check" | `sdk/cli/vqea.py` |
| identity gate | PASS, exit 0 | `check-repo-identity.ps1` chạy 14/12 |
| `sdk/` trong git | **untracked** (`?? sdk/`) | `git status --porcelain -- sdk` |
| audit này trong git | **untracked** | `git status --porcelain -- docs/RUST_MIGRATION_AUDIT.md` |

### A.1 Những gì vẫn còn là blocker

- **IDE Rust**: chưa có (M7).
- **`.vqea` byte-identical container**: chưa thể nếu không có zlib; xem A.3.
- **`vqeaf build` trong Rust**: compiler pipeline (rustc + qenlink) vẫn là Python; Rust CLI
  hiện `package` một module đã biên dịch. Port `qenlink` là bước tiếp theo nếu muốn build
  hoàn toàn bằng Rust.

### A.2 Quyết định cho M1

Tạo workspace cho **công cụ desktop** (std) và **không** gộp `sdk/rust` (no_std) vào đó:

```
Cargo.toml                 workspace: crates/*
crates/qeaf-format/        .qen + manifest, có golden fixture sinh từ Python
sdk/rust/                  giữ nguyên, build độc lập (exclude khỏi workspace)
```

Các crate sẽ được tách khi lớn lên; không tạo crate rỗng. `cargo test` trong WSL
(`cargo 1.100.1`, `rustc 1.100.1`) là bằng chứng build của M1.

**Kết quả M1 (14/12/2026):** workspace + `crates/qeaf-format` đã tạo và test xanh:

```
cargo test --offline           32 passed (8 unit + 14 manifest + 10 qen golden)
cargo test --offline --release 32 passed
cd sdk/rust && cargo check     ok  (no_std crate vẫn build độc lập)
```

`.qen` golden fixture sinh từ `sdk/compiler/qen.py` nằm ở
`crates/qeaf-format/tests/fixtures/`; script tái sinh là
`crates/qeaf-format/tests/generate_fixtures.py`. Root `/target/` đã được thêm vào
`.gitignore`.

### A.3 Kết quả M2–M5 (14/12/2026)

Toàn bộ test của workspace: **70 passed** (`cargo test --offline`), gồm unit test,
golden test và test tích hợp.

**M2 — CLI Rust.** `crates/qeaf-cli` tạo binary `vqeaf`:
`version`, `doctor`, `inspect`, `validate`, `package`, và nhóm
`vqea build|validate|inspect|extract|library`. `inspect` đọc `.qeapp/.vqea/manifest.json`,
kiểm tra cấu trúc module, và xác minh HMAC của `.qeapp`. `doctor` kiểm tra SDK,
ABI header, template, simulator, Python, rustc/cargo/zig và Rust targets.
Không dùng `clap` vì môi trường offline không có crate; parser tay giữ exit code
0/1/2 rõ ràng.

**M3 — `--target`.** `qeaf.py` và `qecompile.py` nhận
`--target arm64|aarch64|x86_64`. Project manifest trên đĩa **không bị sửa**; chỉ
manifest đóng trong gói được viết lại (`architecture` + `entry`). Đã chạy thật với
Windows Python 3.12 + rustc 1.100.1:

```
qeaf build HelloRustTarget --target arm64   -> hello-qeapp-rust-arm64.qeapp
  manifest arch=[arm64] entry=native/arm64/app.qen
  module arch=arm64 abi=6 code=1760
qeaf build HelloRustTarget --target x86_64  -> hello-qeapp-rust.qeapp
  manifest arch=[x86_64] entry=native/x86_64/app.qen
  module arch=x86_64 abi=6 code=1984
qeaf-sim hello-qeapp-rust.qeapp
  Rust QEAPP v6: start/stop, framebuffer hash=0x581f2bcd, allocs 0
```

**M4 — `.qeapp`.** `crates/qeaf-pack` port `qecompile`/`package.py`: manifest + module +
assets, HMAC-SHA256, ZIP_STORED. Golden test dùng project fixture và gói do Python sinh:

```
Python .qeapp : 19.788 bytes  sha256 9640f876…7a80
Rust   .qeapp : 19.788 bytes  sha256 9640f876…7a80   (byte-for-byte)
```

Chữ ký của gói Python được Rust verify, và gói Rust được `vqeaf validate` chấp nhận.
SHA-256/HMAC nằm ở `crates/qeaf-sign`, có test vector RFC 4231 và NIST.

Gói golden cũng chạy thật trên simulator:
`qeaf-sim golden.qeapp` → lifecycle `create start pause resume stop destroy`,
4 draw, `framebuffer hash=0x581f2bcd`, `outstanding allocs: 0`.

**M5 — `.vqea`.** `crates/qeaf-vqea` port build/read/validate/extract:

```
manifest.vqea.json : Rust == Python (byte-for-byte, 767 bytes)
SIGNATURE          : 63bcad1e1b74a5117d2dc1bc9ead6587260dc40385a035c9402c92a65476d99e
                     (Rust == Python)
Python vqea validate <bundle do Rust tạo> -> "VQEA valid: org.vqeaf.golden 1.0.0"
Python vqea extract  <bundle do Rust tạo> -> payload sha256 9640f876…7a80
```

**Khác biệt có chủ ý:** Python nén manifest/font/advanced bằng zlib level 9
(`ZIP_DEFLATED`), còn Rust ghi `ZIP_STORED`. Vì HMAC phủ dữ liệu *chưa nén*, chữ ký và
nội dung giải nén giống hệt; container bytes khác nhau. Muốn byte-identical cả container
phải tái tạo đúng thuật toán nén của zlib, điều này cần zlib thật (không có trong repo
offline) và là lý do duy nhất M5 chưa đạt tiêu chí byte-for-byte toàn archive.


