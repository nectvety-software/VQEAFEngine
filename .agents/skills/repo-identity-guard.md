# Repo identity guard — VQEAFEngine

**VQEAFEngine và VXPEngine là hai dự án khác nhau.** Chỉ dùng chung vỏ UI/installer.

## Luật cứng

1. **Repo này chưa có remote.** `VQEAFEngine` chưa tồn tại trên GitHub. Remote
   `VXPEngine.git` (cấu hình sai còn sót lại) đã bị xoá ngày 05/12/2026 — `git remote -v`
   rỗng là trạng thái **đúng**.
2. **Không thêm lại remote `VXPEngine`.** Đã có sự cố 05/12/2026: push nhầm code
   VQEAFEngine vào repo VXPEngine (commit `6c783a9`, đã revert `main` về `ea19276`).
3. Người dùng nói "push lên github" mà **không nêu repo** → **phải hỏi repo nào**.
   Đây là thao tác ghi công khai, khó hoàn tác.
4. **Không `git add -A` / `git add .`.** `tmp/` (19,4 GB, 447k file) và `reports/`
   không nằm trong `.gitignore`. Stage đúng file `M` của công việc đang làm.
5. Trước khi push, chạy gate — exit 1 = dừng:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File ai/agents/check-repo-identity.ps1
```

## Nhận dạng nhanh

| | VQEAFEngine (đây) | VXPEngine |
|---|---|---|
| Gói | `.qeapp`, `.vqea` | `.vxp` |
| Runtime | QEAF OS / VM VQEAF, ABI v6 | MRE / VXPEmu, `coremre` |
| Toolchain | `qeaf.py`, `qenlink`, Zig | ARM GCC, MediaTek MRE SDK |
| Phiên bản | 1.0.0 | 2.0.0 |

Chi tiết đầy đủ: `ai/agents/README.md`
Sự cố thật + bài học: `ai/agents/INCIDENT-2026-12-05-wrong-remote.md`
