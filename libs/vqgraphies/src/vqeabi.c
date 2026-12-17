/**
 * @file vqeabi.c
 * @brief VQEAF ABI bridge: retained-mode VQE surface on the QEAF call table.
 *
 * Kept free of libc shims and VQGraphies component layers so it compiles both
 * freestanding (inside a .qen with vqeabi_rt.c) and hosted (unit tests with
 * mock qeaf_app_api_v8/v9 tables).
 */

#include "vqeabi/vqeabi.h"

#include "vqeabi/qeaf_api.h"
#include "vqeabi/qeaf_native_abi.h"

#include <stdlib.h>
#include <string.h>

/*============================================================================
 * ABI TABLE HELPERS
 *===========================================================================*/

static const qeaf_app_api_v6 *api_v6(const vqeabi_bridge_t *b)
{
    if(!b || !b->api) return NULL;
    return (const qeaf_app_api_v6 *)b->api;
}

static const qeaf_app_api_v7 *api_v7(const vqeabi_bridge_t *b)
{
    if(!vqeabi_has_v7(b)) return NULL;
    return (const qeaf_app_api_v7 *)b->api;
}

static const qeaf_app_api_v8 *api_v8(const vqeabi_bridge_t *b)
{
    if(!vqeabi_has_v8(b)) return NULL;
    return (const qeaf_app_api_v8 *)b->api;
}

static const qeaf_app_api_v9 *api_v9(const vqeabi_bridge_t *b)
{
    if(!vqeabi_has_v9(b)) return NULL;
    return (const qeaf_app_api_v9 *)b->api;
}

uint32_t vqeabi_abi_version(const vqeabi_bridge_t *b)
{
    return b ? b->abi_version : 0u;
}

bool vqeabi_has_v7(const vqeabi_bridge_t *b)
{
    if(!b || !b->api) return false;
    return b->abi_version >= VQEAF_APP_API_V7_VERSION &&
           b->api_size >= (uint32_t)sizeof(qeaf_app_api_v7);
}

bool vqeabi_has_v8(const vqeabi_bridge_t *b)
{
    if(!b || !b->api) return false;
    return b->abi_version >= VQEAF_APP_API_V8_VERSION &&
           b->api_size >= (uint32_t)sizeof(qeaf_app_api_v8);
}

bool vqeabi_has_v9(const vqeabi_bridge_t *b)
{
    if(!b || !b->api) return false;
    return b->abi_version >= VQEAF_APP_API_V9_VERSION &&
           b->api_size >= (uint32_t)sizeof(qeaf_app_api_v9);
}

int32_t vqeabi_width(const vqeabi_bridge_t *b)  { return b ? b->width : 0; }
int32_t vqeabi_height(const vqeabi_bridge_t *b) { return b ? b->height : 0; }

vqe_display_t *vqeabi_display(vqeabi_bridge_t *b)
{
    return b ? b->display : NULL;
}

/*============================================================================
 * LIFECYCLE
 *===========================================================================*/

int vqeabi_init(vqeabi_bridge_t *b, const void *api, int32_t width,
                int32_t height)
{
    if(!b || !api || width <= 0 || height <= 0) return -1;
    if(width > 4096 || height > 4096) return -1;

    const uint32_t *head = (const uint32_t *)api;
    uint32_t size = head[0];
    uint32_t version = head[1];

    if(version < VQEABI_ABI_MIN || version > VQEABI_ABI_MAX) return -1;
    if(size < (uint32_t)sizeof(qeaf_app_api_v6)) return -1;
    if(version >= VQEAF_APP_API_V7_VERSION &&
       size < (uint32_t)sizeof(qeaf_app_api_v7)) return -1;
    if(version >= VQEAF_APP_API_V8_VERSION &&
       size < (uint32_t)sizeof(qeaf_app_api_v8)) return -1;
    if(version >= VQEAF_APP_API_V9_VERSION &&
       size < (uint32_t)sizeof(qeaf_app_api_v9)) return -1;

    const qeaf_app_api_v6 *table = (const qeaf_app_api_v6 *)api;
    if(table->blit_pixels == NULL) return -1;

    memset(b, 0, sizeof(*b));
    b->api = api;
    b->abi_version = version;
    b->api_size = size;
    b->width = width;
    b->height = height;
    b->band_rows = VQEABI_BAND_ROWS;
    if(b->band_rows < 1) b->band_rows = 1;
    if(b->band_rows > height) b->band_rows = height;

    size_t pixels = (size_t)width * (size_t)height;
    if(pixels / (size_t)width != (size_t)height) return -1;

    b->fb = (uint32_t *)malloc(pixels * sizeof(uint32_t));
    if(!b->fb) return -1;
    memset(b->fb, 0, pixels * sizeof(uint32_t));

    b->band = (uint16_t *)malloc((size_t)width * (size_t)b->band_rows *
                                 sizeof(uint16_t));
    if(!b->band) {
        free(b->fb);
        memset(b, 0, sizeof(*b));
        return -1;
    }

    b->display = vqe_display_create(width, height, b->fb);
    if(!b->display) {
        free(b->band);
        free(b->fb);
        memset(b, 0, sizeof(*b));
        return -1;
    }
    return 0;
}

void vqeabi_shutdown(vqeabi_bridge_t *b)
{
    if(!b) return;
    if(b->display) vqe_display_free(b->display);
    if(b->font_data) {
        const qeaf_app_api_v6 *table = api_v6(b);
        if(table && table->free) table->free(b->font_data);
        b->font_data = NULL;
        b->font_size = 0;
    }
    free(b->band);
    free(b->fb);
    memset(b, 0, sizeof(*b));
}

int vqeabi_set_root(vqeabi_bridge_t *b, vqe_node_t *root)
{
    if(!b || !b->display) return -1;
    b->root = root;
    vqe_display_set_root(b->display, root);
    vqeabi_invalidate(b);
    return 0;
}

/*============================================================================
 * RENDERING
 *===========================================================================*/

void vqeabi_invalidate(vqeabi_bridge_t *b)
{
    if(b) b->flags |= VQEABI_FLAG_DIRTY;
}

bool vqeabi_needs_redraw(const vqeabi_bridge_t *b)
{
    return b && (b->flags & VQEABI_FLAG_DIRTY) != 0;
}

void vqeabi_present(vqeabi_bridge_t *b)
{
    const qeaf_app_api_v6 *table = api_v6(b);
    if(!table || !table->blit_pixels || !b->fb || !b->band) return;
    if(b->width <= 0 || b->height <= 0) return;

    int32_t y = 0;
    while(y < b->height) {
        int32_t rows = b->height - y;
        if(rows > b->band_rows) rows = b->band_rows;

        const uint32_t *src = b->fb + (size_t)y * (size_t)b->width;
        size_t count = (size_t)b->width * (size_t)rows;
        for(size_t i = 0; i < count; i++) {
            uint32_t c = src[i];
            uint16_t r = (uint16_t)((c >> 8) & 0xF800u);
            uint16_t g = (uint16_t)((c >> 5) & 0x07E0u);
            uint16_t bl = (uint16_t)((c >> 3) & 0x001Fu);
            b->band[i] = (uint16_t)(r | g | bl);
        }
        if(table->blit_pixels(0, y, b->width, rows, b->width, b->band) != 0)
            break;
        y += rows;
    }
}

void vqeabi_refresh(vqeabi_bridge_t *b)
{
    if(!b || !b->display) return;
    vqe_display_refresh(b->display);
    vqeabi_present(b);
    b->flags &= ~VQEABI_FLAG_DIRTY;
    b->frames++;
}

/*============================================================================
 * INPUT
 *===========================================================================*/

bool vqeabi_touch(vqeabi_bridge_t *b, int32_t x, int32_t y, bool down)
{
    if(!b || !b->display) return false;
    bool handled;
    if(down) {
        b->pointer_down = 1;
        b->pointer_x = x;
        b->pointer_y = y;
        handled = vqe_input_pointer(b->display, x, y, true);
        /* Press may change focus or pressed visuals even when no node claims
         * it, so always repaint on the next frame. */
        vqeabi_invalidate(b);
    } else {
        b->pointer_down = 0;
        b->pointer_x = x;
        b->pointer_y = y;
        handled = vqe_input_pointer(b->display, x, y, false);
        /* Release is what fires on_tap and commits slider/switch values. */
        vqeabi_invalidate(b);
    }
    return handled;
}

bool vqeabi_move(vqeabi_bridge_t *b, int32_t x, int32_t y)
{
    if(!b || !b->display || !b->pointer_down) return false;
    b->pointer_x = x;
    b->pointer_y = y;
    bool handled = vqe_input_move(b->display, x, y);
    if(handled) vqeabi_invalidate(b);
    return handled;
}

bool vqeabi_key(vqeabi_bridge_t *b, uint32_t codepoint)
{
    if(!b || !b->display || codepoint == 0) return false;
    bool handled = vqe_input_key(b->display, codepoint);
    if(handled) vqeabi_invalidate(b);
    return handled;
}

bool vqeabi_backspace(vqeabi_bridge_t *b)
{
    if(!b || !b->display) return false;
    bool handled = vqe_input_backspace(b->display);
    if(handled) vqeabi_invalidate(b);
    return handled;
}

void vqeabi_blur(vqeabi_bridge_t *b)
{
    if(!b || !b->display) return;
    vqe_input_blur(b->display);
    vqeabi_invalidate(b);
}

static uint32_t utf8_next(const unsigned char **pp)
{
    const unsigned char *p = *pp;
    uint32_t cp = 0;
    unsigned char c = *p;
    if(c < 0x80u) {
        *pp = p + 1;
        return c;
    }
    if((c & 0xE0u) == 0xC0u) {
        if((p[1] & 0xC0u) != 0x80u) { *pp = p + 1; return 0xFFFDu; }
        cp = ((uint32_t)(c & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
        *pp = p + 2;
        return cp;
    }
    if((c & 0xF0u) == 0xE0u) {
        if((p[1] & 0xC0u) != 0x80u || (p[2] & 0xC0u) != 0x80u) {
            *pp = p + 1;
            return 0xFFFDu;
        }
        cp = ((uint32_t)(c & 0x0Fu) << 12) |
             ((uint32_t)(p[1] & 0x3Fu) << 6) | (uint32_t)(p[2] & 0x3Fu);
        *pp = p + 3;
        return cp;
    }
    if((c & 0xF8u) == 0xF0u) {
        if((p[1] & 0xC0u) != 0x80u || (p[2] & 0xC0u) != 0x80u ||
           (p[3] & 0xC0u) != 0x80u) {
            *pp = p + 1;
            return 0xFFFDu;
        }
        cp = ((uint32_t)(c & 0x07u) << 18) |
             ((uint32_t)(p[1] & 0x3Fu) << 12) |
             ((uint32_t)(p[2] & 0x3Fu) << 6) | (uint32_t)(p[3] & 0x3Fu);
        *pp = p + 4;
        return cp;
    }
    *pp = p + 1;
    return 0xFFFDu;
}

int vqeabi_type(vqeabi_bridge_t *b, const char *utf8)
{
    if(!b || !b->display || !utf8) return 0;
    int accepted = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    while(*p) {
        uint32_t cp = utf8_next(&p);
        if(cp && vqeabi_key(b, cp)) accepted++;
    }
    return accepted;
}

/* Linux input-event codes (the values QEAF_INPUT_KEY carries). */
#define VK_ESC        1u
#define VK_BACKSPACE  14u
#define VK_TAB        15u
#define VK_ENTER      28u
#define VK_LEFT       105u
#define VK_RIGHT      106u
#define VK_UP         103u
#define VK_DOWN       108u
#define VK_DELETE     111u
#define VK_LEFTSHIFT  42u
#define VK_RIGHTSHIFT 54u
#define VK_BACK       158u

typedef struct {
    uint8_t code;
    char plain;
    char shifted;
} abi_key_t;

/* US layout, codes 2..57; a compact 48-entry table in .rodata. */
static const abi_key_t KEY_TABLE[] = {
    {30, 'a', 'A'}, {48, 'b', 'B'}, {46, 'c', 'C'}, {32, 'd', 'D'},
    {18, 'e', 'E'}, {33, 'f', 'F'}, {34, 'g', 'G'}, {35, 'h', 'H'},
    {23, 'i', 'I'}, {36, 'j', 'J'}, {37, 'k', 'K'}, {38, 'l', 'L'},
    {50, 'm', 'M'}, {49, 'n', 'N'}, {24, 'o', 'O'}, {25, 'p', 'P'},
    {16, 'q', 'Q'}, {19, 'r', 'R'}, {31, 's', 'S'}, {20, 't', 'T'},
    {22, 'u', 'U'}, {47, 'v', 'V'}, {17, 'w', 'W'}, {45, 'x', 'X'},
    {21, 'y', 'Y'}, {44, 'z', 'Z'},
    {2, '1', '!'}, {3, '2', '@'}, {4, '3', '#'}, {5, '4', '$'},
    {6, '5', '%'}, {7, '6', '^'}, {8, '7', '&'}, {9, '8', '*'},
    {10, '9', '('}, {11, '0', ')'},
    {12, '-', '_'}, {13, '=', '+'}, {26, '[', '{'}, {27, ']', '}'},
    {43, '\\', '|'}, {39, ';', ':'}, {40, '\'', '"'}, {41, '`', '~'},
    {51, ',', '<'}, {52, '.', '>'}, {53, '/', '?'}, {57, ' ', ' '},
    {0, 0, 0}
};

static char key_char(uint32_t code, int shift)
{
    if(code == 0 || code > 255u) return 0;
    for(int i = 0; KEY_TABLE[i].code != 0; i++) {
        if(KEY_TABLE[i].code == (uint8_t)code)
            return shift ? KEY_TABLE[i].shifted : KEY_TABLE[i].plain;
    }
    return 0;
}

static bool key_event(vqeabi_bridge_t *b, uint32_t code, bool pressed)
{
    if(!b || !b->display) return false;

    if(code == VK_LEFTSHIFT || code == VK_RIGHTSHIFT) {
        if(pressed) b->shift = 1;
        /* Releasing either shift clears it; the host sends no combined state. */
        else b->shift = 0;
        return false;
    }
    if(!pressed) return false;

    vqe_display_t *d = b->display;
    bool handled = false;
    switch(code) {
    case VK_BACKSPACE:
    case VK_DELETE:
        handled = vqe_input_backspace(d);
        break;
    case VK_TAB:
    case VK_DOWN:
        handled = vqe_input_focus_next(d);
        break;
    case VK_UP:
        handled = vqe_input_focus_prev(d);
        break;
    case VK_ENTER:
        handled = vqe_input_focus_activate(d);
        break;
    case VK_LEFT:
        handled = vqe_input_cursor(d, -1);
        break;
    case VK_RIGHT:
        handled = vqe_input_cursor(d, 1);
        break;
    case VK_ESC:
    case VK_BACK:
        vqe_input_blur(d);
        vqeabi_invalidate(b);
        return true;
    default: {
        char ch = key_char(code, b->shift != 0);
        if(ch) return vqeabi_key(b, (uint32_t)(unsigned char)ch);
        return false;
    }
    }
    if(handled) vqeabi_invalidate(b);
    return handled;
}

bool vqeabi_input(vqeabi_bridge_t *b, const void *event)
{
    if(!b || !event) return false;
    qeaf_input_event_t ev;
    memcpy(&ev, event, sizeof(ev));

    if(ev.type == QEAF_INPUT_TOUCH) {
        if(ev.pressed) {
            if(!b->pointer_down) return vqeabi_touch(b, ev.x, ev.y, true);
            return vqeabi_move(b, ev.x, ev.y);
        }
        return vqeabi_touch(b, ev.x, ev.y, false);
    }
    if(ev.type == QEAF_INPUT_KEY)
        return key_event(b, ev.code, ev.pressed != 0u);
    return false;
}

/*============================================================================
 * TIME
 *===========================================================================*/

bool vqeabi_tick(vqeabi_bridge_t *b, uint64_t now_ms, uint32_t dt_ms)
{
    if(!b || !b->display) return false;

    b->last_ms = now_ms;
    if(dt_ms > 0u) vqe_tick(dt_ms);

    /* v8: an active system IME is polled once per tick and its committed text
     * is typed into whichever textarea holds focus. */
    if((b->flags & VQEABI_FLAG_IME) && vqeabi_has_v8(b)) {
        char buf[128];
        int polled = vqeabi_ime_poll(b, buf, sizeof(buf));
        if(polled == 1) {
            vqeabi_type(b, buf);
            b->flags &= ~VQEABI_FLAG_IME;
        } else if(polled < 0) {
            b->flags &= ~VQEABI_FLAG_IME;
        }
    }

    bool need = (b->flags & VQEABI_FLAG_DIRTY) != 0 || vqe_anim_active();
    if(!need) return false;
    vqeabi_refresh(b);
    return true;
}

uint64_t vqeabi_now_ms(const vqeabi_bridge_t *b)
{
    return b ? b->last_ms : 0u;
}

/*============================================================================
 * HOST SERVICES
 *===========================================================================*/

void vqeabi_log(const vqeabi_bridge_t *b, const char *message)
{
    const qeaf_app_api_v6 *table = api_v6(b);
    if(table && table->log_utf8 && message) table->log_utf8(message);
}

int vqeabi_read_file(const vqeabi_bridge_t *b, const char *path, void **out,
                     size_t *size)
{
    const qeaf_app_api_v6 *table = api_v6(b);
    if(!table || !table->read_file || !path || !out || !size) return -1;
    return table->read_file(path, out, size);
}

void vqeabi_free(const vqeabi_bridge_t *b, void *ptr)
{
    const qeaf_app_api_v6 *table = api_v6(b);
    if(table && table->free && ptr) table->free(ptr);
}

int vqeabi_write_file(const vqeabi_bridge_t *b, const char *path,
                      const void *data, size_t size)
{
    const qeaf_app_api_v7 *table = api_v7(b);
    if(!table || !table->write_file) return -1;
    return table->write_file(path, data, size);
}

int vqeabi_list_dir(const vqeabi_bridge_t *b, const char *path, char *buffer,
                    uint32_t capacity)
{
    const qeaf_app_api_v7 *table = api_v7(b);
    if(!table || !table->list_dir) return -1;
    return table->list_dir(path, buffer, capacity);
}

int vqeabi_remove_file(const vqeabi_bridge_t *b, const char *path)
{
    const qeaf_app_api_v7 *table = api_v7(b);
    if(!table || !table->remove_file) return -1;
    return table->remove_file(path);
}

int vqeabi_clipboard_set_text(const vqeabi_bridge_t *b, const char *text)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(!table || !table->clip_set_text || !text) return -1;
    return table->clip_set_text(text);
}

int vqeabi_clipboard_peek_text(const vqeabi_bridge_t *b, char *out, size_t cap)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(!table || !table->clip_peek || !out || cap == 0) return -1;
    return table->clip_peek((int)QEAF_CLIP_TEXT, out, cap);
}

int vqeabi_ime_request(vqeabi_bridge_t *b, int kind, const char *initial)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(!table || !table->ime_request) return -1;
    qeaf_ime_kind_t k = QEAF_IME_TEXT;
    if(kind == VQEABI_IME_NUMERIC) k = QEAF_IME_NUMERIC;
    else if(kind == VQEABI_IME_PASSWORD) k = QEAF_IME_PASSWORD;
    int id = table->ime_request(k, initial);
    if(id > 0) b->flags |= VQEABI_FLAG_IME;
    return id;
}

int vqeabi_ime_poll(vqeabi_bridge_t *b, char *out, size_t cap)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(!table || !table->ime_poll || !out || cap == 0) return -1;
    /* Host contract: 0 pending, 1 done (UTF-8 in out), -1 cancelled/error. */
    return table->ime_poll(out, cap);
}

void vqeabi_ime_cancel(vqeabi_bridge_t *b)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(b) b->flags &= ~VQEABI_FLAG_IME;
    if(table && table->ime_cancel) table->ime_cancel();
}

int vqeabi_font_scale_percent(const vqeabi_bridge_t *b)
{
    const qeaf_app_api_v8 *table = api_v8(b);
    if(!table || !table->font_scale_percent) return 100;
    int pct = table->font_scale_percent();
    if(pct < 50 || pct > 200) return 100;
    return pct;
}

/* ---- ABI v9: host-brokered internet connectivity --------------------- */

int vqeabi_net_resolve(const vqeabi_bridge_t *b, const char *host,
                       char *out, size_t cap)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_resolve || !host || !out || cap == 0)
        return QEAF_NET_ERR_GENERIC;
    return table->net_resolve(host, out, cap);
}

int vqeabi_net_open(const vqeabi_bridge_t *b, int kind, const char *host,
                    uint16_t port)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_open) return QEAF_NET_ERR_GENERIC;
    if(kind != VQEABI_NET_TCP && kind != VQEABI_NET_UDP)
        return QEAF_NET_ERR_GENERIC;
    return table->net_open(kind, host, port);
}

int vqeabi_net_state(const vqeabi_bridge_t *b, int sock)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_state) return QEAF_NET_ERR_GENERIC;
    return table->net_state(sock);
}

int vqeabi_net_send(const vqeabi_bridge_t *b, int sock, const void *data,
                    size_t len)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_send) return QEAF_NET_ERR_GENERIC;
    return table->net_send(sock, data, len);
}

int vqeabi_net_recv(const vqeabi_bridge_t *b, int sock, void *buffer,
                    size_t cap)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_recv) return QEAF_NET_ERR_GENERIC;
    return table->net_recv(sock, buffer, cap);
}

int vqeabi_net_close(const vqeabi_bridge_t *b, int sock)
{
    const qeaf_app_api_v9 *table = api_v9(b);
    if(!table || !table->net_close) return QEAF_NET_ERR_GENERIC;
    return table->net_close(sock);
}
