# QEAF JSON

Thư viện JSON header-only (`include/qeaf_json.h`) cho ứng dụng QEAPP native,
đóng gói chuẩn `.vqe` (VQE format 1).

## Đặc điểm

- **Không libc, không malloc**: caller cấp bộ nhớ node (`qeaf_json_doc.nodes` +
  `capacity`); parser không cấp phát.
- **Không float**: số giữ nguyên chuỗi gốc; có `qeaf_json_i32` cho số nguyên
  và `qeaf_json_number_text` để tự phân tích số thực.
- Chuỗi giữ dạng **span** vào văn bản nguồn (không copy khi parse), giải mã
  khi cần bằng `qeaf_json_string`/`qeaf_json_key` (kể cả `\uXXXX`, surrogate
  pair → UTF-8).
- Giới hạn độ sâu lồng nhau `QEAF_JSON_MAX_DEPTH` (32) để chặn đệ quy phá
  stack từ dữ liệu không tin cậy.
- Lỗi trả về vị trí + dòng/cột + thông điệp (`qeaf_json_error`).

## Dùng

```c
#include "qeaf_json.h"

qeaf_json_value nodes[64];
qeaf_json_doc doc = { nodes, 64, 0 };
qeaf_json_error err;
if(qeaf_json_parse(&doc, text, len, &err) != 0) {
    /* err.line, err.column, err.message */
}
int root = qeaf_json_root(&doc);
int name = qeaf_json_object_get(&doc, text, root, "name");
char value[64];
qeaf_json_string(&doc, text, name, value, sizeof(value));
```

Đọc mảng:

```c
int items = qeaf_json_object_get(&doc, text, root, "items");
for(int i = 0; i < qeaf_json_array_size(&doc, items); i++) {
    int item = qeaf_json_array_at(&doc, items, i);
    /* ... */
}
```

Ghi:

```c
char out[128];
qeaf_json_writer w;
qeaf_json_writer_init(&w, out, sizeof(out));
qeaf_json_write_key(&w, "name");
qeaf_json_write_string(&w, "VPN X-95");
qeaf_json_write_int(&w, 3);
if(!qeaf_json_writer_ok(&w)) { /* out quá nhỏ */ }
```

## API

| Nhóm | Hàm |
| --- | --- |
| Parse | `qeaf_json_parse` |
| Đọc | `qeaf_json_root`, `qeaf_json_type_of`, `qeaf_json_child`, `qeaf_json_next`, `qeaf_json_object_get`, `qeaf_json_array_size`, `qeaf_json_array_at`, `qeaf_json_bool`, `qeaf_json_string`, `qeaf_json_key`, `qeaf_json_i32`, `qeaf_json_number_text` |
| Ghi | `qeaf_json_writer_init`, `qeaf_json_write_char`, `qeaf_json_write_raw`, `qeaf_json_write_int`, `qeaf_json_write_escaped`, `qeaf_json_write_string`, `qeaf_json_write_key`, `qeaf_json_writer_ok`, `qeaf_json_writer_length` |

## Đóng gói

`tools/pack.py` dựng `dist/qeafjson-0.1.0.vqe` bằng bộ đóng gói của SDK
(`sdk/tools/vqe.py`): manifest `kind: "header"`, checksum SHA-256 từng entry,
include/, docs/, examples/. Giải nén/tiêu thụ:

```powershell
python tools\pack.py
python $env:VQEAF_SDK_DIR\tools\vqe.py verify dist\qeafjson-0.1.0.vqe
python $env:VQEAF_SDK_DIR\tools\vqe.py extract dist\qeafjson-0.1.0.vqe build\json
```

(`VQEAF_SDK_DIR` là thư mục `sdk` của VQEAFEngine.)
