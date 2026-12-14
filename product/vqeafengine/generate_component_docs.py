"""Generate `docs/COMPONENTS.md` from the live component registry.

A hand-written component reference is wrong the moment a default changes, and a
stale reference is worse than none because it gets believed. This script reads
`COMPONENT_TYPES`, `BLOCKS` and the token module and emits the reference, so
the only way for the docs to drift is to skip running it. `ComponentDocTests`
in `test_ui_design.py` fails when the file no longer matches the model.

Usage:
    python product/vqeafengine/generate_component_docs.py           # write
    python product/vqeafengine/generate_component_docs.py --check    # exit 1 on drift
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "app"))

from widgets import ui_design_model as model  # noqa: E402
from widgets import ui_design_tokens as tokens  # noqa: E402

OUT = ROOT / "docs" / "COMPONENTS.md"

# Field groups, so a reader can find "the colour fields" without scanning a
# thirty-row table. Anything unlisted lands in "Khác".
FIELD_GROUPS: tuple[tuple[str, tuple[str, ...]], ...] = (
    ("Hình học", ("x", "y", "w", "h", "radius")),
    ("Màu", ("bg", "fg", "color", "badge_color")),
    ("Chữ", ("text", "subtitle", "font_size", "bold", "align")),
    ("Nội dung", ("badge", "value", "items", "image_src", "image_style", "layout")),
    ("Trạng thái", ("checked", "toggle", "chevron", "divider", "island", "touch",
                    "elevation", "visible", "filled", "size")),
)


def _group_of(field: str) -> str:
    for name, fields in FIELD_GROUPS:
        if field in fields:
            return name
    return "Khác"


def _typed(value: object) -> str:
    if isinstance(value, bool):
        return "bool"
    if isinstance(value, int):
        return "int"
    if isinstance(value, str):
        return "str"
    return type(value).__name__


def _format_default(value: object) -> str:
    if isinstance(value, bool):
        return "`true`" if value else "`false`"
    if value == "":
        return "*(rỗng)*"
    if isinstance(value, str):
        return "`%s`" % value
    return "`%s`" % value


def render() -> str:
    total = len(model.COMPONENT_TYPES)
    blocks = len(model.BLOCKS)
    mobile = model.MOBILE_COMPONENT_TYPES
    out: list[str] = []

    out.append("# Danh mục thành phần\n")
    out.append(
        "Tài liệu tham chiếu cho **%d thành phần** và **%d khối dựng sẵn** của "
        "UI Designer.\n" % (total, blocks))
    out.append(
        "> Tệp này được **sinh tự động** từ `app/widgets/ui_design_model.py` và "
        "`app/widgets/ui_design_tokens.py`. Đừng sửa tay — sửa model rồi chạy:\n>\n"
        "> ```powershell\n"
        "> python product\\vqeafengine\\generate_component_docs.py\n"
        "> ```\n>\n"
        "> `ComponentDocTests` trong `product/vqeafengine/test_ui_design.py` sẽ "
        "báo lỗi nếu tệp lệch với model.\n")

    out.append("## Toạ độ\n")
    out.append(
        "Mọi số đo tính bằng **pixel logic trên màn hình thiết kế** (mặc định "
        "360×780). Canvas runtime QEAPP luôn là %d×%d; model dùng **một hệ số "
        "thu phóng chung** `min(%d/width, %d/height)` rồi căn giữa, nên hình "
        "tròn và bo góc không méo khi đổi tỉ lệ.\n"
        % (model.TARGET_WIDTH, model.TARGET_HEIGHT,
           model.TARGET_WIDTH, model.TARGET_HEIGHT))
    out.append(
        "Vì vậy `SPACE_LG = %d` nghĩa là **%d px thật** trên canvas 720.\n"
        % (tokens.SPACE_LG, tokens.SPACE_LG * 2))

    out.append("## Hai nhóm thành phần\n")
    out.append("| Nhóm | Số lượng | Thành phần |\n| --- | --- | --- |")
    basic = [k for k in model.COMPONENT_TYPES if k not in mobile]
    out.append("| DI ĐỘNG | %d | %s |" % (len(mobile), ", ".join("`%s`" % k for k in mobile)))
    out.append("| CƠ BẢN | %d | %s |" % (len(basic), ", ".join("`%s`" % k for k in basic)))
    out.append("")

    out.append("## Thang token\n")
    out.append("| Nhóm | Giá trị |\n| --- | --- |")
    out.append("| Khoảng cách | %s |" % ", ".join(str(v) for v in tokens.SPACING_SCALE))
    out.append("| Bo góc | %s |" % ", ".join(str(v) for v in tokens.RADIUS_SCALE))
    out.append("| Cỡ chữ | %s |" % ", ".join(str(v) for v in tokens.TYPE_SCALE))
    out.append("| Nút (cao) | %s |" % ", ".join(
        "%s=%d" % (k, tokens.BUTTON_SIZES[k]["h"]) for k in tokens.BUTTON_SIZE_ORDER))
    out.append("| Action Bar | vẽ %d, nội dung %d, icon %d |" % (
        tokens.ACTION_BAR_HEIGHT, tokens.ACTION_BAR_CONTENT_HEIGHT, tokens.ACTION_BAR_ICON))
    out.append("| Vùng chạm tối thiểu | %d |" % tokens.TOUCH_MIN)
    out.append("")
    out.append(
        "`ACTION_BAR_HEIGHT` và `ACTION_BAR_TOUCH_HEIGHT` là **hai số khác nhau** "
        "một cách có chủ ý: dải vẽ 56 px chứa hàng nội dung 48 px, và vùng chạm "
        "được tách khỏi chiều cao vẽ. Gộp chúng làm một là nguyên nhân khiến "
        "thanh trông \"chết\" ở hai đầu.\n")

    out.append("## Thành phần\n")
    out.append("Bảng dưới liệt kê **mọi trường** của từng thành phần, kèm giá trị "
               "mặc định lấy trực tiếp từ registry.\n")
    for kind, spec in model.COMPONENT_TYPES.items():
        defaults = spec["defaults"]
        group = "DI ĐỘNG" if kind in mobile else "CƠ BẢN"
        out.append("### `%s`\n" % kind)
        out.append("- **Tên hiển thị:** %s" % spec.get("label", kind))
        out.append("- **Nhóm:** %s" % group)
        out.append("- **Biểu tượng:** `%s`" % spec.get("icon", ""))
        out.append("- **Số trường:** %d\n" % len(defaults))
        out.append("| Trường | Kiểu | Mặc định | Nhóm |\n| --- | --- | --- | --- |")
        for field in sorted(defaults, key=lambda f: (_group_of(f), f)):
            value = defaults[field]
            out.append("| `%s` | %s | %s | %s |"
                       % (field, _typed(value), _format_default(value), _group_of(field)))
        out.append("")

    out.append("## Thư viện khối dựng sẵn\n")
    out.append(
        "Khối là **công thức**, không phải một loại thành phần mới: chèn xong nó "
        "thành các thành phần thường, chọn/sửa/xoá từng cái được, và `Ctrl+Z` "
        "hoàn tác cả khối trong một bước. Chèn bằng mục **THƯ VIỆN KHỐI** ở cột "
        "trái của Designer (nháy đúp hoặc nút *Chèn khối vào màn hình*).\n")
    out.append("| Khối | Nhóm | Số thành phần | Mô tả |\n| --- | --- | --- | --- |")
    for block_id in model.block_order():
        spec = model.BLOCKS[block_id]
        count = len(model.build_block(block_id))
        out.append("| `%s` — %s | %s | %d | %s |"
                   % (block_id, spec["label"], spec["category"], count, spec["summary"]))
    out.append("")
    out.append("### Tham số từng khối\n")
    for block_id in model.block_order():
        spec = model.BLOCKS[block_id]
        params = spec.get("params", {})
        pairs = ", ".join("`%s=%s`" % (k, v) for k, v in params.items()) or "—"
        out.append("- **`%s`**: %s" % (block_id, pairs))
    out.append("")
    out.append(
        "Gọi bằng mã: `insert_block(screen, \"settings-list\", (0, 0), rows=4)` — "
        "tên thành phần được làm duy nhất và toạ độ được kẹp vào màn hình.\n")

    out.append("## Mã C sinh ra\n")
    out.append(
        "Designer không vẽ bằng widget tree. `generate_c()` phát ra C thuần trên "
        "`qeaf_app_api_v6`, chỉ dùng `draw_round_rect`, `draw_text_ex`, "
        "`blit_pixels` và `measure_text`. Với mỗi thành phần:\n")
    out.append("| Thành phần | Hàm vẽ |\n| --- | --- |")
    mapping = (
        ("Card", "`draw_round_rect` + đổ bóng theo `elevation`"),
        ("Image", "`ui_image()` — blit **từng hàng** để có bo góc thật"),
        ("CartButton", "pill + glyph giỏ + badge có guard `count > 0`"),
        ("ActionBar", "dải 56 px + hàng nội dung 48 px"),
        ("Label / SectionHeader", "`draw_text_ex` với màu fg/bg tường minh"),
        ("TabBar", "pill nền + chỉ báo tab đang chọn"),
        ("HomeIndicator", "`draw_round_rect` bo pill"),
    )
    for kind, how in mapping:
        out.append("| `%s` | %s |" % (kind, how))
    out.append("")
    out.append(
        "Ảnh thu nhỏ chỉ dùng **số nguyên**: `ui_isqrt` là căn bậc hai bằng dịch "
        "bit, `ui_mix565` trộn RGB565 với `t` 0..255. Không có `float`, không có "
        "phép chia — `qenlink` không link helper chia trên cổng arm64.\n")
    out.append(
        "`CartButton` lấy số lượng từ mảng `vqeaf_cart_count[]` của module, "
        "**khởi tạo đúng bằng giá trị trong thiết kế**. Để mảng khởi tạo 0 sẽ làm "
        "badge hiện trong IDE nhưng biến mất trên máy.\n")

    return "\n".join(out) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true",
                        help="exit 1 if docs/COMPONENTS.md differs from the model")
    args = parser.parse_args()

    text = render()
    if args.check:
        existing = OUT.read_text(encoding="utf-8") if OUT.is_file() else ""
        if existing != text:
            print("DRIFT: docs/COMPONENTS.md does not match the model", file=sys.stderr)
            return 1
        print("OK: docs/COMPONENTS.md is current")
        return 0

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(text, encoding="utf-8", newline="\n")
    print("wrote %s (%d bytes, %d components, %d blocks)"
          % (OUT, len(text.encode("utf-8")), len(model.COMPONENT_TYPES), len(model.BLOCKS)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
