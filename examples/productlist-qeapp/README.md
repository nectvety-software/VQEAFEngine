# Danh sách sản phẩm — QEAPP mẫu

Ứng dụng mẫu cho danh sách sản phẩm: mỗi dòng có **ảnh thu nhỏ**, **tiêu đề**,
**mô tả**, **giá**, và **nút giỏ hàng** kèm số lượng.

Đây là dự án tham chiếu cho **toàn bộ đường đi** của một app QEAPP: thiết kế
kéo-thả → sinh C → biên dịch freestanding → link `.qen` → đóng gói `.qeapp` →
chạy thật. Nếu bạn muốn biết "một app QEAPP trông như thế nào khi đã xong", đọc
file này; muốn biết từng thành phần có những trường gì, đọc
[`docs/COMPONENTS.md`](../../docs/COMPONENTS.md).

Nó cũng là nơi hai thành phần sau được thêm vào UI Designer để làm mẫu này:

| Thành phần | Điều đáng chú ý |
| --- | --- |
| `Image` | Không có bộ giải mã ảnh trong ABI, nên ảnh được **sinh ra** bằng RGB565 rồi `blit_pixels`. Bốn kiểu: chuyển sắc ngang/dọc, sọc chéo, chấm lưới. |
| `CartButton` | Badge đếm lấy từ **mảng trạng thái của module**, không từ file thiết kế, nên chạm vào là số tăng. |

## Chạy thử

```powershell
python sdk\cli\qeaf.py build examples\productlist-qeapp --config release
python sdk\cli\qeaf.py validate examples\productlist-qeapp\build\releases\productlist-qeapp.qeapp
python -m unittest discover -s examples\productlist-qeapp\tests -v
```

Mở `design/ui.json` trong UI Designer để sửa kéo-thả; `src/ui_design.c` và
`src/ui_design.h` được sinh lại từ đó, **đừng sửa tay**.

## Bản đồ dự án

Sáu file, mỗi file một vai trò. Biết file nào sở hữu cái gì là điều kiện để
không sửa nhầm chỗ.

| File | Vai trò | Ai ghi |
| --- | --- | --- |
| `design/ui.json` | Nguồn duy nhất của bố cục: 36 thành phần, màn hình `Shop` 360×780. | Designer (kéo-thả), hoặc sửa tay — cả hai đều hợp lệ. |
| `src/ui_design.c/.h` | Hai file **sinh ra** từ `design/ui.json`: hàm vẽ, mảng badge, hằng số. | Designer, qua nút *Lưu & sinh C*. Không sửa tay. |
| `src/main.c` | Vòng đời app + hai thứ design không diễn đạt được: **vẽ lại** và **xử lý chạm**. | Người viết app. |
| `manifest.json` | Hợp đồng với hệ điều hành: `abi_version 6`, entry, icon, **quyền**. | Người viết app. |
| `project.qeapp.json` | Metadata của IDE (tên dự án, `app_id`, template). | IDE. |
| `tests/` + `native/` | Kiểm chứng: test tĩnh trên design, test trên mã sinh ra, và harness chạy mã thật. | Người viết app. |

Quy tắc bất di bất dịch: **`design/ui.json` là nguồn, `src/ui_design.c` là bản
dịch.** Sửa `ui_design.c` rồi lần sau mở Designer bấm lưu là mất. Muốn đổi bố
cục thì đổi `ui.json` (kéo-thả hoặc sửa JSON) rồi sinh lại.

### `design/ui.json` — 36 thành phần

Một màn hình `Shop`, 360×780 logic (canvas runtime gấp đôi: 720×1560). Phân bố:

| Nhóm | Thành phần | Số |
| --- | --- | --- |
| Khung | `ActionBar`, `TabBar`, `HomeIndicator` | 3 |
| Đầu trang | `SearchBar`, `SectionHeader` | 2 |
| Năm dòng sản phẩm | `Card` + `Image` + 3 `Label` + `CartButton` | 30 |

Mỗi dòng cao **96** và cách nhau **108**, chiếm `x` 16…344 (card rộng 328, lề
16 hai bên). Ảnh 72×72 đặt tại `x=28`, tức lề trong 12. Ba nhãn bắt đầu
`x=112`.

Toàn bộ 5 dòng đó **đúng bằng** khối dựng sẵn `product-list` với `rows=5` —
cùng toạ độ, cùng kích thước. Đây không phải trùng hợp mà là ràng buộc có test:
`test_product_list_block_reproduces_the_sample_grid` so khối với chính file
`design/ui.json` này. Nhờ vậy, ai chèn khối `product-list` vào dự án mới sẽ
nhận đúng bố cục mẫu thay vì một bố cục "gần giống".

Muốn dựng lại màn hình này từ đầu: chèn khối `screen-chrome`, rồi
`SearchBar` + `SectionHeader`, rồi `product-list` với `rows=5` đặt tại
`y=172`. Sáu thành phần khung và đầu trang là phần duy nhất phải tự đặt.

## Dữ liệu chảy thế nào

Không có framework, không có binding: chỉ một lời gọi hàm từ trên xuống.

```text
create(api)   →  giữ con trỏ bảng API, KHÔNG đụng vào badge
start(api)    →  redraw()  →  vqeaf_design_draw(api, 0)  →  36 thành phần
chạm          →  on_input()  →  tìm ô trong g_cart_hit[]  →  ++vqeaf_cart_count[i]
                              →  refresh_total()  →  redraw()
```

Hai điểm cần nhớ:

- **Canvas là immediate-mode.** Không có gì tồn tại giữa các khung hình và
  runtime không có callback vẽ lại. Vì thế `on_input` phải tự gọi `redraw()` sau
  khi đổi trạng thái; quên là badge tăng trong bộ nhớ mà màn hình không đổi.
- **`create` cố ý không xoá badge** (`g_app.total = 0` nhưng không đụng
  `vqeaf_cart_count[]`). Mảng đó đã được mã sinh ra khởi tạo bằng giá trị
  designer đang hiện; xoá ở đây chính là lỗi làm mọi badge biến mất trên máy.

## Ảnh thu nhỏ được vẽ thế nào

`.qen` không mang bitmap và ABI không có hàm giải mã, nên ảnh là **hai màu cộng
một hoa văn**. Mỗi hàng được blit riêng (`w=1` hàng, `stride=720`) thay vì blit
cả khối, vì đó là cách duy nhất để có góc bo thật: `blit_pixels` cắt theo canvas
chứ không theo đường bo.

Toán trong `ui_image` chỉ dùng số nguyên — `ui_isqrt` là căn bậc hai bằng dịch
bit, `ui_mix565` trộn màu với `t` 0..255. Không có `float`, không có `/`, vì
`qenlink` không link helper chia trên cổng arm64.

Ảnh 72×72 logic → 144×144 trên canvas 2×, nên mỗi ảnh tốn 144 lệnh blit. Năm
ảnh là 720 lệnh. Con số 720 này được harness đếm và assert, không phải ước lượng.

## Giỏ hàng

`vqeaf_cart_count[]` được sinh ra với **giá trị khởi tạo đúng bằng số mà
designer đang hiện**. Nếu để mảng khởi tạo 0, badge sẽ hiện trong IDE nhưng
biến mất trên máy — đó là lỗi đã gặp và đã sửa.

Số 0 **không** vẽ badge (guard `if(vqeaf_cart_count[n] > 0)`), vì "0 món" không
nên hiện. Số bão hoà ở 99 để không tràn bộ đệm hai chữ số.

Vị trí chạm nằm trong `g_cart_hit[]` ở `src/main.c` — ABI không cho app đọc
danh sách thành phần, nên toạ độ phải viết tay. Đây là **cặp dữ liệu dễ lệch
nhất trong dự án**: `g_cart_hit[]` là bản sao thủ công của 5 `CartButton` trong
`design/ui.json`, gấp đôi tỉ lệ (×2). Nếu sửa `y` của một dòng trong
`design/ui.json`, phải sửa ô tương ứng ở đó. Sửa `x`/`w` cũng vậy.

Ví dụ dòng đầu: `CartButton1` trong design là `x=256, y=200, w=76, h=44`, nên ô
tương ứng trong `main.c` là `{512, 400, 152, 88}` — nhân đôi cả bốn số.

## Kiểm chứng

Ba lớp, cố ý không thay thế nhau: mỗi lớp bắt được loại lỗi mà lớp kia mù.

**1. Test tĩnh trên design** — `tests/test_project.py` (15 test) khoá: đủ 4
phần mỗi dòng, không chồng lấn, mỗi thẻ có đúng một nút giỏ, dùng đủ 4 kiểu
ảnh, seed badge khớp thiết kế, badge có guard, và **linker resolve được global
trong `.bss`**. Ba test cuối cần gói đã build nên **skip** nếu bạn chưa chạy
lệnh build ở trên — `OK (skipped=3)` là bình thường, `skipped=0` mới là đã kiểm
đủ.

Test cuối cùng trong nhóm là hồi quy cho một lỗi thật: `qenlink` bỏ qua symbol
trong `.bss` trước khi đăng ký global, nên một mảng khởi tạo 0 dùng chéo file
báo "undefined symbol" dù đã định nghĩa. Đã sửa trong
`sdk/compiler/qenlink.py`.

**2. Harness chạy mã thật** — `native/host_harness.c` cấp một bảng API giả lập
có ghi lại lời gọi, rồi gọi đúng `create/start/on_input` của app. Nó đo được
những thứ test tĩnh không thể: đúng 720 lệnh blit, góc ảnh bị cắt, badge chỉ vẽ
khi > 0, chạm trong ô tăng đúng bộ đếm, chạm ngoài không đổi gì.

```powershell
zig cc -I framework/application_api -I examples/productlist-qeapp/src `
  examples/productlist-qeapp/native/host_harness.c `
  examples/productlist-qeapp/src/ui_design.c `
  examples/productlist-qeapp/src/main.c -o harness.exe
./harness.exe
```

PASS khi in `HARNESS OK (0 failures)`.

**3. Gói thật** — `validate` trên `.qeapp` đã build, và `test_project.py` kiểm
tra module export đủ `create/start/pause/resume/stop/destroy`.

Vì sao cần harness: `qeaf simulate` **không chạy được** với dự án này —
`platform/` rỗng (thiếu `ui_display.h`), một lỗi có sẵn của repo. Nên đường
kiểm chứng là gói + harness, không phải khung hình thật. Đừng suy ra "app
không chạy" từ việc simulator từ chối.

## Giới hạn

- **Chữ trên màn hình là ASCII.** Runtime dùng mặt chữ 8×8 ASCII, nên tên sản
  phẩm trong app viết không dấu (`Tai nghe Bluetooth`); tên có dấu nằm ở
  `manifest.json`. Đây là lý do `design/ui.json` ghi `Cua hang`, `BAN CHAY`,
  `Gio` chứ không phải "Cửa hàng", "BÁN CHẠY", "Giỏ".
- **Chưa chạy được trong máy ảo.** `qeaf simulate` cần `platform/` (LVGL, violet)
  mà repo này không có, nên đường kiểm chứng là gói + harness chứ không phải
  khung hình thật.
- **Không hỗ trợ ảnh từ file.** `image_src` vẫn chỉ là gợi ý phía designer; muốn
  nạp `.rgba` thật thì phải đi qua `read_file` + `blit_pixels`, chưa làm.
- **Danh sách không cuộn.** Năm dòng vừa màn hình nên không cần; thêm dòng thứ
  sáu sẽ tràn xuống dưới tab bar. Muốn cuộn thì phải tự quản `offset` trong
  `main.c` và vẽ lại theo offset — design không diễn đạt được cuộn.
- **Tổng giỏ hàng chỉ nằm trong log.** `refresh_total()` tính tổng nhưng mẫu
  không có thanh tổng kết, nên con số chỉ đọc được qua `log_utf8`.
