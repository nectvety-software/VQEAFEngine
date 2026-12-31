# Project layout — ai sở hữu gì, sinh ra gì

Quy tắc gốc: **mỗi thư mục có một chủ**. Sửa sai chỗ sẽ bị ghi đè ở lần build
sau, hoặc làm lệch bản đóng gói so với bản chạy từ mã nguồn.

## Cây repo

```text
VQEAFEngine/
  app/                     IDE PySide6 (nguồn giao diện gốc)
  product/vqeafengine/     phần riêng của VQEAFEngine: overlay, MSI, verify
  sdk/                     Python SDK đang build gói
  sdk/cli/                 qeaf.py (create/build/validate/preview/simulate/sign), vqea.py (gói cũ, tương thích)
  sdk/compiler/            qecompile.py, qen.py, qenlink.py, qenrust.py, toolchain.py
  sdk/qeapp/               đọc/kiểm gói .vqg, chữ ký, publisher, device rules
  sdk/rust/                crate no_std cho app Rust trong .qen
  sdk/simulator/           helper scanout cho qeaf-sim
  sdk/tools/               sim_arena_bound.py và công cụ SDK
  crates/                  Rust tooling workspace (std): qeaf-format/zip/sign/pack/vqea/cli
  framework/application_api/  header ABI v2–v6 + qeaf_material.h + qeaf_game*.h
  build/qeapp-simulator/   qeaf-sim.exe đóng sẵn (runtime host)
  template_qeapp_native/   template dự án C, ABI v6
  template_qeapp_rust/     template dự án Rust no_std
  examples/                dự án mẫu: game, game3d, productlist, codeeditor, ...
  docs/                    tài liệu Markdown + index.html offline
  ai/                      skill/prompt cho agent
  .agents/                 bản sao skill cho agent runtime
  simulator/               cầu nối Qt ↔ qeaf-sim
  packaging/               tài nguyên đóng gói dùng chung
  dist-vqeafengine/        output MSI của VQEAFEngine
  tmp/                     work root của từng lần build (không commit)
```

**Không có `rust/`.** Workspace engine cũ đã bị xoá; đừng tạo lại, đừng trích
`rust/README.md`, `rust/bin/qeaf-engine.exe` hay `rust/crates/qeaf-abi`.
Rust hiện có ba chỗ với ba mục đích khác nhau: `crates/` (tooling std),
`sdk/rust/` (API no_std cho app), `framework/application_api/` (header C).

## Bảng sở hữu

| Thư mục | Vai trò | Được sửa? |
|---|---|---|
| `app/` | IDE gốc, dùng chung với VXPEngine | **Hạn chế.** Chỉ sửa khi thay đổi thuộc về IDE nói chung |
| `product/vqeafengine/app_overlay/` | File chèn lên `app/` khi build | **Có** — nơi đặt hành vi riêng của VQEAFEngine |
| `product/vqeafengine/prepare_app.py` | Sinh overlay, rebrand, guard | **Có** |
| `product/vqeafengine/*.wxs` | Định nghĩa MSI và wizard | **Có** |
| `product/vqeafengine/build_release.ps1` | Pipeline đóng gói | **Có** |
| `product/vqeafengine/verify.py` | Smoke test bản đóng băng | **Có** |
| `sdk/cli/qeaf.py` | Mặt tiền SDK: create/build/validate/preview/simulate/sign | **Có** |
| `sdk/compiler/qen.py`, `qenlink.py`, `qecompile.py`, `qenrust.py` | Sinh/kiểm `.qen`, link PIC, orchestrate build | **Có** — giữ ABI/format |
| `sdk/qeapp/` | Đọc/kiểm `.vqg`, HMAC, publisher, device rules | **Có** |
| `sdk/rust/` | API no_std cho app `.qen` | **Có**, nhưng giữ hợp đồng ABI |
| `crates/qeaf-format` | `.qen` + manifest cho tooling | **Có** — golden test với Python |
| `crates/qeaf-zip` | ZIP reader/inflate | **Có** |
| `crates/qeaf-sign` | SHA-256/HMAC | **Có** |
| `crates/qeaf-pack` | `.vqg` assembly/sign/verify | **Có** |
| `crates/qeaf-vqea` | `bundle đời cũ` | **Có** |
| `crates/qeaf-cli` | binary `vqeaf` | **Có** |
| `framework/application_api/qeaf_api.h` | ABI v2–v6 đóng băng | **Có**, nhưng không đổi layout cũ |
| `framework/application_api/qeaf_material.h` | Material helpers | **Có** |
| `framework/application_api/qeaf_game*.h` | game layer header-only | **Có** |
| `template_qeapp_native/`, `template_qeapp_rust/` | Template dự án | **Có** — thay đổi lan sang mọi dự án mới |
| `docs/` | Tài liệu | **Có** |
| `ai/`, `.agents/` | Skill/prompt | **Có**, phải đồng bộ hai nơi |
| `dist-*`, `tmp/`, `target/`, `build/` | Output | **Không sửa tay** |

## Vì sao có overlay

`app/` là nguồn giao diện dùng chung. Nếu sửa trực tiếp, mọi thay đổi VQEAF sẽ
lẫn vào UI gốc và không thể build lại VXPEngine từ cùng cây.

`prepare_app.py` làm ba việc theo thứ tự:

1. Copy `app/` sang overlay mới (`VQEAFENGINE_OVERLAY_DIR`).
2. Chèn file trong `product/vqeafengine/app_overlay/` lên trên.
3. `rebrand_tree()` + `assert_no_legacy_naming()` để chặn chữ `VXP/vxp/.vxp`
   lọt vào bản shipped.

Hệ quả: muốn đổi hành vi riêng của VQEAFEngine thì thêm/sửa file trong
`app_overlay/`, rồi thêm guard tương ứng trong `prepare_app.py` để lần build sau
không mất thay đổi.

## Cây một dự án QEAPP

```text
MyApp/
  manifest.json            metadata gói, abi_version=6, font=<id>
  packaging/package.json   tên gói, phiên bản
  design/ui.json           thiết kế kéo-thả (có "font" nếu sửa trong designer)
  src/
    main.c                 app C (hoặc main.rs với Rust)
    ui_design.c/.h         sinh từ designer; .h có VQEAF_DESIGN_FONT
    qeaf_material.h        header Material — do SDK cung cấp, không sửa
  sdk/rust/                (chỉ dự án Rust) bản copy API no_std
  assets/
    icon.rgba              64x64 BGRA, 16384 byte
    icon.png               bản xem trước
  native/
    x86_64/app.qen         module đã build (sinh ra, không commit)
  build/
    debug/                 gói debug
    releases/              gói release
  tests/test_project.py    test scaffold
  build.py                 entry build, gọi SDK compiler
  compiler/qecompile.py    shim resolve SDK
```

`native/` và `build/` là output. Không sửa tay `.qen` — build lại từ `src/`.
Font **không** nằm trong dự án: runtime/thiết bị hỗ trợ cung cấp face; dự án chỉ
khai báo id trong `manifest.json`. Host `qeaf-sim` hiện dùng font mặc định.

## Bản đồ nguồn sự thật

| Câu hỏi | Đọc ở đâu |
|---|---|
| ABI có bao nhiêu field, kích thước bao nhiêu | `framework/application_api/qeaf_api.h` + `sdk/rust/src/api.rs` |
| Màu, thang chữ, Material | `framework/application_api/qeaf_material.h` |
| Family font, id, danh mục | `fonts/font_catalog.json` + `sdk/cli/qeaf.py` (`KNOWN_FONTS`) |
| Gói hợp lệ gồm những gì | `sdk/qeapp/package.py`, `sdk/compiler/qecompile.py` |
| `.qen` header và bảng import/export | `sdk/compiler/qen.py` + `crates/qeaf-format/src/qen.rs` |
| Manifest và giới hạn | `sdk/cli/qeaf.py` + `crates/qeaf-format/src/manifest.rs` |
| Đóng gói Rust (`vqeaf`) | `crates/qeaf-pack`, `crates/qeaf-cli` |
| Gói `.vqea` cũ (tương thích) | `sdk/cli/vqea.py` + `crates/qeaf-vqea` |
| Máy ảo, khung thiết bị, touch | `simulator/`, `docs/VM.md`, `build/qeapp-simulator/qeaf-sim.exe` |
| Designer và live sync | `app/widgets/ui_designer*.py`, `app_overlay/live_design_sync.py` |
| Font trong IDE/preview | `app/font_manager.py`, `docs/FONTS.md` |
| Game 2D / 3D | `docs/GAME_ENGINE.md`, `docs/GAME_3D.md`, `examples/game*-qeapp-native/` |
| MSI, shortcut, wizard | `product/vqeafengine/*.wxs` |

Khi tài liệu và mã lệch nhau, **mã là sự thật**. Sửa tài liệu theo mã, không
sửa mã theo tài liệu cũ. `docs/RUST_MIGRATION_AUDIT.md` ghi lại vì sao workspace
`rust/` cũ biến mất và trạng thái port Rust.

## File sinh ra, không commit

```text
target/
build/
native/**/*.qen
build/debug/
build/releases/
tmp/
dist-vqeafengine/
```

`.gitignore` đã có `target/`; không commit binary build hoặc work root `tmp/`.
