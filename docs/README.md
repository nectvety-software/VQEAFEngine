# Tài liệu VQEAFEngine

Đây là chỉ mục tài liệu của **VQEAFEngine** — IDE và SDK cho ứng dụng QEAPP
native trên QEAF OS. VQEAFEngine là dự án riêng, không phải VXPEngine; chỉ vỏ
giao diện/installer là tương tự.

## Tài liệu hiện hành

- [Máy ảo VQEAF](VM.md) — `qeaf-sim`, khung Redmi Note 7 Pro, nhúng framebuffer,
  cầu chạm, shell QEAF OS, chụp ảnh/quay video và đồng bộ thiết kế.
- [Thiết kế giao diện QEAPP](UI_DESIGNER.md) — kéo-thả thành phần, tỉ lệ màn
  hình, sinh `design/ui.json` + `src/ui_design.c/h` và xem trước trực tiếp.
- [Định dạng `.vqea`](VQEA_FORMAT.md) — container phân phối nâng cao, chữ ký,
  giới hạn và lệnh build/validate/extract.
- [Font giao diện](FONTS.md) — sáu family, đăng ký Qt, menu và đóng gói.
- [QEAPP native](../template_qeapp_native/README.md) — scaffold, ABI v6, `.qen`
  và quy trình build.
- [Engine Rust](../rust/README.md) — workspace 5 crate `qeaf-abi`, `qeaf-core`,
  `qeaf-sdk`, `qeaf-engine`, `qeaf-api`; build, chạy gói, chụp framebuffer và
  bảng đối chiếu phần đã thay thế C/Python.
- [README gốc](../README.md) — tổng quan, chạy từ mã nguồn và đóng gói.

## Phần VXP đã được loại bỏ

Các tài liệu `VXPEngine_Manual.md`, `VXP_PACKAGING_SIGNING.md`, `PIXEL_*`,
`CORE_*`, `TERRA_*`, `VPE_*`, `VXPGDX.md`, `coremre` và toàn bộ changelog/guide
của VXPEngine đã bị xoá cùng engine/coremre, template VXP và các gói core cũ.
Chúng không còn trong kho mã này; đừng dùng bất kỳ công cụ `.vxp`, MRE hay
VXPEmu nào để build, ký hay chạy `.qeapp`/`.vqea`.

`index.html` là bản tóm tắt HTML rút gọn của chỉ mục này. Trang **Tài liệu**
trong IDE dựng nội dung offline từ `app/documentation_content.py`, không đọc
các tệp Markdown ở trên.
