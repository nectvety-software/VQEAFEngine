"""Offline documentation for the current VQEAFEngine QEAPP toolchain."""
from __future__ import annotations

from dataclasses import dataclass
from html import escape

from project_store import ENGINE_VERSION


@dataclass(frozen=True, slots=True)
class DocumentationTopic:
    key: str
    title: str
    icon_name: str
    category: str
    summary: str
    keywords: tuple[str, ...]
    html: str


def _code(value: str, language: str = "text") -> str:
    return f'<div class="code-head">{escape(language)}</div><pre><code>{escape(value.strip())}</code></pre>'


def _topic(key: str, title: str, icon: str, category: str, summary: str,
           keywords: tuple[str, ...], body: str) -> DocumentationTopic:
    return DocumentationTopic(key, title, icon, category, summary, keywords, f"""
    <section><div class="eyebrow">{escape(category)}</div><h1>{escape(title)}</h1>
    <p class="lead">{escape(summary)}</p>{body}</section>""")


def build_topics() -> list[DocumentationTopic]:
    return [
        _topic("overview", "Tổng quan VQEAFEngine", "fa5s.compass", "Bắt đầu",
               "IDE và SDK cho ứng dụng QEAPP native (ABI v6) trên QEAF OS và Máy ảo VQEAF.",
               ("overview", "qeapp", "qeaf", "qen", "vqea", "máy ảo"),
               f"""<div class="callout">VQEAFEngine {ENGINE_VERSION}</div>
               <ul><li>Dự án QEAPP native: <code>manifest.json</code> format 2,
               module <code>.qen</code> cho <code>x86_64</code> hoặc <code>arm64</code>.</li>
               <li>Gói cài đặt có chữ ký: <code>.qeapp</code>.</li>
               <li>Gói phân phối nâng cao: <code>.vqea</code> bọc một <code>.qeapp</code>.</li>
               <li>Runtime duy nhất: Máy ảo VQEAF (<code>qeaf-sim</code>) và QEAF OS.</li></ul>"""),
        _topic("setup", "Cài đặt và kiểm tra", "fa5s.tools", "SDK",
               "Chạy IDE từ mã nguồn, kiểm tra SDK và bộ kiểm thử.",
               ("setup", "run_windows", "sdk", "qeaf.py", "python", "pyside6"),
               _code("run_windows.bat\n"
                     "& \".venv\\Scripts\\python.exe\" app\\main.py", "bat") +
               "<p>IDE tìm SDK theo thứ tự: biến <code>VQEAF_SDK</code>, "
               "<code>sdk/cli/qeaf.py</code> trong cây dự án, trong cây engine, rồi "
               "<code>D:\\QEAFIVELS-Os\\sdk\\cli\\qeaf.py</code>; bản cài dùng "
               "<code>C:\\Program Files\\VQEAFEngine\\sdk\\cli\\qeaf.py</code>.</p>"
               "<p>Kiểm thử nhanh:</p>" +
               _code("& \".venv\\Scripts\\python.exe\" -m unittest -v product\\vqeafengine\\test_vqea.py\n"
                     "& \".venv\\Scripts\\python.exe\" product\\vqeafengine\\prepare_app.py", "powershell")),
        _topic("build", "Build và chạy QEAPP", "fa5s.hammer", "Build",
               "Build `.qeapp`, chạy Máy ảo VQEAF, đóng gói `.vqea` và kiểm tra gói.",
               ("build", "qeapp", "run", "validate", "vqea", "clean"),
               """<ul><li><b>Build .qeapp</b> — biên dịch <code>src</code> và đóng gói bản release.</li>
               <li><b>Run Máy ảo VQEAF</b> — build release rồi mở simulator trong khung thiết bị.</li>
               <li><b>Build .vqea</b> — build <code>.qeapp</code> rồi bọc thành gói nâng cao.</li>
               <li><b>Validate .qeapp</b> — kiểm tra manifest, module và chữ ký.</li>
               <li><b>Clean</b> — xoá <code>build/releases</code> và <code>build/debug</code>.</li></ul>""" +
               _code("python sdk\\cli\\qeaf.py build \"D:\\Projects\\Demo\" --config release\n"
                     "python sdk\\cli\\qeaf.py simulate Demo\\build\\releases\\demo.qeapp --device violet --ui\n"
                     "python product\\vqeafengine\\vqea.py build \"D:\\Projects\\Demo\" --config release", "powershell")),
        _topic("designer", "Thiết kế giao diện", "fa5s.object-group", "Công cụ",
               "Tab Thiết kế UI kéo-thả, sinh `design/ui.json` và `src/ui_design.c/h`; Run hiển thị đúng thiết kế này.",
               ("designer", "ui", "thiết kế", "layout", "tỉ lệ", "720x1560", "run", "máy ảo"),
               """<ul><li>Mở bằng <code>Ctrl+Shift+D</code>; canvas runtime luôn là 720×1560 và
               được thu phóng đồng nhất nên không méo khi đổi tỉ lệ.</li>
               <li>Tự lưu sau 600 ms vào <code>design/ui.json</code>; nút <b>Lưu &amp; sinh C</b>
               ghi thêm <code>src/ui_design.c/h</code>.</li>
               <li>Khung <b>Xem trực tiếp</b> và cửa sổ runtime cập nhật ngay khi kéo thành phần.</li>
               <li>Nếu Máy ảo VQEAF đang chạy đúng dự án, IDE dừng máy ảo, build lại và mở lại
               sau 250 ms kể từ lần tự lưu.</li></ul>""" +
               _code('#include "ui_design.h"\n\nvqeaf_design_draw(api, 0);', "c") +
               "<h3>Run trong máy ảo = đúng thiết kế này</h3>"
               "<p>Thiết kế chỉ có giá trị khi đã thành code: khung máy ảo phải vẽ đúng thứ "
               "<code>src/ui_design.c</code> mô tả, không phải một màn hình mẫu viết tay. "
               "<code>template_qeapp_native/src/main.c</code> chỉ gọi "
               "<code>vqeaf_design_draw(api, screen)</code> — mặc định screen 0 — nên sửa "
               "<code>design/ui.json</code> rồi build lại là khung đổi theo.</p>"
               "<ul><li><code>vqeaf_design_screen_count()</code> bằng 0 → app ghi log "
               "<code>No screen in design/ui.json</code> thay vì vẽ nội dung giả.</li>"
               "<li>Chạm nửa dưới canvas (y ≥ 1040) để sang screen kế/trước; "
               "<code>manifest.json</code> phải khai báo <code>input.receive</code>, thiếu thì "
               "engine không gọi <code>on_input</code>.</li></ul>" +
               "<h3>Ba chi tiết dễ làm khung bị lệch</h3>"
               "<ul><li><b>Font:</b> designer dùng <code>setPixelSize</code> (em), engine dùng "
               "<code>PxScale</code> (line height ≈ 1.25 em). <code>qeaf-core</code> quy đổi "
               "bằng <code>height_unscaled / units_per_em</code>; thiếu bước này chữ nhỏ hơn ~20%.</li>"
               "<li><b>Căn dọc:</b> căn theo <code>measure_text().height</code> của dòng, không "
               "theo cỡ chữ danh nghĩa.</li>"
               "<li><b>Padding:</b> designer pad 8 đơn vị <i>logic</i> (360), phải nhân scale "
               "thành 16 px thiết bị (720).</li></ul>"
               "<p>Bảng con trỏ tĩnh (<code>names[]</code>) nằm trong <code>.rodata</code>; "
               "<code>qenlink</code> phải giải relocation PC-relative trong không gian ảnh, "
               "nếu không địa chỉ bị lệch đúng <code>len(.text)</code> và app crash khi đổi screen. "
               "<code>product/vqeafengine/patch_sdk_qenlink.py</code> vá bản SDK đã stage.</p>"),
        _topic("vm", "Máy ảo VQEAF", "fa5s.mobile-alt", "Runtime",
               "Khung Redmi Note 7 Pro (violet) 720×1560 nhúng framebuffer `qeaf-sim`.",
               ("máy ảo", "vm", "qeaf-sim", "violet", "chạm", "chụp màn hình"),
               """<ul><li>Profile <code>violet</code>, canvas 720×1560, cửa sổ không bezel;
               thanh công cụ bên phải để chạy/dừng, nạp <code>.qeapp</code> khác, chụp màn hình,
               quay video 10 FPS và toàn màn hình.</li>
               <li>Chạm/kéo trên khung được gửi thành chuột trái cho simulator.</li>
               <li>Trước khi framebuffer sẵn sàng, khung hiển thị shell QEAF OS
               (boot → khoá → home/apps/control/settings) và chạy được các <code>.qeapp</code> mẫu.</li>
               <li>Ảnh và video lưu ở <code>Pictures\\Máy ảo VQEAF</code>; quay video cần ffmpeg.</li></ul>"""),
        _topic("vqea", "Gói nâng cao .vqea", "fa5s.file-archive", "Phân phối",
               "Container ZIP có manifest và chữ ký HMAC-SHA256, bọc `.qeapp` và tài nguyên.",
               ("vqea", "gói", "manifest", "chữ ký", "font", "advanced"),
               _code("python product\\vqeafengine\\vqea.py build \"D:\\Projects\\Demo\" --config release\n"
                     "python product\\vqeafengine\\vqea.py validate Demo\\build\\releases\\demo.vqea\n"
                     "python product\\vqeafengine\\vqea.py extract Demo\\build\\releases\\demo.vqea --output D:\\Temp\\demo-vqea",
                     "powershell") +
               """<p>Giới hạn: 16 MiB cho gói và cho dữ liệu sau giải nén, 96 entry.
               <code>validate</code> kiểm tra ZIP, manifest, SHA-256 của payload/font và chữ ký.
               QEAF OS vẫn cài payload <code>.qeapp</code>; dùng <code>extract</code> khi cần.</p>"""),
    ]


DOCUMENT_STYLE = """
body{background:#121722;color:#cbd5e1;font-family:'Segoe UI',sans-serif;font-size:14px;margin:0;padding:12px 26px 40px}h1{color:#f3f6fb;font-size:28px}p,li{line-height:1.55}code{color:#c6ddff;font-family:Consolas,monospace}pre{background:#0d131d;border:1px solid #29364a;border-radius:0 0 8px 8px;padding:13px;white-space:pre-wrap}.code-head{background:#192334;border:1px solid #29364a;padding:6px 10px}.eyebrow{color:#6f9fe9;font-size:11px;font-weight:700;text-transform:uppercase}.lead{color:#91a0b6;font-size:16px}.callout{background:#162941;border:1px solid #28588e;border-radius:8px;padding:12px}.warning{background:#302619;border:1px solid #66502a;border-radius:8px;padding:12px;color:#f2d49a}
"""


def render_topic_page(topic: DocumentationTopic) -> str:
    return f"<html><head><style>{DOCUMENT_STYLE}</style></head><body>{topic.html}</body></html>"


def export_markdown() -> str:
    lines = [f"# VQEAFEngine {ENGINE_VERSION}", ""]
    for index, topic in enumerate(build_topics(), 1):
        lines.extend((f"## {index}. {topic.title}", "", topic.summary, ""))
    lines.extend(("## Lệnh nhanh", "", "```bat", "run_windows.bat",
                  "python sdk\\cli\\qeaf.py build <project> --config release",
                  "python product\\vqeafengine\\vqea.py build <project> --config release", "```", ""))
    return "\n".join(lines)
