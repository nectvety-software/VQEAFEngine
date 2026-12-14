# Prompt: dựng lại dự án mẫu Danh sách sản phẩm

Dựng một app QEAPP native **cùng hình dạng** với `examples/productlist-qeapp`:
danh sách sản phẩm có ảnh thu nhỏ sinh bằng mã, nút giỏ hàng có badge đếm được,
chạm để tăng. Prompt này khác `qeaf-app-project-prompt.md`: file kia là hợp đồng
chung cho *mọi* app QEAPP, file này là bản thi công cho *một* màn hình cụ thể,
kèm bố cục đã đo và các lỗi đã biết.

Chỉ đọc `qeaf-app-project-prompt.md` khi cần hợp đồng gói/ABI; phần bố cục,
trạng thái giỏ hàng và kiểm chứng dưới đây đã đủ để làm.

## Đầu ra

```text
design/ui.json          35 thành phần, 1 màn hình "Shop" 360×780
src/ui_design.c/.h      sinh từ design — KHÔNG viết tay
src/main.c              vòng đời + redraw + on_input
manifest.json           format_version 2, abi_version 6, runtime native
assets/icon.rgba        64×64 BGRA, 16384 byte
tests/test_project.py   test tĩnh trên design + mã sinh ra
```

Quyền tối thiểu: `ui.display` và `input.receive`. Không khai `storage.*` nếu
không đọc ghi file; mẫu này không cần.

## Bố cục phải khớp

Đơn vị **logic**, canvas runtime là 360×780 × 2 = **720×1560**. Đừng tự đặt lại
toạ độ — bảng dưới là bố cục đã kiểm bằng test.

| Thành phần | x | y | w | h |
|---|---|---|---|---|
| `ActionBar` (nền `#017AFF`) | 0 | 24 | 360 | 56 |
| `SearchBar` | 16 | 92 | 328 | 38 |
| `SectionHeader` | 20 | 142 | 320 | 20 |
| mỗi dòng: `Card` | 16 | 172 + 108·i | 328 | 96 |
| mỗi dòng: `Image` | 28 | 184 + 108·i | 72 | 72 |
| mỗi dòng: `Label` tiêu đề | 112 | 182 + 108·i | 150 | 24 |
| mỗi dòng: `Label` mô tả | 112 | 206 + 108·i | 150 | 20 |
| mỗi dòng: `Label` giá | 112 | 232 + 108·i | 110 | 24 |
| mỗi dòng: `CartButton` | 256 | 200 + 108·i | 76 | 44 |
| `TabBar` (4 mục) | 0 | 714 | 360 | 62 |
| `HomeIndicator` | 120 | 772 | 120 | 5 |

`i = 0..4`. Năm dòng: đáy dòng cuối là 700, tab bar bắt đầu 714 — **vừa khít**.
Thêm dòng thứ sáu là tràn; đừng "nới" bằng cách giảm pitch, vì 96 + 12 = 108 là
nhịp của mẫu và bị test khoá.

Dựng nhanh: chèn khối `screen-chrome`, rồi `SearchBar`, `SectionHeader`, rồi
`product-list` với `rows=5` tại `y=172`. Khối đã cho đúng toạ độ
`Card`/`Image`/`CartButton` của bảng trên; phần phải tự đặt chỉ là 6 thành phần
khung và đầu trang.

## Bốn luật của trạng thái giỏ hàng

Đây là chỗ dễ sai nhất, và cả bốn đều đã từng sai thật.

1. **Mảng badge có khởi tạo, không zero.** `vqeaf_cart_count[]` do mã sinh ra
   khai báo với giá trị designer đang hiện. `create()` **không được** xoá nó —
   zero-init làm badge hiện trong IDE nhưng mất trên máy.
2. **0 thì không vẽ badge.** Guard `if (count > 0)`. Bão hoà ở 99.
3. **Toạ độ chạm viết tay, và nhân đôi.** ABI không cho app đọc danh sách thành
   phần, nên `g_cart_hit[]` trong `main.c` là bản sao thủ công của 5
   `CartButton`, nhân 2. Sửa `y` trong design thì phải sửa ô tương ứng.
4. **Mỗi tap = một thay đổi + một log.** Không log mỗi khung hình, không tăng
   hai lần cho một tap (chỉ xử lý khi `event->pressed`).

## Vẽ

- Canvas **immediate-mode**: không có gì sống giữa các khung hình, runtime không
  có callback redraw. `on_input` phải tự gọi `redraw()` sau khi đổi trạng thái.
- Chỉ vẽ qua `vqeaf_design_draw(api, 0)`; đừng vẽ lại từng thành phần bằng tay —
  design là nguồn, mã sinh ra là bản dịch.
- Ảnh: hai màu + hoa văn RGB565, `blit_pixels` **từng hàng một**. Không có
  decoder ảnh trong ABI, không mang bitmap trong `.qen`.
- Toán ảnh chỉ số nguyên: không `float`, không `/` (qenlink không link helper
  chia trên arm64). Dùng căn bậc hai bằng dịch bit và trộn màu `t` 0..255.
- Chữ phải **không dấu** (`Cua hang`, `BAN CHAY`, `Gio`): runtime chỉ có mặt chữ
  8×8 ASCII. Tên có dấu để trong `manifest.json`.

## Không được

- Không sửa tay `src/ui_design.c/.h` — lần sau Designer lưu là mất.
- Không dùng `.vxp`, MRE, VXPEmu, `coremre`, ARM GCC.
- Không hardcode màu bằng số Hex rời rạc trong `main.c`; màu nằm ở design.
- Không cấp phát động, không `malloc`, không libc, không syscall.
- Không tuyên bố PASS dựa trên "code trông đúng".
- Không thêm quyền vào manifest để "cho chắc".

## Kiểm chứng bắt buộc

```powershell
python sdk\cli\qeaf.py build examples\<ten-du-an> --config release
python sdk\cli\qeaf.py validate examples\<ten-du-an>\build\releases\<ten>.qeapp
python -m unittest discover -s examples\<ten-du-an>\tests -v
```

PASS khi:

1. `validate` in gói hợp lệ.
2. Test chạy `OK` với **`skipped=0`** — skip nghĩa là chưa kiểm phần cần gói
   đã build, không phải "đã xong".
3. Harness in `HARNESS OK (0 failures)`, và các số đo khớp: **720 lệnh blit**
   cho 5 ảnh (144/ảnh), góc ảnh bị cắt (khác tâm), badge chỉ vẽ khi > 0, tap
   trong ô tăng đúng bộ đếm, tap ngoài không đổi gì.
4. Module export đủ `create/start/pause/resume/stop/destroy`.

Harness là đường kiểm chứng chính vì `qeaf simulate` **không chạy được** với dự
án này (`platform/` rỗng, thiếu `ui_display.h` — lỗi có sẵn của repo). Đừng suy
ra "app hỏng" từ việc simulator từ chối, và đừng bịa khung hình thay thế.

## Báo cáo

Nêu: file đã tạo/sửa, lệnh đã chạy, output thật (số test, `skipped`, số blit,
kết quả harness), kích thước gói, và giới hạn còn lại. Không dán toàn bộ log.

Phải nói rõ nếu còn: danh sách không cuộn được, tổng giỏ hàng chỉ nằm trong log,
ảnh không nạp được từ file.
