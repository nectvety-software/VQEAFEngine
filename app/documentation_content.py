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
               ("overview", "qeapp", "qeaf", "qen", "vqg", "máy ảo"),
               f"""<div class="callout">VQEAFEngine {ENGINE_VERSION}</div>
               <ul><li>Dự án QEAPP native: <code>manifest.json</code> format 2,
               module <code>.qen</code> cho <code>x86_64</code> hoặc <code>arm64</code>.</li>
               <li>Gói cài đặt có chữ ký cho QEAF OS: <code>.vqg</code> — định dạng gói duy nhất (ZIP manifest, module, icon, HMAC, chữ ký publisher Ed25519).</li>
               <li>Runtime duy nhất: Máy ảo VQEAF (<code>qeaf-sim</code>) và QEAF OS.</li></ul>"""),
        _topic("setup", "Cài đặt và kiểm tra", "fa5s.tools", "SDK",
               "Chạy IDE từ mã nguồn, kiểm tra SDK và bộ kiểm thử.",
               ("setup", "run_windows", "sdk", "qeaf.py", "python", "pyside6"),
               _code("run_windows.bat\n"
                     "& \".venv\\Scripts\\python.exe\" app\\main.py", "bat") +
               "<p>IDE tìm SDK theo thứ tự: biến <code>VQEAF_SDK</code>, "
               "<code>sdk/cli/qeaf.py</code> trong cây dự án, rồi "
               "<code>sdk/cli/qeaf.py</code> của chính kho mã này; bản cài dùng "
               "<code>C:\\Program Files\\VQEAFEngine\\sdk\\cli\\qeaf.py</code>.</p>"
               "<p>Trình biên dịch C (<code>zig.exe</code>) không nằm trong kho mã. "
               "Nạp một lần bằng <code>qeaf.py toolchain install</code>.</p>"
               "<p>Kiểm thử nhanh:</p>" +
               _code("& \".venv\\Scripts\\python.exe\" -m unittest -v product\\vqeafengine\\test_sdk.py\n"
                     "& \".venv\\Scripts\\python.exe\" -m unittest -v product\\vqeafengine\\test_vqea.py\n"
                     "& \".venv\\Scripts\\python.exe\" product\\vqeafengine\\prepare_app.py", "powershell")),
        _topic("build", "Build và chạy QEAPP", "fa5s.hammer", "Build",
               "Build `.vqg` cài được trên QEAF OS, chạy Máy ảo VQEAF và kiểm tra gói.",
               ("build", "vqg", "qeapp", "run", "validate", "clean"),
               """<ul><li><b>Build .vqg</b> — biên dịch <code>src</code> và đóng gói bản release arm64 thành <code>build/releases/&lt;tên&gt;.vqg</code>.</li>
               <li><b>Run Máy ảo VQEAF</b> — build bản x86_64 rồi mở simulator trong khung thiết bị.</li>
               <li><b>Validate .vqg</b> — kiểm tra manifest, module, chữ ký và điều kiện cài trên thiết bị violet.</li>
               <li><b>Build .vqg (bảo mật)</b> — mã hóa code/rodata/data trong <code>.qen</code> (ChaCha20, tự giải mã trong RAM lúc chạy) để chống dịch ngược; OS cài và chạy bình thường không cần nạp lại OS.</li>
               <li><b>Clean</b> — xoá <code>build/releases</code> và <code>build/debug</code>.</li></ul>""" +
               _code("python sdk\\cli\\qeaf.py create Demo --native --id org.example.demo\n"
                     "python sdk\\cli\\qeaf.py build Demo --config release\n"
                     "python sdk\\cli\\qeaf.py validate Demo\\build\\releases\\demo.vqg --device violet\n"
                     "python sdk\\cli\\qeaf.py simulate Demo\\build\\releases\\demo-x86_64.vqg --device violet --ui", "powershell")),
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
        _topic("components", "Thành phần và thư viện khối", "fa5s.th-large", "Công cụ",
               "20 thành phần, 7 khối dựng sẵn và thang token dùng chung cho designer, generator và canvas.",
               ("thành phần", "components", "khối", "block", "token", "control", "image", "cartbutton"),
               """<ul><li><b>20 thành phần</b>, chia <b>DI ĐỘNG</b> (8: nav bar,
               action bar, search, section, list row, cart button, tab bar, home indicator)
               và <b>Cơ bản</b> (12: app bar, label, button, text box, card, slider, checkbox,
               switch, progress, image, divider, spacer).</li>
               <li><b>7 khối dựng sẵn</b> ở mục <b>THƯ VIỆN KHỐI</b>, chia 5 nhóm
               (<code>List</code>, <code>Detail</code>, <code>Compose</code>,
               <code>Feedback</code>, <code>Chrome</code>). Nháy đúp để chèn; khối đặt dưới
               thành phần thấp nhất đang có.</li>
               <li>Khối là <b>công thức</b>, không phải loại thành phần mới: chèn xong thành các
               thành phần thường, sửa/xoá từng cái được, <code>Ctrl+Z</code> hoàn tác cả khối
               trong một bước.</li>
               <li>Token trong <code>app/widgets/ui_design_tokens.py</code> là nguồn duy nhất
               không phụ thuộc Qt, dùng chung cho model, generator C, canvas và test.</li></ul>
               <div class="warning">Dải vẽ và dải chạm là hai số khác nhau:
               <code>ACTION_BAR_HEIGHT=56</code> là cả dải, <code>ACTION_BAR_CONTENT_HEIGHT=48</code>
               là hàng nội dung bên trong. Gộp chúng làm thanh bar "chết" ở hai góc.</div>""" +
               _code("# Đọc tham chiếu đầy đủ trong IDE, hoặc:\n"
                     "# docs/COMPONENTS.md — sinh tự động từ registry\n"
                     "python product\\vqeafengine\\generate_component_docs.py\n"
                     "python product\\vqeafengine\\generate_component_docs.py --check  # exit 1 nếu lệch",
                     "powershell")),
        _topic("sample", "Dự án mẫu Danh sách sản phẩm", "fa5s.box-open", "Mẫu",
               "App mẫu đầu-cuối `examples/productlist-qeapp`: 36 thành phần, badge giỏ hàng, ba lớp kiểm chứng.",
               ("mẫu", "sample", "productlist", "danh sách sản phẩm", "cart", "badge", "harness"),
               """<ul><li>Một màn hình <code>Shop</code> 360×780 (canvas 720×1560), <b>36 thành phần</b>:
               4 khung, 2 đầu trang, và 5 dòng sản phẩm × 6 thành phần.</li>
               <li>Năm dòng đó <b>đúng bằng</b> khối <code>product-list</code> với
               <code>rows=5</code> — có test so khối với chính <code>design/ui.json</code>.</li>
               <li>Chạm nút giỏ để tăng badge; badge lấy từ mảng trạng thái của module, được
               <b>khởi tạo</b> theo giá trị designer đang hiện chứ không zero-init.</li></ul>
               <p>Kiểm chứng ba lớp, cố ý không thay thế nhau: test tĩnh trên design, harness
               chạy mã thật với bảng API giả lập (đếm đúng 720 lệnh blit), và validate gói đã
               build.</p>
               <div class="warning"><code>qeaf simulate</code> không chạy được với dự án này
               (<code>platform/</code> rỗng, thiếu <code>ui_display.h</code>) — lỗi có sẵn của
               repo. Đường kiểm chứng là gói + harness, không phải khung hình thật.</div>""" +
               _code("python sdk\\cli\\qeaf.py build examples\\productlist-qeapp --config release\n"
                     "python -m unittest discover -s examples\\productlist-qeapp\\tests -v\n"
                     "# PASS khi OK và skipped=0; skipped=3 nghĩa là chưa build gói", "powershell")),
        _topic("vm", "Máy ảo VQEAF", "fa5s.mobile-alt", "Runtime",
               "Khung Redmi Note 7 Pro (violet) 720×1560 nhúng framebuffer `qeaf-sim`.",
               ("máy ảo", "vm", "qeaf-sim", "violet", "chạm", "chụp màn hình"),
               """<ul><li>Profile <code>violet</code>, canvas 720×1560, cửa sổ không bezel;
               thanh công cụ bên phải để chạy/dừng, nạp <code>.vqg</code> khác, chụp màn hình,
               quay video 10 FPS và toàn màn hình.</li>
               <li>Chạm/kéo trên khung được gửi thành chuột trái cho simulator.</li>
               <li>Trước khi framebuffer sẵn sàng, khung hiển thị shell QEAF OS
               (khoá → home/lưới ứng dụng/trung tâm điều khiển/settings) và chạy được
               các <code>.vqg</code> mẫu.</li>
               <li>Ảnh và video lưu ở <code>Pictures\\Máy ảo VQEAF</code>; quay video cần ffmpeg.</li></ul>"""),
        _topic("vqg", "Định dạng gói .vqg", "fa5s.file-archive", "Phân phối",
               "Định dạng gói duy nhất: ZIP đã ký chứa manifest, module `.qen`, icon và chữ ký.",
               ("vqg", "gói", "manifest", "chữ ký", "publisher", "ed25519"),
               _code("python sdk\\cli\\qeaf.py build Demo --config release\n"
                     "python sdk\\cli\\qeaf.py validate Demo\\build\\releases\\demo.vqg --device violet\n"
                     "python sdk\\cli\\qeaf.py inspect Demo\\build\\releases\\demo.vqg",
                     "powershell") +
               """<p>Gói chứa <code>manifest.json</code> (format_version 2, ABI 2..11),
               <code>native/&lt;arch&gt;/app.qen</code>, <code>assets/icon.rgba</code>,
               <code>SIGNATURE</code> (HMAC-SHA256) và tùy chọn <code>PUBLISHER.SIG</code>
               (Ed25519). <code>nova-package</code> trên QEAF OS cài trực tiếp tệp
               <code>.vqg</code>. Các định dạng cũ <code>.qeapp</code>/<code>.vqea</code> đã bị
               loại bỏ; SDK chỉ còn đọc <code>.qeapp</code> cũ để chuyển bằng
               <code>qeaf vqg</code>.</p>"""),
        _topic("network", "Mạng & Dịch vụ hệ thống", "fa5s.network-wired", "Runtime",
               "HTTP/HTTPS và năm dịch vụ host trong `sdk/net`; app `.vqg` không tự gọi mạng được.",
               ("mạng", "http", "https", "rest", "json", "dịch vụ", "net", "connectivity"),
               """<div class="warning">ABI v6 chỉ có 15 hàm vẽ/đọc file và <b>không có quyền mạng</b>.
               OkHttp, Retrofit, HttpURLConnection, gRPC, Bluetooth và USB/ADB không thể là API
               cho app gọi trong mô hình này.</div>
               <ul><li><code>sdk/net/http.py</code> — <code>HttpClient</code>: chỉ nhận http/https,
               trần kích thước, retry 5xx, TLS xác thực.</li>
               <li><code>sdk/net/rest.py</code> — <code>RestClient</code> trả JSON đã parse.</li>
               <li><code>sdk/net/services.py</code> — window, activity, connectivity, content,
               location (location báo thiếu thay vì bịa toạ độ).</li></ul>""" +
               _code("qeaf net services\n"
                     "qeaf net status\n"
                     "qeaf net json https://api.example.com/v1/items",
                     "powershell") +
               """<p>Xem <code>docs/NETWORK.md</code> để biết điều kiện mở ABI v7.</p>"""),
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
                  "python sdk\\cli\\qeaf.py validate <project>\\build\\releases\\app.vqg --device violet", "```", ""))
    return "\n".join(lines)
