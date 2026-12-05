# VQEAFEngine for AI agents

Bộ này mô tả cách agent làm việc với **VQEAFEngine** và QEAF/QEAPP, không phải
VXPEngine/MRE. Runtime là `.qeapp` native (ABI v6) trên QEAF OS/Máy ảo VQEAF;
engine/core/SDK/API có bản Rust trong `rust/`.

- Agent hỗ trợ Skills: dùng `skills/qeafengine-agent/` và gọi
  `$qeafengine-agent`.
- Agent không hỗ trợ Skills: đưa toàn bộ `skills/qeafengine-agent/PROMPT.md`
  vào system/developer prompt, rồi mở repository này làm workspace.
- Khi phân phối tài liệu: giữ cả `references/`; `SKILL.md` định tuyến theo
  nhiệm vụ và chỉ đọc reference cần thiết.

## Đọc nhanh

| Việc cần làm | Tài liệu |
|---|---|
| Hiểu kiến trúc Rust | `rust/README.md` |
| Chạy/kiểm tra gói `.qeapp` | `references/workflows.md` |
| Tạo dự án QEAPP native | `references/create-project.md` |
| Cấu trúc dự án và quyền sở hữu file | `references/project-layout.md` |
| Lỗi build/chạy/ABI/font | `references/troubleshooting.md` |
| Chọn font cho app (`manifest.font`) | `docs/FONTS.md`, Recipe 8 trong `SKILLS.md` |
| Công thức triển khai | `SKILLS.md` |

## Quy tắc bất biến

1. Không dùng `.vxp`, MRE, VXPEmu, `coremre`, ARM GCC hay quy trình VXPEngine.
2. Gói chuẩn là `.qeapp` format version 2, `runtime=native`, ABI v6.
3. Canvas QEAPP là **720×1560**; touch dùng toạ độ canvas, không phải panel.
4. Kiểm tra gói trước khi chạy; chữ ký HMAC-SHA256 là khoá phát triển, không
   xác thực danh tính nhà phát hành.
5. Font app lấy từ `manifest.font` (id trong `fonts/font_catalog.json`), không
   phải font IDE và không phải đường dẫn `.ttf`. Ba nơi phải khớp: catalog,
   `Family::ALL` (Rust core), `KNOWN_FONTS` (SDK Rust + SDK Python đã patch).
6. Không tuyên bố PASS nếu chưa chạy gói thật và có log/BMP/hash tương ứng.
