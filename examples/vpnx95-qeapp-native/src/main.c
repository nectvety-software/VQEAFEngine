/* VPN X-95 - SSTP / VPN Gate front-end for QEAF OS.
 *
 * What this app really does on the QEAF sandbox: it lists the free VPN Gate
 * servers synced at build time, opens a real TCP connection to the selected
 * server on port 443 through the host-brokered ABI v9 sockets, measures the
 * connect latency and retries the next server automatically when a connect
 * fails.
 *
 * What it cannot do here: SSTP itself is PPP over TLS, and ABI v9 has no TLS,
 * no tunnel/interface, no background service, no per-app usage access and no
 * DNS interception. Those limits are stated in the "Thong tin" screen instead
 * of being faked.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_net.h"
#include "font_data.h"
#include "vpn_data.h"

#define CANVAS_W 720
#define CANVAS_H 1560

/* ---- layout -------------------------------------------------------------- */
#define CARD_Y 150
#define CARD_H 360
#define TOGGLES_Y 530
#define TOGGLE_ROW_H 72
#define TOGGLES_H 232
#define LIST_TITLE_Y 800
#define LIST_Y 840
#define LIST_H 550 /* ends at 1390 */
#define ROW_H 120
#define NAV_Y 1450
#define NAV_H 110

#define SCREEN_HOME 0
#define SCREEN_LOG 1
#define SCREEN_ABOUT 2

#define VPN_IDLE 0
#define VPN_CONNECTING 1
#define VPN_CONNECTED 2
#define VPN_FAILED 3

#define VPN_PORT 443
#define LOG_MAX 14
#define LOG_LEN 56

#define UI_BG QEAF_MD_RGB565(244, 246, 248)
#define UI_SURFACE QEAF_MD_RGB565(255, 255, 255)
#define UI_INK QEAF_MD_RGB565(17, 20, 24)
#define UI_MUTED QEAF_MD_RGB565(138, 143, 152)
#define UI_OUTLINE QEAF_MD_RGB565(216, 220, 226)
#define UI_TINT QEAF_MD_RGB565(219, 231, 242)
#define UI_TINT_SOFT QEAF_MD_RGB565(238, 243, 248)
#define UI_OK QEAF_MD_RGB565(30, 142, 62)
#define UI_BAD QEAF_MD_RGB565(200, 40, 40)

static struct {
    const qeaf_app_api_v6 *api;
    int screen;
    int selected;
    int auto_mode;
    int block_ads;
    int block_ipv6;
    int sock;
    int phase;
    uint64_t started_ms;
    int ping_ms;
    int last_error;
    int bytes_in;
    int bytes_out;
    qeaf_md_list_view_t list;
    qeaf_md_list_view_t log_list;
    int pressed;
    int dragging;
    int start_x, start_y;
    int last_y;
    char log[LOG_MAX][LOG_LEN];
    int log_count;
    char status[56];
} g;

/* ---- tiny string helpers (freestanding: no libc) ------------------------- */

static int slen(const char *text)
{
    int n = 0;
    while(text[n] != '\0') n++;
    return n;
}

static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int value)
{
    char digits[12];
    int n = 0;
    if(value < 0) { *p++ = '-'; value = -value; }
    if(value == 0) { *p++ = '0'; return p; }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

/* Copies at most max_chars characters, replacing the tail with ".." when the
 * source does not fit. */
static void copy_trunc(char *dst, int cap, const char *src, int max_chars)
{
    int i = 0;
    while(i < max_chars && src[i] != '\0' && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    if(src[i] != '\0' && i >= 2) {
        dst[i - 2] = '.';
        dst[i - 1] = '.';
    }
    dst[i] = '\0';
}

/* ---- drawing primitives -------------------------------------------------- */

static void fill(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g.api != NULL && g.api->fill_rounded_rect != NULL)
        (void)g.api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void circle(int x, int y, int d, uint16_t color)
{
    fill(x, y, d, d, d / 2, color);
}

static void ring(int x, int y, int d, int thickness, uint16_t color,
                 uint16_t inner)
{
    circle(x, y, d, color);
    circle(x + thickness, y + thickness, d - 2 * thickness, inner);
}

/* ---- bitmap text --------------------------------------------------------
 * The runtime draws with its own 8x8 face and ignores manifest.font, so the
 * app carries Roboto itself (font_data.c) and paints each glyph as one-pixel
 * horizontal spans. */

static int text_scale(uint32_t size)
{
    if(size >= QEAF_TEXT_SIZE_HEADLINE) return 3;
    if(size >= QEAF_TEXT_SIZE_TITLE) return 2;
    return 1;
}

static int text_width(const char *line, uint32_t size, uint32_t weight)
{
    if(line == NULL) return 0;
    int bold = weight == QEAF_TEXT_WEIGHT_BOLD ? 1 : 0;
    int w = 0;
    for(const char *p = line; *p != '\0'; p++)
        w += vq_font_advance(bold, (unsigned char)*p);
    return w * text_scale(size);
}

static void text(int x, int y, const char *line, uint32_t size,
                 uint32_t weight, uint16_t fg, uint16_t bg)
{
    (void)bg;
    if(g.api == NULL || line == NULL) return;
    int scale = text_scale(size);
    int bold = weight == QEAF_TEXT_WEIGHT_BOLD ? 1 : 0;
    int font_h = vq_font_height();
    int pen = x;
    for(const char *p = line; *p != '\0'; p++) {
        const uint32_t *rows = vq_font_rows(bold, (unsigned char)*p);
        int advance = vq_font_advance(bold, (unsigned char)*p);
        for(int r = 0; r < font_h; r++) {
            uint32_t bits = rows[r];
            int col = 0;
            while(bits != 0) {
                if((bits & 1u) == 0) {
                    bits >>= 1;
                    col++;
                    continue;
                }
                int start = col;
                while((bits & 1u) != 0) {
                    bits >>= 1;
                    col++;
                }
                fill(pen + start * scale, y + r * scale,
                     (col - start) * scale, scale, 0, fg);
            }
        }
        pen += advance * scale;
    }
}

static void text_center(int x, int y, int w, int h, const char *line,
                        uint32_t size, uint32_t weight, uint16_t fg,
                        uint16_t bg)
{
    int tw = text_width(line, size, weight);
    int th = vq_font_height() * text_scale(size);
    text(x + (w - tw) / 2, y + (h - th) / 2, line, size, weight, fg, bg);
}

static int draw_wrapped(int x, int y, int max_chars, int line_h,
                        const char *src, uint32_t size, uint16_t fg,
                        uint16_t bg)
{
    char buf[64];
    int len = slen(src);
    int lines = 0;
    if(max_chars > 60) max_chars = 60;
    if(max_chars <= 0) return y;
    for(int i = 0; i < len; i += max_chars) {
        int n = len - i;
        if(n > max_chars) n = max_chars;
        for(int j = 0; j < n; j++) buf[j] = src[i + j];
        buf[n] = '\0';
        text(x, y + lines * line_h, buf, size, QEAF_TEXT_WEIGHT_REGULAR, fg, bg);
        lines++;
    }
    if(lines == 0) return y + line_h;
    return y + lines * line_h;
}

static uint16_t palette_color(int index)
{
    static const uint16_t colors[] = {
        QEAF_MD_RGB565(11, 87, 208),
        QEAF_MD_RGB565(30, 142, 62),
        QEAF_MD_RGB565(245, 127, 23),
        QEAF_MD_RGB565(142, 36, 170),
        QEAF_MD_RGB565(0, 151, 167),
        QEAF_MD_RGB565(216, 27, 96),
    };
    int count = (int)(sizeof(colors) / sizeof(colors[0]));
    if(index < 0) index = 0;
    return colors[index % count];
}

/* ---- log ----------------------------------------------------------------- */

static void log_add(const char *text)
{
    for(int i = LOG_MAX - 1; i > 0; i--) {
        int j = 0;
        while(j < LOG_LEN - 1 && g.log[i - 1][j] != '\0') {
            g.log[i][j] = g.log[i - 1][j];
            j++;
        }
        g.log[i][j] = '\0';
    }
    copy_trunc(g.log[0], LOG_LEN, text, LOG_LEN - 1);
    if(g.log_count < LOG_MAX) g.log_count++;
    if(g.api != NULL) g.api->log_utf8(text);
}

static void log_add_int(const char *prefix, int value)
{
    char buf[LOG_LEN];
    char *p = buf;
    p = put_str(p, prefix);
    p = put_int(p, value);
    *p = '\0';
    log_add(buf);
}

static void log_add_text(const char *prefix, const char *text)
{
    char buf[LOG_LEN];
    char *p = buf;
    p = put_str(p, prefix);
    *p = '\0';
    int used = slen(buf);
    copy_trunc(buf + used, LOG_LEN - used, text, LOG_LEN - used - 1);
    log_add(buf);
}

static void set_status(const char *value)
{
    copy_trunc(g.status, (int)sizeof(g.status), value, 40);
}

static void set_status_int(const char *prefix, int value)
{
    char buf[48];
    char *p = buf;
    p = put_str(p, prefix);
    p = put_int(p, value);
    *p = '\0';
    set_status(buf);
}

/* ---- VPN connection over ABI v9 sockets ---------------------------------- */

static uint64_t monotonic_ms(void)
{
    const qeaf_app_api_v7 *v7 = g.api != NULL ? qeaf_api_v7(g.api) : NULL;
    return v7 != NULL && v7->now_ms != NULL ? v7->now_ms() : 0;
}

static void vpn_close(void)
{
    if(g.sock > 0 && g.api != NULL)
        (void)qeaf_net_close(g.api, g.sock);
    g.sock = 0;
}

static void vpn_fail(int code);
static void vpn_connect(int index);

static void vpn_disconnect(void)
{
    vpn_close();
    if(g.phase != VPN_IDLE) {
        g.phase = VPN_IDLE;
        set_status("Da ngat ket noi");
        log_add("Da ngat ket noi");
    }
}

static void vpn_fail(int code)
{
    vpn_close();
    g.phase = VPN_FAILED;
    g.last_error = code;
    set_status_int("Loi: ", code);
    log_add_int("Loi ket noi ", code);
    if(g.auto_mode && vpn_server_count() > 0) {
        int next = (g.selected + 1) % vpn_server_count();
        log_add("Tu dong thu may chu tiep theo");
        vpn_connect(next);
    }
}

static void vpn_connect(int index)
{
    if(g.api == NULL) return;
    if(qeaf_api_v9(g.api) == NULL) {
        set_status("Can ABI v9 cho ket noi mang");
        log_add("Khong co bang mang ABI v9");
        return;
    }
    if(index < 0 || index >= vpn_server_count()) return;
    vpn_close();
    g.selected = index;
    g.ping_ms = 0;
    g.last_error = 0;
    g.phase = VPN_CONNECTING;
    g.started_ms = monotonic_ms();
    set_status("Dang ket noi...");
    log_add_text("Thu ket noi ", vpn_server_hostname(index));

    char ip[32];
    int resolved = qeaf_net_resolve(g.api, vpn_server_ip(index), ip, sizeof(ip));
    if(resolved <= 0) {
        vpn_fail(resolved);
        return;
    }
    int sock = qeaf_net_open(g.api, QEAF_NET_TCP, ip, VPN_PORT);
    if(sock <= 0) {
        vpn_fail(sock);
        return;
    }
    g.sock = sock;
}

/* Advances the non-blocking connect. Returns 1 when a repaint is needed. */
static int vpn_poll(void)
{
    if(g.sock <= 0 || g.phase != VPN_CONNECTING) return 0;
    int state = qeaf_net_state(g.api, g.sock);
    if(state == QEAF_NET_OPEN) {
        uint64_t now = monotonic_ms();
        g.ping_ms = g.started_ms != 0 && now >= g.started_ms
                        ? (int)(now - g.started_ms) : 0;
        g.phase = VPN_CONNECTED;
        set_status_int("Da ket noi - ping ", g.ping_ms);
        log_add_int("Ket noi TCP 443 OK, ping ", g.ping_ms);
        return 1;
    }
    if(state < 0) {
        vpn_fail(state);
        return 1;
    }
    return 0;
}

/* ---- data accessors ------------------------------------------------------ */

static int server_count(void) { return vpn_server_count(); }

/* ---- screens ------------------------------------------------------------- */

static void draw_header(void)
{
    text(24, 26, "VPN X-95", QEAF_TEXT_SIZE_HEADLINE,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);
    text(24, 84, "SSTP - may chu mien phi VPN Gate", QEAF_TEXT_SIZE_CAPTION,
         QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_BG);
    circle(632, 28, 64, UI_INK);
    text_center(632, 28, 64, 64, "V", QEAF_TEXT_SIZE_LABEL,
                QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE, UI_INK);
}

static void draw_switch(int x, int y, int w, int h, int on)
{
    fill(x, y, w, h, h / 2, on ? UI_INK : UI_OUTLINE);
    int knob = h - 8;
    circle(on ? x + w - knob - 4 : x + 4, y + 4, knob, UI_SURFACE);
}

static void h_line(int x, int y, int w, uint16_t color)
{
    fill(x, y, w, 2, 0, color);
}

static void draw_nav(void)
{
    fill(0, NAV_Y - 10, CANVAS_W, CANVAS_H - (NAV_Y - 10), 0, UI_SURFACE);
    h_line(0, NAV_Y - 10, CANVAS_W, UI_OUTLINE);
    static const char *const labels[3] = { "Ket noi", "Nhat ky", "Thong tin" };
    for(int i = 0; i < 3; i++) {
        int cx = 220 + i * 140;
        int active = g.screen == i;
        if(active) circle(cx - 10, NAV_Y + 14, 20, UI_INK);
        else ring(cx - 10, NAV_Y + 14, 20, 2, UI_OUTLINE, UI_SURFACE);
        text_center(cx - 60, NAV_Y + 44, 120, 19, labels[i],
                    QEAF_TEXT_SIZE_CAPTION,
                    active ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                    active ? UI_INK : UI_MUTED, UI_SURFACE);
    }
}

static void draw_status(int y)
{
    if(g.status[0] == '\0') return;
    char buf[64];
    copy_trunc(buf, (int)sizeof(buf), g.status, 38);
    fill(24, y, 672, 44, 22, UI_TINT_SOFT);
    text(44, y + 12, buf, QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR,
         UI_MUTED, UI_TINT_SOFT);
}

static void draw_connect_card(void)
{
    qeaf_md_card(g.api, 24, CARD_Y, 672, CARD_H, 32, QEAF_ELEVATION_LOW,
                 UI_SURFACE);
    text(48, CARD_Y + 28, "TRANG THAI", QEAF_TEXT_SIZE_CAPTION,
         QEAF_TEXT_WEIGHT_BOLD, UI_MUTED, UI_SURFACE);

    const char *state = "Chua ket noi";
    uint16_t state_color = UI_INK;
    if(g.phase == VPN_CONNECTING) state = "Dang ket noi...";
    else if(g.phase == VPN_CONNECTED) { state = "Da ket noi"; state_color = UI_OK; }
    else if(g.phase == VPN_FAILED) { state = "Khong ket noi duoc"; state_color = UI_BAD; }
    text(48, CARD_Y + 54, state, QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
         state_color, UI_SURFACE);

    char buf[80];
    char *p = buf;
    p = put_str(p, vpn_server_country(g.selected));
    p = put_str(p, " - ");
    p = put_str(p, vpn_server_hostname(g.selected));
    *p = '\0';
    copy_trunc(buf, (int)sizeof(buf), buf, 40);
    text(48, CARD_Y + 108, buf, QEAF_TEXT_SIZE_LABEL,
         QEAF_TEXT_WEIGHT_REGULAR, UI_INK, UI_SURFACE);

    char line[96];
    p = line;
    p = put_str(p, "Ping: ");
    if(g.ping_ms > 0) p = put_int(p, g.ping_ms);
    else p = put_str(p, "--");
    p = put_str(p, " ms   Toc do: ");
    p = put_int(p, vpn_server_speed_mbps(g.selected));
    p = put_str(p, " Mbps");
    *p = '\0';
    text(48, CARD_Y + 144, line, QEAF_TEXT_SIZE_CAPTION,
         QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_SURFACE);

    int busy = g.phase == VPN_CONNECTING || g.phase == VPN_CONNECTED;
    fill(48, CARD_Y + 184, 624, 72, 36, busy ? UI_OUTLINE : UI_INK);
    text_center(48, CARD_Y + 184, 624, 72, busy ? "Ngat ket noi" : "Ket noi",
                QEAF_TEXT_SIZE_LABEL, QEAF_TEXT_WEIGHT_BOLD,
                busy ? UI_INK : UI_SURFACE, busy ? UI_OUTLINE : UI_INK);
}

static void draw_toggle_row(int y, const char *label, int on)
{
    text(24, y + 12, label, QEAF_TEXT_SIZE_LABEL, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_SURFACE);
    draw_switch(608, y, 88, 48, on);
}

static void draw_toggles(void)
{
    qeaf_md_card(g.api, 24, TOGGLES_Y, 672, TOGGLES_H, 32,
                 QEAF_ELEVATION_LOW, UI_SURFACE);
    draw_toggle_row(TOGGLES_Y + 12, "Tu dong ket noi", g.auto_mode);
    h_line(24, TOGGLES_Y + 12 + TOGGLE_ROW_H, 672, UI_OUTLINE);
    draw_toggle_row(TOGGLES_Y + 12 + TOGGLE_ROW_H, "Chan quang cao", g.block_ads);
    h_line(24, TOGGLES_Y + 12 + 2 * TOGGLE_ROW_H, 672, UI_OUTLINE);
    draw_toggle_row(TOGGLES_Y + 12 + 2 * TOGGLE_ROW_H, "Chan IPv6", g.block_ipv6);
}

static void draw_server_row(int slot)
{
    if(slot < 0 || slot >= server_count()) return;
    int y = LIST_Y + slot * ROW_H - g.list.offset;
    if(y + ROW_H < LIST_Y || y > LIST_Y + LIST_H) return;
    int selected = slot == g.selected;
    if(selected) fill(24, y, 672, ROW_H - 8, 24, UI_TINT_SOFT);

    uint16_t color = palette_color(slot);
    circle(40, y + 20, 72, color);
    text_center(40, y + 20, 72, 72, vpn_server_code(slot),
                QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE,
                color);

    char buf[64];
    copy_trunc(buf, (int)sizeof(buf), vpn_server_hostname(slot), 24);
    text(132, y + 16, buf, QEAF_TEXT_SIZE_LABEL, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, selected ? UI_TINT_SOFT : UI_BG);

    char *p2 = buf;
    p2 = put_str(p2, vpn_server_country(slot));
    p2 = put_str(p2, " - ");
    p2 = put_int(p2, vpn_server_sessions(slot));
    p2 = put_str(p2, " phien");
    *p2 = '\0';
    text(132, y + 50, buf, QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR,
         UI_MUTED, selected ? UI_TINT_SOFT : UI_BG);

    char right[32];
    char *rp = right;
    rp = put_int(rp, vpn_server_ping(slot));
    rp = put_str(rp, " ms");
    *rp = '\0';
    int rw = text_width(right, QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR);
    text(672 - rw, y + 18, right, QEAF_TEXT_SIZE_CAPTION,
         QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, selected ? UI_TINT_SOFT : UI_BG);

    rp = right;
    rp = put_int(rp, vpn_server_speed_mbps(slot));
    rp = put_str(rp, " Mbps");
    *rp = '\0';
    rw = text_width(right, QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR);
    text(672 - rw, y + 50, right, QEAF_TEXT_SIZE_CAPTION,
         QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, selected ? UI_TINT_SOFT : UI_BG);
}

static void draw_scrollbar(qeaf_md_list_view_t *view, int x, int y, int h)
{
    fill(x, y, 6, h, 3, UI_OUTLINE);
    int max = qeaf_md_list_max_offset(view);
    if(max <= 0 || view->content_h <= 0 || view->view_h <= 0) return;
    int thumb = h * view->view_h / view->content_h;
    if(thumb < 60) thumb = 60;
    if(thumb > h) thumb = h;
    int travel = h - thumb;
    int ty = y + (travel > 0 ? view->offset * travel / max : 0);
    fill(x, ty, 6, thumb, 3, UI_INK);
}

static void draw_home(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);

    g.list.view_h = LIST_H;
    g.list.content_h = server_count() * ROW_H;
    qeaf_md_list_clamp(&g.list);

    for(int i = 0; i < server_count(); i++) draw_server_row(i);

    fill(0, 0, CANVAS_W, LIST_Y, 0, UI_BG);
    draw_header();
    draw_connect_card();
    draw_toggles();

    char title[40];
    char *p = put_str(title, "May chu mien phi (");
    p = put_int(p, server_count());
    p = put_str(p, ")");
    *p = '\0';
    text(24, LIST_TITLE_Y, title, QEAF_TEXT_SIZE_LABEL,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);
    text_center(560, LIST_TITLE_Y, 136, 20, "VPN Gate", QEAF_TEXT_SIZE_CAPTION,
                QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_BG);

    fill(0, LIST_Y + LIST_H, CANVAS_W, CANVAS_H - (LIST_Y + LIST_H), 0, UI_BG);
    draw_scrollbar(&g.list, 702, LIST_Y, LIST_H);
    draw_status(1396);
    draw_nav();
}

static void draw_log(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);
    draw_header();
    text(24, 150, "Nhat ky ket noi", QEAF_TEXT_SIZE_TITLE,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);

    int row_h = 52;
    g.log_list.view_h = LIST_H;
    g.log_list.content_h = g.log_count * row_h;
    qeaf_md_list_clamp(&g.log_list);

    if(g.log_count == 0) {
        text(48, 400, "Chua co su kien", QEAF_TEXT_SIZE_LABEL,
             QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_BG);
    } else {
        for(int i = 0; i < g.log_count; i++) {
            int y = 240 + i * row_h - g.log_list.offset;
            if(y + row_h < 240 || y > 240 + LIST_H) continue;
            circle(40, y + 16, 10, UI_OUTLINE);
            text(64, y + 12, g.log[i], QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, UI_INK, UI_BG);
        }
    }
    draw_scrollbar(&g.log_list, 702, 240, LIST_H);
    draw_status(1396);
    draw_nav();
}

static const char *const g_about[] = {
    "VPN X-95 - SSTP tren cong 443. May chu mien phi duoc cung cap boi mang VPN Gate cong cong.",
    "QUAN TRONG: ban dang tin tuong nguoi van hanh may chu. May chu duoc van hanh boi tinh nguyen vien khong ro danh tinh. Ho co the thay luu luong, IP cua ban va cac ten mien ban ket noi den. Ho khong the doc noi dung cua cac trang HTTPS, nhung cac trang web HTTP thi co the bi ho theo doi.",
    "Chung chi may chu khong duoc xac minh theo mac dinh. Dieu nay lam suy yeu kha nang bao ve chong viec gia mao may chu. Thong tin dang nhap van cong khai (vpn/vpn).",
    "GIOI HAN TREN QEAF OS: ABI v9 chi co socket TCP/UDP tho, khong co TLS, nen app khong the bat tay SSTP hay dung duong ham VPN. Khong co dich vu nen, thong bao, quyen truy cap ung dung hay chan DNS trong sandbox QEAPP.",
    "Vi vay app nay hien thi danh sach may chu VPN Gate dong bo san, thu ket noi TCP cong 443 that va do do tre ket noi. Cac cong tac chi luu trong phien chay.",
};

static void draw_about(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);
    draw_header();
    text(24, 150, "Thong tin", QEAF_TEXT_SIZE_TITLE,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);

    int max_chars = 42;
    int y = 210 - g.log_list.offset;
    for(int i = 0; i < (int)(sizeof(g_about) / sizeof(g_about[0])); i++) {
        int len = slen(g_about[i]);
        int lines = (len + max_chars - 1) / max_chars;
        if(y + lines * 26 + 20 >= 240 && y < 1390) {
            if(i == 1 || i == 3)
                text(24, y, "!", QEAF_TEXT_SIZE_LABEL, QEAF_TEXT_WEIGHT_BOLD,
                     UI_BAD, UI_BG);
            draw_wrapped(24, y, max_chars, 26, g_about[i],
                         QEAF_TEXT_SIZE_CAPTION, UI_INK, UI_BG);
        }
        y += lines * 26 + 18;
    }
    draw_status(1396);
    draw_nav();
}

static void draw_all(void)
{
    if(g.api == NULL) return;
    if(g.screen == SCREEN_LOG) draw_log();
    else if(g.screen == SCREEN_ABOUT) draw_about();
    else draw_home();
}

/* ---- input --------------------------------------------------------------- */

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void handle_tap(int x, int y)
{
    if(y >= NAV_Y && y < NAV_Y + NAV_H) {
        if(x >= 160 && x < 280) { g.screen = SCREEN_HOME; g.list.offset = 0; return; }
        if(x >= 300 && x < 420) { g.screen = SCREEN_LOG; g.log_list.offset = 0; return; }
        if(x >= 440 && x < 560) { g.screen = SCREEN_ABOUT; g.log_list.offset = 0; return; }
    }

    if(g.screen != SCREEN_HOME) return;

    if(inside(x, y, 48, CARD_Y + 184, 624, 72)) {
        if(g.phase == VPN_CONNECTING || g.phase == VPN_CONNECTED) vpn_disconnect();
        else vpn_connect(g.selected);
        return;
    }
    if(y >= TOGGLES_Y + 12 && y < TOGGLES_Y + 12 + TOGGLE_ROW_H) {
        g.auto_mode = !g.auto_mode;
        log_add(g.auto_mode ? "Tu dong: bat" : "Tu dong: tat");
        return;
    }
    if(y >= TOGGLES_Y + 12 + TOGGLE_ROW_H && y < TOGGLES_Y + 12 + 2 * TOGGLE_ROW_H) {
        g.block_ads = !g.block_ads;
        log_add(g.block_ads ? "Chan QC: bat (chi hien thi)" : "Chan QC: tat");
        return;
    }
    if(y >= TOGGLES_Y + 12 + 2 * TOGGLE_ROW_H && y < TOGGLES_Y + 12 + 3 * TOGGLE_ROW_H) {
        g.block_ipv6 = !g.block_ipv6;
        log_add(g.block_ipv6 ? "Chan IPv6: bat" : "Chan IPv6: tat");
        return;
    }
    if(y >= LIST_Y && y <= LIST_Y + LIST_H) {
        int slot = (y - LIST_Y + g.list.offset) / ROW_H;
        if(slot >= 0 && slot < server_count()) {
            int row_y = LIST_Y + slot * ROW_H - g.list.offset;
            if(y >= row_y && y < row_y + ROW_H - 8) vpn_connect(slot);
        }
    }
}

/* ---- lifecycle ----------------------------------------------------------- */

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version < VQEAF_APP_API_V6_VERSION) return NULL;
    g.api = api;
    g.screen = SCREEN_HOME;
    g.selected = 0;
    g.auto_mode = 0;
    g.block_ads = 0;
    g.block_ipv6 = 1;
    g.sock = 0;
    g.phase = VPN_IDLE;
    g.ping_ms = 0;
    g.last_error = 0;
    g.bytes_in = 0;
    g.bytes_out = 0;
    g.log_list.offset = 0;
    g.log_list.view_h = LIST_H;
    g.log_list.content_h = 0;
    g.list.offset = 0;
    g.list.view_h = LIST_H;
    g.list.content_h = 0;
    g.pressed = 0;
    g.dragging = 0;
    g.log_count = 0;
    g.status[0] = '\0';

    char line[40];
    char *p = line;
    p = put_str(p, "vpnx95: create abi=");
    p = put_int(p, (int)api->abi_version);
    *p = '\0';
    api->log_utf8(line);
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL) return -1;
    g.api->log_utf8("vpnx95: start");
    log_add("Ung dung khoi dong");
    draw_all();
    return 0;
}

/* Optional v7+ callback; the runtime calls it at ~60 Hz while running. */
int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)now_ms;
    (void)dt_ms;
    if(g.api == NULL) return 0;
    if(vpn_poll()) draw_all();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g.api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;

    if(event->pressed) {
        if(!g.pressed) {
            g.pressed = 1;
            g.start_x = event->x;
            g.start_y = event->y;
            g.last_y = event->y;
            g.dragging = 0;
        } else {
            int dy = event->y - g.last_y;
            int in_list = g.screen == SCREEN_HOME && event->y >= LIST_Y &&
                          event->y <= LIST_Y + LIST_H;
            int in_text = g.screen != SCREEN_HOME && event->y >= 240 &&
                          event->y <= 240 + LIST_H;
            if(!g.dragging && (in_list || in_text) && (dy > 20 || dy < -20))
                g.dragging = 1;
            if(g.dragging) {
                if(g.screen == SCREEN_HOME)
                    qeaf_md_list_scroll(&g.list, -dy);
                else
                    qeaf_md_list_scroll(&g.log_list, -dy);
            }
            g.last_y = event->y;
        }
        draw_all();
        return;
    }

    if(g.pressed) {
        if(!g.dragging) handle_tap(g.start_x, g.start_y);
        g.pressed = 0;
        g.dragging = 0;
        draw_all();
    }
}

int pause(void *handle)
{
    (void)handle;
    g.pressed = 0;
    g.dragging = 0;
    if(g.api) g.api->log_utf8("vpnx95: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g.api) g.api->log_utf8("vpnx95: resume");
    draw_all();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    vpn_close();
    if(g.api) g.api->log_utf8("vpnx95: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    vpn_close();
    g.api = NULL;
    g.pressed = 0;
    g.dragging = 0;
}
