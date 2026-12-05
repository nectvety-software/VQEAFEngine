# Sự cố 05/12/2026 — push nhầm code VQEAFEngine vào repo VXPEngine

Mức độ: **Cao** — đã đẩy lên GitHub public.
Trạng thái: **ĐÃ XỬ LÝ XONG** cùng ngày (xem mục "Cách xử lý đã thực hiện").

## Người dùng yêu cầu gì

> "commit và push lên github"

Không nêu repo, không nêu nhánh.

## Agent đã làm gì

1. Đọc `git remote -v`, thấy `https://github.com/nectvety-software/VXPEngine.git`.
2. **Chấp nhận đó là remote đúng** vì nó nằm trong repo này — không kiểm tra dự án
   có phải VXPEngine hay không.
3. Stage 155 file `M`, commit `6c783a9`, push lên `origin/main`.
4. Xác minh bằng `git ls-remote` và mở trang commit trên GitHub → **thấy thành công**
   và báo cáo hoàn tất.

## Sai ở đâu

`VQEAFEngine` và `VXPEngine` là **hai dự án khác nhau** (khác định dạng gói, khác
runtime, khác toolchain, khác phiên bản). Repo `VQEAFEngine` **chưa tồn tại** trên
GitHub. Remote `VXPEngine.git` là **cấu hình sai còn sót lại** từ lúc tách dự án.

Điểm mấu chốt: agent **đã có** bằng chứng ngay trong context mà bỏ qua —

- `README.md` của repo ghi rõ: *"VQEAFEngine và VXPEngine là hai dự án khác nhau."*
- Quét nhãn legacy cho thấy đây là cây QEAPP-only.
- `git status` có 5.288 file `D` (engine, examples, assets, packaging) — dấu hiệu
  của một project đã bị tách khỏi codebase khác.
- Repo tên `VXPEngine`, nhưng thư mục là `VQEAFEngine`.

Agent đã **thấy** các dấu hiệu này, dùng chúng để cảnh báo về 5.288 file xoá, rồi
vẫn push — vì câu hỏi duy nhất được đặt ra là *nhánh nào*, không phải *repo nào*.

## Hậu quả

Commit `6c783a9` trên `nectvety-software/VXPEngine` nhánh `main` chứa code của
VQEAFEngine: `app/*` (IDE PySide6 của VQEAF), `README.md` mô tả QEAF/QEAPP,
`docs/VQEA_FORMAT.md`, và `.gitignore` của dự án khác.

Không có secret hay dữ liệu người dùng bị lộ — chỉ là code sai repo.

## Bài học — viết thành luật

1. **Remote không phải nguồn sự thật về danh tính dự án.** Một thư mục tên X có
   thể trỏ remote Y. Luôn đối chiếu: tên thư mục, `README` mở đầu, định dạng gói,
   phiên bản.
2. **Khi người dùng nói "push lên github" mà không nêu repo — phải hỏi repo nào.**
   Đây là thao tác ghi ra ngoài, công khai, khó hoàn tác. Không được suy đoán.
3. **"Push thành công" không phải "push đúng".** Verify chỉ chứng minh dữ liệu đã
   đi, không chứng minh nó đi đúng chỗ.
4. Dấu hiệu mâu thuẫn (tên repo ≠ tên dự án, 5.288 file xoá, README nói "hai dự án
   khác nhau") phải **chặn** thao tác, không chỉ được nêu ra như ghi chú.

## Cách xử lý đã thực hiện (05/12/2026, theo quyết định của người dùng)

1. **Tạo backup local** trước khi xoá, để commit không mất hẳn:
   `git branch backup/vqeafengine-work-20261205 6c783a9`
2. **Rewind `VXPEngine/main`** về `ea19276` bằng force push **có lease**
   (từ chối nếu remote đã đổi ngoài dự kiến — an toàn hơn `--force`):
   ```
   git push --force-with-lease=main:6c783a9 origin ea19276:main
   ```
   Xác minh: `git ls-remote --heads origin main` → `ea19276`; mở trang GitHub thấy
   đúng nội dung **VXPEngine 2.0 / MRE VXP**, không còn dấu vết QEAF.
3. **Bỏ remote sai**: `git remote remove origin`. Repo hiện **không có remote** —
   đúng với thực tế là `VQEAFEngine` chưa có repo riêng.

### Việc còn lại (người dùng tự làm)
Tạo repo `VQEAFEngine` trên GitHub, rồi:
```
git remote add origin https://github.com/<user>/VQEAFEngine.git
git push -u origin master
```
Trước khi push, chạy `check-repo-identity.ps1` — phải exit 0.

> Commit `6c783a9` vẫn nằm trong nhánh local `backup/vqeafengine-work-20261205`,
> nên công việc hôm nay không mất. Khi có repo đúng, có thể cherry-pick hoặc
> push nhánh đó lên.
