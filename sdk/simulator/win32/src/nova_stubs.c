/* NovaLinux ui-kit subset for the Windows QEAF simulator.
 *
 * The simulator renders the app canvas in qeaf_host.c (RGB565) and presents it
 * onto the phone panel through this in-memory XRGB8888 framebuffer (1080x2340,
 * B,G,R,X bytes on disk and in memory). The shared system keyboard (nova_kb.c)
 * and clipboard panel draw on the same buffer, so the panel dump and the --ui
 * window show exactly what the device would show.
 *
 * There is no DRM/evdev on Windows: nv_ui_init/nv_present are no-ops, input is
 * fed by qeaf_sim.c, and the system status bar is not part of the simulator
 * panel (the canvas fills the whole 1080x2340 panel at 1.5x, matching the
 * original qeaf-sim.exe).
 */
#include "win_compat.h"
#include "qeaf_api.h"
#include "nova-ui.h"
#include "nova-status.h"
#include "nova-clipboard.h"
#include "nova-kb.h"
#include "font8x16.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- theme / framebuffer ------------------------------------------------- */

struct nv_theme_t nv_theme_state = {
    .bg = 0x101014, .surface = 0x1a1a22, .surface_hi = 0x24242e,
    .surface_lo = 0x0c0c10, .border = 0x3a3a46, .divider = 0x2a2a34,
    .text = 0xf2f2f6, .text2 = 0xa0a0ac, .text3 = 0x6a6a76,
    .accent = 0x2bb6a8, .accent_hi = 0x3fd8c8, .accent_soft = 0x123a36,
    .on_accent = 0x06110f, .danger = 0xe05555, .warn = 0xe0a040,
    .success = 0x4fbf6a, .info = 0x4c9fe8, .scrim = 0x000000,
    .dark = 1,
};

const struct nv_theme_t *nv_theme(void)
{
    return &nv_theme_state;
}

int nv_theme_is_dark(void) { return nv_theme_state.dark; }
void nv_theme_init(void) {}
void nv_theme_set_dark(int dark) { nv_theme_state.dark = dark ? 1 : 0; }

static struct nv_fb g_fb;

const struct nv_fb *nv_fb(void)
{
    if(g_fb.mem == NULL) {
        g_fb.w = 1080;
        g_fb.h = 2340;
        g_fb.bpp = 32;
        g_fb.stride = g_fb.w * 4;
        g_fb.rgb565 = 0;
        g_fb.len = (size_t)g_fb.stride * (size_t)g_fb.h;
        g_fb.mem = (uint8_t *)calloc(1, g_fb.len);
    }
    return &g_fb;
}

int nv_ui_init(void) { (void)nv_fb(); return 0; }
void nv_ui_release(void) {}
void nv_present(void) {}
void nv_save_backdrop(void) {}
void nv_set_rotation(int deg) { (void)deg; }
int nv_rotation(void) { return 0; }
void nv_touch_map(int *x, int *y) { (void)x; (void)y; }

/* The simulator panel is the raw canvas scanout: no reserved status band. */
int nv_status_height(void) { return 0; }
int nv_status_strip_height(void) { return 0; }

void nv_fill(int x, int y, int w, int h, uint32_t rgb)
{
    const struct nv_fb *fb = nv_fb();
    if(fb->mem == NULL || fb->rgb565) return;
    if(x < 0) { w += x; x = 0; }
    if(y < 0) { h += y; y = 0; }
    if(x >= fb->w || y >= fb->h) return;
    if(x + w > fb->w) w = fb->w - x;
    if(y + h > fb->h) h = fb->h - y;
    if(w <= 0 || h <= 0) return;
    uint32_t px = 0xFF000000u | (rgb & 0xFFFFFFu);
    for(int dy = 0; dy < h; dy++) {
        uint32_t *row = (uint32_t *)(fb->mem + (size_t)(y + dy) * (size_t)fb->stride);
        for(int dx = 0; dx < w; dx++) row[x + dx] = px;
    }
}

void nv_blit_rgb(int x, int y, int w, int h, const uint8_t *rgb, int sw, int sh,
                 int cx, int cy, int cw, int ch)
{
    (void)x; (void)y; (void)w; (void)h; (void)rgb; (void)sw; (void)sh;
    (void)cx; (void)cy; (void)cw; (void)ch;
}

void nv_frame(int x, int y, int w, int h, int t, uint32_t rgb)
{
    if(t <= 0) return;
    nv_fill(x, y, w, t, rgb);
    nv_fill(x, y + h - t, w, t, rgb);
    nv_fill(x, y + t, t, h - 2 * t, rgb);
    nv_fill(x + w - t, y + t, t, h - 2 * t, rgb);
}

void nv_rrect(int x, int y, int w, int h, int r, uint32_t rgb)
{
    if(w <= 0 || h <= 0) return;
    if(r <= 0) { nv_fill(x, y, w, h, rgb); return; }
    if(r > w / 2) r = w / 2;
    if(r > h / 2) r = h / 2;
    for(int py = 0; py < h; py++) {
        int left = 0, right = 0;
        if(qeaf_rounded_rect_row(x, y, w, h, r, y + py, &left, &right) != 0)
            continue;
        nv_fill(left, y + py, right - left, 1, rgb);
    }
}

void nv_rrect_outline(int x, int y, int w, int h, int r, int t, uint32_t rgb)
{
    if(w <= 0 || h <= 0 || t <= 0) return;
    if(r <= 0) { nv_frame(x, y, w, h, t, rgb); return; }
    if(r > w / 2) r = w / 2;
    if(r > h / 2) r = h / 2;
    for(int py = 0; py < h; py++) {
        int left = 0, right = 0;
        if(qeaf_rounded_rect_row(x, y, w, h, r, y + py, &left, &right) != 0)
            continue;
        int il = left + t, ir = right - t;
        if(ir <= il) { nv_fill(left, y + py, right - left, 1, rgb); continue; }
        if(py < t || py >= h - t) {
            nv_fill(left, y + py, right - left, 1, rgb);
        } else {
            nv_fill(left, y + py, t, 1, rgb);
            nv_fill(ir, y + py, t, 1, rgb);
        }
    }
}

uint32_t nv_mix(uint32_t a, uint32_t b, int t)
{
    if(t < 0) t = 0;
    if(t > 255) t = 255;
    uint32_t ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    uint32_t br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    uint32_t r = (ar * (255 - (uint32_t)t) + br * (uint32_t)t) / 255;
    uint32_t g = (ag * (255 - (uint32_t)t) + bg * (uint32_t)t) / 255;
    uint32_t bl = (ab * (255 - (uint32_t)t) + bb * (uint32_t)t) / 255;
    return (r << 16) | (g << 8) | bl;
}

/* ---- bitmap text (8x16 cells, ASCII; non-ASCII draws '?') ---------------- */

static int glyph_draw(int x, int y, int s, uint32_t rgb, unsigned char c)
{
    const struct nv_fb *fb = nv_fb();
    if(fb->mem == NULL || fb->rgb565) return 0;
    if(c < 32 || c > 126) c = '?';
    const unsigned char *g = font8x16 + (size_t)c * 16u;
    uint32_t px = 0xFF000000u | (rgb & 0xFFFFFFu);
    for(int row = 0; row < 16; row++) {
        unsigned bits = g[row];
        if(bits == 0) continue;
        for(int col = 0; col < 8; col++) {
            if(!(bits & (0x80u >> col))) continue;
            for(int sy = 0; sy < s; sy++) {
                int py = y + row * s + sy;
                if(py < 0 || py >= fb->h) continue;
                uint32_t *line = (uint32_t *)(fb->mem + (size_t)py * (size_t)fb->stride);
                for(int sx = 0; sx < s; sx++) {
                    int pxx = x + col * s + sx;
                    if(pxx < 0 || pxx >= fb->w) continue;
                    line[pxx] = px;
                }
            }
        }
    }
    return 8 * s;
}

/* Number of Unicode scalar values in a UTF-8 string (each is one cell). */
static int utf8_cells(const char *str)
{
    int n = 0;
    for(const unsigned char *p = (const unsigned char *)(str ? str : ""); *p; p++)
        if((*p & 0xC0u) != 0x80u) n++;
    return n;
}

void nv_text(int x, int y, int s, uint32_t rgb, const char *str)
{
    if(str == NULL || s <= 0) return;
    int cx = x;
    for(const unsigned char *p = (const unsigned char *)str; *p; p++) {
        unsigned char c = *p;
        if((c & 0xC0u) == 0x80u) continue;   /* skip UTF-8 continuation */
        glyph_draw(cx, y, s, rgb, c);
        cx += 8 * s;
    }
}

int nv_textw(int s, const char *str)
{
    if(s <= 0) return 0;
    return utf8_cells(str) * 8 * s;
}

void nv_text_center(int y, int s, uint32_t rgb, const char *str)
{
    const struct nv_fb *fb = nv_fb();
    nv_text((fb->w - nv_textw(s, str)) / 2, y, s, rgb, str);
}

void nv_text_right(int xr, int y, int s, uint32_t rgb, const char *str)
{
    nv_text(xr - nv_textw(s, str), y, s, rgb, str);
}

void nv_icon(int cx, int cy, int size, uint32_t rgb, unsigned cp)
{
    (void)cx; (void)cy; (void)size; (void)rgb; (void)cp;
}

void nv_backlight(int level) { (void)level; }

int nv_font_scale_percent(void) { return 100; }
void nv_font_scale_set(int pct) { (void)pct; }

/* ---- status bar (not drawn by the simulator) ----------------------------- */

void nv_status_collect(struct nv_status_info *si)
{
    if(si != NULL) {
        memset(si, 0, sizeof(*si));
        si->cap = -1;
        si->wifi_bars = -1;
    }
}

int nv_batt_capacity(void) { return -1; }

void nv_status_bar(const struct nv_status_info *si, uint32_t fg, uint32_t dim)
{
    (void)si; (void)fg; (void)dim;
}

/* Shared status-bar visual helpers (same constants as LinuxViolet's
 * nova-status.c so headers/consumers stay API-compatible on the host). */
unsigned nv_batt_glyph_cp(int cap, int charging)
{
    static const uint32_t bars[7] = {
        0xEBDCu, 0xEBD9u, 0xEBE0u, 0xEBDDu, 0xEBE2u, 0xEBD4u, 0xEBD2u
    };
    if(charging) return 0xE1A3u;
    if(cap < 0) return 0xE1A6u;
    if(cap >= 100) return 0xE1A4u;
    int idx = cap / 15;
    if(idx < 0) idx = 0;
    if(idx > 6) idx = 6;
    return bars[idx];
}

uint32_t nv_batt_color(int cap, int charging, uint32_t normal, int dark)
{
    if(charging) return dark ? 0x4C8DFFu : 0x2663D6u;
    if(cap >= 0 && cap <= 15) return dark ? 0xFF6363u : 0xC83434u;
    if(cap >= 100) return dark ? 0x53D692u : 0x168A58u;
    return normal;
}

uint32_t nv_sb_accent(int dark)
{
    return dark ? 0x4C8DFFu : 0x2663D6u;
}

int nv_read_int(const char *path, int def)
{
    (void)path;
    return def;
}

int nv_read_str(const char *path, char *buf, int len)
{
    (void)path;
    if(buf != NULL && len > 0) buf[0] = 0;
    return -1;
}

/* ---- clipboard history --------------------------------------------------- */

#define CLIP_MAX NV_CLIP_MAX
static int g_clip_count;
static int g_clip_kind[CLIP_MAX];
static char g_clip_payload[CLIP_MAX][1024];

int nv_clip_is_image_path(const char *path)
{
    if(path == NULL) return 0;
    size_t n = strlen(path);
    const char *ext = n > 4 ? path + n - 4 : path;
    return strcmp(ext, ".png") == 0 || strcmp(ext, ".jpg") == 0 ||
           strcmp(ext, ".bmp") == 0;
}

static void clip_push(int kind, const char *value)
{
    if(value == NULL) return;
    if(g_clip_count > 0 && g_clip_kind[0] == kind &&
       strcmp(g_clip_payload[0], value) == 0)
        return; /* identical to the newest entry: dedupe */
    int last = g_clip_count < CLIP_MAX ? g_clip_count : CLIP_MAX - 1;
    for(int i = last; i > 0; i--) {
        g_clip_kind[i] = g_clip_kind[i - 1];
        memcpy(g_clip_payload[i], g_clip_payload[i - 1], sizeof(g_clip_payload[i]));
    }
    g_clip_kind[0] = kind;
    snprintf(g_clip_payload[0], sizeof(g_clip_payload[0]), "%s", value);
    if(g_clip_count < CLIP_MAX) g_clip_count++;
}

int nv_clip_count(void) { return g_clip_count; }

int nv_clip_kind(int idx)
{
    return idx >= 0 && idx < g_clip_count ? g_clip_kind[idx] : -1;
}

int nv_clip_label(int idx, char *out, size_t cap)
{
    if(out == NULL || cap == 0 || idx < 0 || idx >= g_clip_count) return -1;
    snprintf(out, cap, "%s", g_clip_payload[idx]);
    return 0;
}

int nv_clip_text(int idx, char *out, size_t cap)
{
    if(out == NULL || cap == 0 || idx < 0 || idx >= g_clip_count) return -1;
    if(g_clip_kind[idx] != NV_CLIP_TEXT && g_clip_kind[idx] != NV_CLIP_URI)
        return -1;
    snprintf(out, cap, "%s", g_clip_payload[idx]);
    return (int)strlen(g_clip_payload[idx]);
}

int nv_clip_path_count(int idx)
{
    return idx >= 0 && idx < g_clip_count &&
           (g_clip_kind[idx] == NV_CLIP_FILE || g_clip_kind[idx] == NV_CLIP_IMAGE) ? 1 : 0;
}

int nv_clip_paths(int idx, char *out, size_t cap)
{
    if(out == NULL || cap == 0 || idx < 0 || idx >= g_clip_count) return -1;
    if(g_clip_kind[idx] != NV_CLIP_FILE && g_clip_kind[idx] != NV_CLIP_IMAGE)
        return -1;
    snprintf(out, cap, "%s", g_clip_payload[idx]);
    return 0;
}

int nv_clip_latest_text(char *out, size_t cap)
{
    for(int i = 0; i < g_clip_count; i++)
        if(g_clip_kind[i] == NV_CLIP_TEXT) return nv_clip_text(i, out, cap) >= 0 ? 1 : 0;
    return 0;
}

int nv_clip_latest_file_idx(void)
{
    for(int i = 0; i < g_clip_count; i++)
        if(g_clip_kind[i] == NV_CLIP_FILE || g_clip_kind[i] == NV_CLIP_IMAGE) return i;
    return -1;
}

int nv_clip_add_text(const char *text) { clip_push(NV_CLIP_TEXT, text); return 0; }
int nv_clip_add_uri(const char *uri) { clip_push(NV_CLIP_URI, uri); return 0; }

int nv_clip_add_file(const char *path)
{
    clip_push(nv_clip_is_image_path(path) ? NV_CLIP_IMAGE : NV_CLIP_FILE, path);
    return 0;
}

int nv_clip_add_files(const char *const *paths, int n)
{
    if(paths == NULL || n <= 0) return -1;
    return nv_clip_add_file(paths[0]);
}

int nv_clip_remove(int idx)
{
    if(idx < 0 || idx >= g_clip_count) return -1;
    for(int i = idx; i + 1 < g_clip_count; i++) {
        g_clip_kind[i] = g_clip_kind[i + 1];
        memcpy(g_clip_payload[i], g_clip_payload[i + 1], sizeof(g_clip_payload[i]));
    }
    g_clip_count--;
    return 0;
}

void nv_clip_clear(void) { g_clip_count = 0; }
