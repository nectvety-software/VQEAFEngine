# VQEAFEngine for AI agents

Bộ này mô tả cách agent làm việc với **VQEAFEngine** và QEAF/QEAPP, không phải
VXPEngine/MRE. Runtime là `.qeapp` native (ABI v6) trên QEAF OS/Máy ảo VQEAF.
SDK build/sign/validate là Python trong `sdk/`; runtime host là `qeaf-sim.exe`.
Rust hiện có workspace công cụ `crates/` (binary `vqeaf`) và SDK app `no_std`
trong `sdk/rust`; **không** có engine Rust cũ hay `qeaf-engine.exe`.

> **Đọc `agents/README.md` TRƯỚC khi commit hoặc push.**
> VQEAFEngine và VXPEngine là hai dự án khác nhau, nhưng `.git/config` của repo
> này vẫn trỏ `origin` về `VXPEngine.git` — cấu hình sai còn sót lại. Ngày
> 05/12/2026 một agent đã push code VQEAFEngine vào repo VXPEngine vì tin vào
> `git remote -v`. Chi tiết: `agents/INCIDENT-2026-12-05-wrong-remote.md`.

- Agent hỗ trợ Skills: dùng `skills/qeafengine-agent/` và gọi
  `$qeafengine-agent`.
- Agent không hỗ trợ Skills: đưa toàn bộ `skills/qeafengine-agent/PROMPT.md`
  vào system/developer prompt, rồi mở repository này làm workspace.
- Khi phân phối tài liệu: giữ cả `references/`; `SKILL.md` định tuyến theo
  nhiệm vụ và chỉ đọc reference cần thiết.

## Đọc nhanh

| Việc cần làm | Tài liệu |
|---|---|
| **Commit / push / tạo remote** | `agents/README.md` + `agents/check-repo-identity.ps1` |
| Chạy/kiểm tra gói `.qeapp` | `skills/qeafengine-agent/references/workflows.md` |
| Tạo dự án QEAPP native (C/Rust) | `skills/qeafengine-agent/references/create-project.md` |
| Cấu trúc dự án và quyền sở hữu file | `skills/qeafengine-agent/references/project-layout.md` |
| Lỗi build/chạy/ABI/font | `skills/qeafengine-agent/references/troubleshooting.md` |
| Chọn font cho app (`manifest.font`) | `docs/FONTS.md`, Recipe 7 trong `skills/qeafengine-agent/SKILLS.md` |
| Font thật trong app (không phụ thuộc `manifest.font`) | `docs/FONTS_LIBRARY.md`, `framework/application_api/qeaf_fonts.h`, `libs/fonts/rust/fonts.rs` |
| Python SDK / Rust tooling | `sdk/cli/README.md`, `crates/README.md` |
| **Dựng lại app mẫu Danh sách sản phẩm** | `prompts/productlist-qeapp-prompt.md` |
| Hợp đồng gói/ABI cho app mới | `prompts/qeaf-app-project-prompt.md` |
| **Tích hợp SDK/API mới với LinuxViolet (hai chiều)** | `prompts/sdk-os-integration-prompt.md` |
| **Tạo / cập nhật thư viện Rust + đóng gói `.vqe`** | `docs/RUST_LIBRARIES.md`, `prompts/rust-library-vqe-prompt.md` |
| **Bộ token & thành phần UI từ ảnh design-materials** | `docs/DESIGN_MATERIALS.md`, `framework/application_api/qeaf_design_materials.h`, `libs/design-materials/rust/design_materials.rs` |
| Thành phần, khối dựng sẵn, token | `docs/COMPONENTS.md` (sinh tự động) |
| Công thức triển khai | `skills/qeafengine-agent/SKILLS.md` |

## Quy tắc bất biến

1. Không dùng `.vxp`, MRE, VXPEmu, `coremre`, ARM GCC hay quy trình VXPEngine.
2. Gói chuẩn là `.qeapp` format version 2, `runtime=native`, ABI v6.
3. Canvas QEAPP là **720×1560**. App `on_input()` nhận toạ độ canvas;
   `qeaf-sim --touches` nhận toạ độ **panel 1080×2340** (×1.5).
4. Kiểm tra gói trước khi chạy; chữ ký HMAC-SHA256 là khoá phát triển, không
   xác thực danh tính nhà phát hành. LinuxViolet không kiểm HMAC/Ed25519;
   `qeaf-install`/`qeaf-run` chỉ kiểm cấu trúc, còn `.vqea` chạy trực tiếp chỉ
   kiểm `SIGNATURE` là 64 hex + SHA-256 payload.
5. `manifest.font` là metadata cho IDE/designer và SDK validation; **không phải
   font runtime**. Cả `qeaf-sim` và LinuxViolet đều vẽ face 8×8, không đọc
   trường này. Hai nơi phải khớp: `fonts/font_catalog.json` và `KNOWN_FONTS`
   trong `sdk/cli/qeaf.py`. App muốn TTF phải tự mang font và tự render; thư
   viện `org.vqeafengine.fonts` (`qeaf_fonts.h` / `fonts.rs`) làm sẵn việc đó
   (ngoại lệ nhúng font có chủ ý, xem `docs/FONTS_LIBRARY.md`).
6. Không tuyên bố PASS nếu chưa chạy gói thật và có log + ảnh panel/raw
   framebuffer + pixel hash tương ứng.
7. **Không push khi `origin` trỏ `VXPEngine`.** Remote không phải nguồn sự thật
   về danh tính dự án.
