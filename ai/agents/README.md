# Project identity — đọc trước khi commit, push, hoặc tạo remote

> **VQEAFEngine và VXPEngine là HAI DỰ ÁN KHÁC NHAU.**
> Chúng chỉ dùng chung vỏ giao diện người dùng và installer. Không có quan hệ
> cha–con, không phải fork cùng một sản phẩm, không chia sẻ runtime.

Tài liệu này tồn tại vì một agent đã **push nhầm code VQEAFEngine vào repo
VXPEngine** (05/12/2026). Sự cố đã được xử lý: `VXPEngine/main` đã đưa về đúng
`ea19276`, và remote sai đã bị bỏ. Xem `INCIDENT-2026-12-05-wrong-remote.md`.

---

## 1. Bảng nhận dạng

| | **VQEAFEngine** (dự án này) | **VXPEngine** (dự án khác) |
|---|---|---|
| Thư mục | `D:\desktop-webapps\VQEAFEngine` | `C:\Program Files\VXPEngine` (bản cài) |
| Định dạng gói | `.qeapp`, `.vqea` | `.vxp` |
| Runtime | QEAF OS / Máy ảo VQEAF, ABI v6 | MRE / VXPEmu, `coremre` |
| Toolchain | `qeaf.py`, `qenlink`, Zig, C/C++17 freestanding | ARM GCC (`arm-none-eabi`), MediaTek MRE SDK |
| Ngôn ngữ UI | Python + PySide6 | Python + PySide6 *(dùng chung vỏ)* |
| Phiên bản | **1.0.0** | **2.0.0** |
| Repo GitHub | `nectvety-software/VQEAFEngine` (**đã tồn tại**) | `nectvety-software/VXPEngine` |

## 2. Luật cứng

1. **Repo này ĐÃ có remote, và nó đúng.** `origin` trỏ
   `https://github.com/nectvety-software/VQEAFEngine.git`; `git ls-remote --heads origin`
   trả `refs/heads/master` khớp HEAD. Trạng thái 05/12 (remote rỗng) đã **hết hiệu lực**
   — kiểm lại ngày 13/12/2026 khi audit chuyển sang Rust.

   > Lịch sử: bản trước của mục này ghi "CHƯA có remote, `git remote -v` rỗng là đúng".
   > Điều đó đúng vào 05/12 nhưng **sai từ khi repo được tạo**. Nếu còn giữ câu cũ, một
   > agent đọc tài liệu sẽ thấy `origin` VQEAFEngine, tưởng đó là cấu hình sai còn sót,
   > và xoá mất đường push hợp lệ.
2. **Không bao giờ trỏ remote về `VXPEngine`.** Push sẽ đưa code QEAPP/QEAF vào
   repo của một sản phẩm khác. `origin` phải luôn là repo **VQEAFEngine**.
3. Muốn push → xác nhận `origin` là `VQEAFEngine`, không phải `VXPEngine`. Nếu là VXP:
   `git remote set-url origin https://github.com/nectvety-software/VQEAFEngine.git`.
4. **Không `git add -A` / `git add .`** trong repo này. Cây làm việc có hàng trăm
   nghìn file build chưa được ignore — xem mục 4.
5. Trước mọi thao tác ghi lên remote, chạy `check-repo-identity.ps1` (mục 5).

## 3. Dấu hiệu bạn đang lẫn hai dự án

Các chuỗi sau **không được** xuất hiện trong code/tài liệu của VQEAFEngine:

- Định dạng và runtime: `.vxp`, `MRE_SDK`, `coremre`, `VXPEmu`, `vxpemu`, `S30+`
- Toolchain: `arm-none-eabi`, `armv5`, MediaTek/MRE SDK
- Phiên bản: `2.0.0`, `VXPEngine` trong tiêu đề, tên cửa sổ, đường dẫn cài đặt

Ngoại lệ **được phép giữ**: `MRE_SDK` và `D:/MRE/...` trong define CMake — đây là
tên biến môi trường thật của SDK, không phải thương hiệu sản phẩm.

Kiểm tra tự động:

```powershell
python product/vqeafengine/audit_legacy_naming.py
```

## 4. Bẫy Git của repo này (đã gặp thật, gây hậu quả thật)

### 4.1 `tmp/` và `reports/` KHÔNG nằm trong `.gitignore`

| Thư mục | Quy mô thực tế |
|---|---|
| `tmp/` | **19,4 GB — 447.472 file** (build scratch: `zig.exe` ×20, MSI cũ, thư mục stage) |
| `reports/` | 665 MB log |
| `fonts/` | hàng trăm file |

`git status` **gộp thư mục** nên chỉ hiện ~697 dòng — trông như chuyện nhỏ. Đếm
thật phải dùng:

```bash
git ls-files --others --exclude-standard -z \
  | tr '\0' '\n' | cut -d/ -f1 | sort | uniq -c | sort -rn | head
```

### 4.2 `*.msi.previous-*` lọt qua rule `*.msi`

Pattern `*.msi` **không khớp** file có đuôi `.msi.previous-20261202-051604`.
Kết quả: 6 file MSI ~520 MB sẵn sàng bị stage, và GitHub từ chối vì vượt
giới hạn 100 MB/file. Phải ignore tường minh:

```gitignore
*.msi.previous-*
tmp/
reports/*.log
dist-*/
```

### 4.3 Cây làm việc đã mất 5.288 file so với HEAD

`git status` hiện ~5.288 dòng `D`. Các thư mục **không còn trên đĩa**:
`engine/`, `_archive/`, `examples/`, `assets/`, `packaging/`, `third_party/`.

Đây là hệ quả của việc chuyển VQEAFEngine sang QEAPP-only — **không phải** file
bị xoá nhầm cần khôi phục, nhưng cũng **không được commit việc xoá** vào repo
VXPEngine. Chỉ stage đúng file `M` của công việc đang làm.

## 5. Kiểm tra trước khi push

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File ai/agents/check-repo-identity.ps1
```

Script kiểm tra: remote có trỏ VXPEngine không, có file `D` nào bị stage không,
có file >100 MB trong stage không, và thư mục đang đứng có đúng là VQEAFEngine
không. **Exit code 1 = dừng lại, không push.**

## 6. Quy trình stage an toàn

```bash
# 1. Chỉ lấy file đã track và đang sửa (M), bỏ qua D và ??
git status --porcelain | grep '^ M' | sed 's/^ M //' > modified.txt

# 2. Stage theo batch — xargs trên Git Bash lỗi
#    "assertion bc_ctl.arg_max >= LINE_MAX failed"
#    Dùng PowerShell: & git add -- @batch

# 3. Xác nhận: phải ra đúng số file M, KHÔNG có D
git diff --cached --name-status | cut -f1 | sort | uniq -c

# 4. Commit bằng file message — `-m` với here-string bị tách thành pathspec
git commit -F .git/COMMIT_MSG_TMP.txt
```

Huỷ stage sai bằng `git reset` (không `--hard`) — an toàn, không mất file.

## 7. `git push` treo im lặng

`credential.helper=manager` ở gitconfig hệ thống làm `git push` **treo vô hạn,
không in gì**, dù `git ls-remote` chạy tức thì. Sửa **local cho từng repo**:

```bash
git config --local credential.helper store
```

Không sửa system — sẽ ảnh hưởng mọi repo khác của người dùng.
