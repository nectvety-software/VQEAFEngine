# Dynamic Components

Thư viện component động của VQEAFEngine: port của
[DynamicComponents-AI2](https://github.com/ysfchn/DynamicComponents-AI2)
(MIT, extension Java cho MIT App Inventor 2) sang mô hình widget `no_std`,
đóng gói chuẩn `.vqe` (`org.vqeafengine.dynamic-components`, `kind: header`,
phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_dynamic_components.h` | C11 header-only | QEAPP native C |
| `src/dynamic_components.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/DYNAMIC_COMPONENTS.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Bản gốc và bản port

Bản gốc tạo Android View bằng reflection trong môi trường App Inventor.
Bản port giữ nguyên mô hình đối tượng và thay phần nền tảng:

| Bản gốc (AI2) | Bản port (QEAF) |
| --- | --- |
| Android View / ViewGroup | widget dữ liệu trong slot cố định |
| Java reflection | bảng metadata tĩnh (`qeaf_dyn_component_meta_t` / `ComponentMeta`) |
| Yail types | `qeaf_dyn_value_t` / `Value` (Text, Colour, Int, Bool) |
| `HashMap<String, Component>` | mảng slot + tìm theo ID |
| UI thread Handler | hàng đợi event do app poll |
| `Create`, `CreateSync`, `CreateEphemeral` | `qeaf_dyn_create`, `qeaf_dyn_create_sync`, `qeaf_dyn_create_ephemeral` |
| `Remove`, `RemoveComponent`, `Move`, `SetOrder`, `GetOrder` | cùng tên trong C, snake_case trong Rust |
| `GetProperty`, `SetProperty`, `SetProperties`, `Invoke` | `qeaf_dyn_get_property`, `qeaf_dyn_set_property`, `qeaf_dyn_invoke` |
| `GetComponentMeta`, `GetPropertyMeta`, `GetFunctionMeta`, `GetEventMeta` | `qeaf_dyn_meta(kind)` + bảng property/function/event |
| `ChangeId`, `ReplaceId`, `GenerateID`, `UsedIDs`, `LastUsedID` | `qeaf_dyn_change_id`, `qeaf_dyn_replace_id`, `qeaf_dyn_generate_id`, `qeaf_dyn_get_id`, `qeaf_dyn_last_used_id` |
| `Schema` (JSON template) | `qeaf_dyn_schema` / `DynamicComponents::schema` |
| `ComponentBuilt`, `SchemaCreated` events | `qeaf_dyn_event_t` / `Event` |

Không map được: Android view thật, reflection lúc chạy, Yail, và việc tạo
component trong `Screen` trực tiếp (bản port dùng cây widget của app).

## Loại component

`Button`, `Label`, `Card`, `Checkbox`, `Slider`, `TextBox`, `Row`, `Column`.

`Row`/`Column` (và `Card`) là arrangement: `Create` nhận parent là arrangement
qua id. Mỗi loại có bảng property/function/event riêng; property được chuẩn
hoá kiểu như bản gốc (`Text`, `#RRGGBB`, int, bool).

## C: `qeaf_dynamic_components.h`

```c
#include "qeaf_dynamic_components.h"

static qeaf_dyn_registry_t dc;

void app_start(void)
{
    qeaf_dyn_init(&dc);
    qeaf_dyn_create(&dc, NULL, "Column", "root");
    qeaf_dyn_create(&dc, "root", "Button", "save");
    qeaf_dyn_set_property(&dc, "save", "Text",
                          &(qeaf_dyn_value_t){ .kind = QEAF_DYN_VALUE_TEXT });
}

void app_touch(int x, int y, int pressed)
{
    /* app tự hit-test widget rồi gọi invoke/set_property */
}

void app_tick(void)
{
    qeaf_dyn_event_t event;
    while(qeaf_dyn_next_event(&dc, &event)) {
        /* event.kind, event.id, event.name */
    }
    qeaf_dyn_layout(&dc);
    qeaf_dyn_draw(&dc, &renderer);   /* renderer do app cung cấp */
}
```

Renderer là vtable do app cài (QEAF canvas, VQGraphies, mock test):

```c
typedef struct {
    void *user;
    void (*rect)(void *user, qeaf_dyn_rect_t rect, int32_t radius, uint16_t colour);
    void (*text)(void *user, int32_t x, int32_t y, const char *text, uint32_t size,
                 int bold, uint16_t fg, uint16_t bg);
    int32_t (*text_width)(void *user, const char *text, uint32_t size);
} qeaf_dyn_renderer_t;
```

## Rust

Chép `src/dynamic_components.rs` vào dự án (`mod dynamic_components;`):

```rust
use dynamic_components::{DynamicComponents, Value, ValueKind};

let mut dc = DynamicComponents::new();
dc.create(None, "Column", "root")?;
dc.create(Some("root"), "Button", "save")?;
dc.set_property("save", "Text", Value::parse(ValueKind::Text, "SAVE")?)?;
while let Some(event) = dc.next_event() { /* ... */ }
dc.layout();
dc.draw(&mut renderer);
```

## Schema template

Cùng định dạng JSON với bản gốc:

```json
{
  "metadata-version": 1,
  "name": "login",
  "keys": ["title"],
  "components": [
    { "id": "root", "type": "Column",
      "components": [
        { "id": "title", "type": "Label", "properties": { "Text": "{title}" } }
      ]
    }
  ]
}
```

`{key}` được thay trong `id`, `type`, tên property và giá trị chuỗi. Bản port
dùng bộ đọc JSON tối giản (object/array/string không escape/số nguyên/bool/
null) để chạy được cả trong module native không libc.

## Ghi chú

- Mọi thứ cố định kích thước (`QEAF_DYN_MAX_COMPONENTS` = 32, `..._MAX_ID`,
  `..._MAX_TEXT`, `..._MAX_OVERRIDES`); không cấp phát bộ nhớ.
- ID sinh tự động dạng `dc-<hex>` tất định thay cho UUID (không có nguồn
  entropy trong runtime hiện tại); app có thể tự đặt ID.
- `ChangeId` giữ đúng hành vi gốc: thay chuỗi con trong mọi ID; `ReplaceId`
  thay đúng ID.
- `CreateEphemeral` dùng một slot tạm duy nhất (không đăng ký ID).
- Số tham số schema: bản gốc nhận YailList có offset `+1`; bản port nhận đúng
  số tham số đã khai báo trong `keys`.

## Kiểm chứng

- C probe (host, `-Wall -Wextra -Werror`) và Rust host test chạy cùng bộ ca:
  create/remove/reuse ID, ID trùng, parent sai, property mặc định/override/
  không hợp lệ, đổi ID, thứ tự sibling, move, invoke (click/toggle/setValue),
  hàng đợi event, schema có tham số + nested + substitution, layout, renderer.
- Kết quả: C **ALL PASS**, Rust **ALL PASS**.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-dynamic-components-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-dynamic-components-0.1.0.vqe
```
