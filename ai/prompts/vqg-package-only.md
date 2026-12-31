# Prompt chuẩn — Gói ứng dụng `.vqg` (duy nhất) cho VQEAFEngine / QEAF Os

> Áp dụng cho mọi tác vụ build, đóng gói, cài đặt, chạy, kiểm thử và viết tài
> liệu/prompt/skill liên quan đến ứng dụng trên **QEAF Os** (`D:\os-system\QEAF`)
> và SDK **VQEAFEngine** (`D:\desktop-webapps\VQEAFEngine`).

## Quy tắc bắt buộc

1. **`.vqg` là định dạng gói ứng dụng duy nhất của QEAF Os.** Mọi mã nguồn
   (`src/*.c`, `src/*.rs`, `design/ui.json`, `assets/`) được biên dịch thành
   tệp `.vqg` qua `python sdk/cli/qeaf.py build <project> --config release`.
   - Đầu ra mặc định: `build/releases/<package-name>.vqg` (và `-<arch>.vqg`
     khi `--target` khác kiến trúc manifest).
   - Cấu trúc: ZIP `ZIP_STORED` đã ký, `manifest.json` (`format="qeapp"`,
     `format_version=2`, `runtime="native"`, `abi_version`, `entry` `.qen`,
     `architecture`, `permissions`, `icon`), `native/<arch>/app.qen`,
     `assets/icon.rgba` (64×64 BGRA = 16384 byte), `SIGNATURE` (HMAC-SHA256
     64 hex), tuỳ chọn `PUBLISHER.SIG` (Ed25519); hoặc hộp VQEAF Container
     Format v1.0 (`VQFA`) mang đuôi `.vqg`.
   - Chi tiết nhị phân: `docs/VQG_FORMAT.md`.
2. **QEAF Os chỉ cài và chạy `.vqg`.** `qeaf-install`, `qeaf-run`,
   `qeaf-verify`, `qeaf-preload`, `nova-package` (`el0` + native Rust),
   `nova-files`, launcher và Files trên QEAF Os đều **từ chối** `.qeapp`,
   `.vqea`, `.vqea-run`, `.vqe` khi cài/chạy ứng dụng (trả
   `ERROR FORMAT_UNSUPPORTED ... .vqg`). Không tạo recipe, lệnh hay tài liệu
   hướng dẫn cài/chạy đuôi cũ trên QEAF Os.
3. **SDK vẫn đọc `.qeapp` để tương thích** và có lệnh chuyển đổi:
   `python sdk/cli/qeaf.py vqg old.qeapp --output out.vqg` (giữ nguyên
   payload và chữ ký). Không coi `.qeapp` là đầu ra phát hành mới.
4. **Quy trình nghiệm thu tối thiểu:**
   ```powershell
   python sdk/cli/qeaf.py build MyApp --config release
   python sdk/cli/qeaf.py validate MyApp/build/releases/my-app.vqg --device violet
   python sdk/cli/qeaf.py inspect  MyApp/build/releases/my-app.vqg
   python sdk/cli/qeaf.py simulate MyApp/build/releases/my-app-x86_64.vqg --device violet --screenshot out.png
   ```
   Trên thiết bị: chép `.vqg` vào `/sdcard/Download` rồi chạm trong Nova Files
   hoặc `qeaf-install <file>.vqg`; app đã cài chạy qua `run.sh` → `qeaf-run`.
5. **Giữ đồng bộ hai kho:** sau khi đổi định dạng/ABI/quy trình, cập nhật
   `VQEAFEngine` (`sdk/`, `docs/VQG_FORMAT.md`, `ai/prompts/`,
   `.agents/skills/qeafengine-agent/`) **và** `D:\os-system\QEAF`
   (`docs/VQG_FORMAT.md`, `docs/qeaf.md`, `README.md`, `.agents/`,
   `.opencode/skills/`) bằng `python tools/sync_vqg_docs.py` trong kho QEAF.
6. Không dùng MRE/VXP/VXPEmu; không gọi `.vxp`, `coremre`, ARM GCC, S30+.
7. Font mặc định là outline/TrueType, không thiết kế với font pixel/bitmap;
   QEAF app chỉ nhận cỡ chữ qua `qeaf_font_scale_percent()` (ABI v8).
8. **Script sản phẩm chỉ build/validate `.vqg`.** Trong VQEAFEngine,
   `product/vqeafengine/prepare_app.py`, `app/qeapp_runner.py`,
   `product/vqeafengine/verify.py`, `build_release*.ps1` và `run_windows.bat`
   chỉ tạo/kiểm `\`.vqg`; không còn `product/vqeafengine/vqea.py`,
   `test_vqea.py` hay target **Build .qeapp**/**Build .vqea**/**Validate .qeapp**.
   Không thêm lại lệnh build `.qeapp`/`.vqea` vào tài liệu, prompt hay skill;
   chỉ nêu gói cũ như đường tương thích của SDK.

## Tiêu chí kiểm chứng

- `qeaf.py validate ... --device violet` trả `VQG/QEAPP package valid` và
  `device: installable on violet`.
- `qeaf-install /path/old.qeapp` trên QEAF Os trả
  `ERROR FORMAT_UNSUPPORTED QEAF Os chỉ cài và chạy tệp .vqg`.
- `qeaf-run /path/old.qeapp` trả `only .vqg packages are supported`.
- `qeaf-install /path/app.vqg` trả `INSTALL-OK <id>` và sinh
  `/opt/apps/<id>/run.sh`, `app.conf`, `.qeaf-install`.
