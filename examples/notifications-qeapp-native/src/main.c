/* Notification Badges — a QEAPP native notification manager.
 *
 * ABI v6 has no launcher-badge or notification API, so this is an in-app
 * manager: an unread badge on the bell, per-category badge counts, and list
 * rows whose unread state can be toggled. Everything is immediate-mode; the
 * app owns the data and redraws from on_input.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

#define CANVAS_W 720
#define CANVAS_H 1560
#define APP_BAR_H 160
#define FILTER_Y 176
#define FILTER_H 64
#define LIST_Y 264
#define LIST_H 1080
#define ROW_H 144
#define CARD_H 128
#define BOTTOM_Y 1372
#define BUTTON_H 64

#define FILTER_ALL 0
#define FILTER_UNREAD 1
#define FILTER_SYSTEM 2

typedef struct {
    char title[32];
    char body[64];
    char category[12];
    char time[8];
    uint16_t color;
    uint8_t unread;
} note_t;

static const note_t g_seed[] = {
    { "Build finished", "nightly arm64 image is ready", "System", "2m",
      QEAF_MD_RGB565(11, 87, 208), 1 },
    { "Mai replied", "the keyboard layout looks correct", "Messages", "8m",
      QEAF_MD_RGB565(30, 142, 62), 1 },
    { "Task due", "review the QEAF parser plan", "Tasks", "22m",
      QEAF_MD_RGB565(245, 127, 23), 1 },
    { "New follower", "Nova User started following you", "Social", "1h",
      QEAF_MD_RGB565(142, 36, 170), 0 },
    { "Package installed", "org.vqeaf.terminal-native", "System", "2h",
      QEAF_MD_RGB565(11, 87, 208), 0 },
    { "Meeting", "standup at 09:30", "Tasks", "3h",
      QEAF_MD_RGB565(245, 127, 23), 0 },
    { "Mai sent a photo", "3 photos in the project chat", "Messages", "4h",
      QEAF_MD_RGB565(30, 142, 62), 0 },
    { "Battery tip", "charge before the next build", "System", "5h",
      QEAF_MD_RGB565(11, 87, 208), 0 },
    { "Reaction", "Kai liked your message", "Social", "1d",
      QEAF_MD_RGB565(142, 36, 170), 1 },
};

#define MAX_NOTES 16
static note_t g_notes[MAX_NOTES];
static int32_t g_note_count;
static int32_t g_filter;
static qeaf_md_list_view_t g_list;

static int32_t g_pressed;
static int32_t g_dragging;
static int32_t g_start_x, g_start_y;
static int32_t g_last_y;

static const qeaf_app_api_v6 *g_api;
static char g_line[128];

static int str_eq(const char *a, const char *b);

static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int32_t value)
{
    char digits[12];
    int32_t n = 0;
    if(value < 0) { *p++ = '-'; value = -value; }
    if(value == 0) { *p++ = '0'; return p; }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

/* The small builder above is only for drawing. Logging uses the API directly. */
static void log_line(const char *a, int32_t value)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, value);
    *p = '\0';
    if(g_api != NULL) g_api->log_utf8(g_line);
}

static void log_line2(const char *a, int32_t value, const char *b, int32_t v2)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, value);
    p = put_str(p, b);
    p = put_int(p, v2);
    *p = '\0';
    if(g_api != NULL) g_api->log_utf8(g_line);
}

static void copy_str(char *dst, const char *src, int32_t cap)
{
    int32_t i = 0;
    while(i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void copy_note(note_t *dst, const note_t *src)
{
    copy_str(dst->title, src->title, (int32_t)sizeof(dst->title));
    copy_str(dst->body, src->body, (int32_t)sizeof(dst->body));
    copy_str(dst->category, src->category, (int32_t)sizeof(dst->category));
    copy_str(dst->time, src->time, (int32_t)sizeof(dst->time));
    dst->color = src->color;
    dst->unread = src->unread;
}

/* ---- model ---------------------------------------------------------------- */
static int32_t unread_count(void)
{
    int32_t n = 0;
    for(int32_t i = 0; i < g_note_count; i++)
        if(g_notes[i].unread) n++;
    return n;
}

static int32_t filter_count(int32_t filter)
{
    if(filter == FILTER_ALL) return g_note_count;
    if(filter == FILTER_UNREAD) return unread_count();
    int32_t n = 0;
    for(int32_t i = 0; i < g_note_count; i++)
        if(g_notes[i].unread && str_eq(g_notes[i].category, "System")) n++;
    return n;
}

static int32_t visible_count(void)
{
    if(g_filter == FILTER_ALL) return g_note_count;
    int32_t n = 0;
    for(int32_t i = 0; i < g_note_count; i++) {
        if(g_filter == FILTER_UNREAD && !g_notes[i].unread) continue;
        if(g_filter == FILTER_SYSTEM &&
           !(g_notes[i].unread && str_eq(g_notes[i].category, "System")))
            continue;
        n++;
    }
    return n;
}

static note_t *note_at_slot(int32_t slot)
{
    int32_t n = 0;
    for(int32_t i = 0; i < g_note_count; i++) {
        if(g_filter == FILTER_UNREAD && !g_notes[i].unread) continue;
        if(g_filter == FILTER_SYSTEM &&
           !(g_notes[i].unread && str_eq(g_notes[i].category, "System")))
            continue;
        if(n++ == slot) return &g_notes[i];
    }
    return NULL;
}

/* ---- text helper ---------------------------------------------------------- */
static int str_eq(const char *a, const char *b)
{
    while(*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

/* ---- badges --------------------------------------------------------------- */
static void draw_badge(const qeaf_app_api_v6 *api, int x, int y, int32_t count)
{
    if(api == NULL || count <= 0 || api->fill_rounded_rect == NULL) return;
    char buf[8];
    char *p = buf;
    if(count > 99) { p = put_str(p, "99+"); }
    else { p = put_int(p, count); }
    *p = '\0';
    int w = count > 99 ? 64 : 44;
    (void)api->fill_rounded_rect(x - w / 2, y - 20, w, 40, 20,
                                 QEAF_MD_ERROR);
    qeaf_md_text_centered(api, x - w / 2, y - 20, w, 40, buf,
                          QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_BOLD,
                          QEAF_MD_ON_PRIMARY, QEAF_MD_ERROR);
}

static void draw_bell(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->fill_rounded_rect == NULL) return;
    uint16_t ink = QEAF_MD_ON_PRIMARY;
    (void)api->fill_rounded_rect(616, 48, 44, 44, 22, ink);
    (void)api->fill_rounded_rect(624, 34, 28, 28, 14, ink);
    (void)api->fill_rounded_rect(626, 86, 24, 12, 6, ink);
    (void)api->fill_rounded_rect(630, 50, 16, 22, 8, QEAF_MD_PRIMARY);
    draw_badge(api, 660, 36, unread_count());
}

/* ---- filter chips --------------------------------------------------------- */
static void draw_chip(const qeaf_app_api_v6 *api, int x, int y, int w,
                      const char *label, int32_t count, int selected)
{
    uint16_t bg = selected ? QEAF_MD_PRIMARY : QEAF_MD_SURFACE_VARIANT;
    uint16_t fg = selected ? QEAF_MD_ON_PRIMARY : QEAF_MD_ON_SURFACE;
    (void)api->fill_rounded_rect(x, y, w, FILTER_H, QEAF_MD_RADIUS_PILL, bg);
    qeaf_md_text(api, x + 20, y + 20, label, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_BOLD, fg, bg);
    if(count > 0) {
        char buf[8];
        char *p = put_int(buf, count);
        *p = '\0';
        (void)api->fill_rounded_rect(x + w - 64, y + 14, 44, 36, 18,
                                     selected ? QEAF_MD_ON_PRIMARY
                                              : QEAF_MD_PRIMARY_CONTAINER);
        qeaf_md_text_centered(api, x + w - 64, y + 14, 44, 36, buf,
                              QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_BOLD,
                              selected ? QEAF_MD_PRIMARY : QEAF_MD_ON_SURFACE,
                              selected ? QEAF_MD_ON_PRIMARY
                                       : QEAF_MD_PRIMARY_CONTAINER);
    }
}

/* ---- list ----------------------------------------------------------------- */
static int32_t row_top(int32_t slot)
{
    return LIST_Y + slot * ROW_H - g_list.offset;
}

static void draw_row(const qeaf_app_api_v6 *api, int32_t slot)
{
    note_t *note = note_at_slot(slot);
    if(note == NULL) return;
    int y = row_top(slot);
    if(y + CARD_H < LIST_Y || y > LIST_Y + LIST_H) return;

    qeaf_md_card(api, 24, y, 672, CARD_H, QEAF_MD_RADIUS_MD,
                 QEAF_ELEVATION_LOW, QEAF_MD_SURFACE);
    if(note->unread)
        (void)api->fill_rounded_rect(24, y, 8, CARD_H, 4, QEAF_MD_PRIMARY);

    (void)api->fill_rounded_rect(52, y + 28, 64, 64, 32, note->color);
    char letter[2] = { note->category[0], 0 };
    qeaf_md_text_centered(api, 52, y + 28, 64, 64, letter,
                          QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
                          QEAF_MD_ON_PRIMARY, note->color);

    qeaf_md_text(api, 136, y + 18, note->title, QEAF_TEXT_SIZE_LABEL,
                 QEAF_TEXT_WEIGHT_BOLD,
                 note->unread ? QEAF_MD_ON_SURFACE : QEAF_MD_ON_VARIANT,
                 QEAF_MD_SURFACE);
    qeaf_md_text(api, 136, y + 54, note->body, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                 QEAF_MD_SURFACE);
    qeaf_md_text(api, 136, y + 88, note->category, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, note->color, QEAF_MD_SURFACE);
    qeaf_md_text(api, 596, y + 18, note->time, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                 QEAF_MD_SURFACE);
    if(note->unread)
        (void)api->fill_rounded_rect(660, y + 70, 16, 16, 8,
                                     QEAF_MD_ERROR);
}

/* ---- drawing -------------------------------------------------------------- */
static void draw_all(void)
{
    const qeaf_app_api_v6 *api = g_api;
    if(api == NULL) return;

    (void)api->fill_rounded_rect(0, 0, CANVAS_W, CANVAS_H, 0,
                                 QEAF_MD_BACKGROUND);
    qeaf_md_app_bar(api, APP_BAR_H, "Notifications", NULL);

    char sub[48];
    char *p = put_int(sub, unread_count());
    p = put_str(p, " unread / ");
    p = put_int(p, g_note_count);
    p = put_str(p, " total");
    *p = '\0';
    qeaf_md_text(api, QEAF_MD_SPACE_4, 92, sub, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_PRIMARY,
                 QEAF_MD_PRIMARY);
    draw_bell(api);

    g_list.view_h = LIST_H;
    g_list.content_h = visible_count() * ROW_H;
    qeaf_md_list_clamp(&g_list);

    draw_chip(api, 24, FILTER_Y, 190, "All", g_note_count,
              g_filter == FILTER_ALL);
    draw_chip(api, 228, FILTER_Y, 230, "Unread", unread_count(),
              g_filter == FILTER_UNREAD);
    draw_chip(api, 472, FILTER_Y, 224, "System", filter_count(FILTER_SYSTEM),
              g_filter == FILTER_SYSTEM);

    int32_t count = visible_count();
    if(count == 0) {
        qeaf_md_text(api, 72, 700, "No notifications", QEAF_TEXT_SIZE_BODY,
                     QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                     QEAF_MD_BACKGROUND);
    } else {
        for(int32_t i = 0; i < count; i++) draw_row(api, i);
    }
    qeaf_md_scrollbar(api, &g_list, 700, LIST_Y, LIST_H);

    qeaf_md_button(api, 24, BOTTOM_Y, 320, BUTTON_H, "Mark all read", 1,
                   QEAF_MD_ON_PRIMARY, QEAF_MD_PRIMARY);
    qeaf_md_button(api, 368, BOTTOM_Y, 328, BUTTON_H, "Clear read", 0,
                   QEAF_MD_ON_SURFACE, QEAF_MD_SURFACE_VARIANT);
}

/* ---- actions -------------------------------------------------------------- */
static void mark_all_read(void)
{
    for(int32_t i = 0; i < g_note_count; i++) g_notes[i].unread = 0;
    g_filter = FILTER_ALL;
    log_line("notifications: unread=", unread_count());
}

static void clear_read(void)
{
    int32_t out = 0;
    for(int32_t i = 0; i < g_note_count; i++) {
        if(g_notes[i].unread) copy_note(&g_notes[out++], &g_notes[i]);
    }
    g_note_count = out;
    g_filter = FILTER_ALL;
    g_list.offset = 0;
    log_line("notifications: cleared, remaining=", g_note_count);
}

static void toggle_row(int32_t slot)
{
    note_t *note = note_at_slot(slot);
    if(note == NULL) return;
    note->unread = note->unread ? 0 : 1;
    log_line2("notifications: row=", slot, " unread=", unread_count());
}

static void set_filter(int32_t filter)
{
    g_filter = filter;
    g_list.offset = 0;
    log_line("notifications: filter=", filter);
}

static void handle_tap(int x, int y)
{
    if(y >= BOTTOM_Y && y <= BOTTOM_Y + BUTTON_H) {
        if(x >= 24 && x < 344) mark_all_read();
        else if(x >= 368 && x < 696) clear_read();
        return;
    }
    if(y >= FILTER_Y && y <= FILTER_Y + FILTER_H) {
        if(x >= 24 && x < 214) set_filter(FILTER_ALL);
        else if(x >= 228 && x < 458) set_filter(FILTER_UNREAD);
        else if(x >= 472 && x < 696) set_filter(FILTER_SYSTEM);
        return;
    }
    if(y >= LIST_Y && y <= LIST_Y + LIST_H) {
        int32_t slot = (y - LIST_Y + g_list.offset) / ROW_H;
        if(slot >= 0 && slot < visible_count()) {
            int32_t row_y = row_top(slot);
            if(y >= row_y && y < row_y + CARD_H) toggle_row(slot);
        }
    }
}

/* ---- lifecycle ------------------------------------------------------------ */
void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_api = api;
    api->log_utf8("notifications: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_note_count = (int32_t)(sizeof(g_seed) / sizeof(g_seed[0]));
    for(int32_t i = 0; i < g_note_count; i++) copy_note(&g_notes[i], &g_seed[i]);
    g_filter = FILTER_ALL;
    g_list.offset = 0;
    g_pressed = 0;
    g_dragging = 0;
    g_api->log_utf8("notifications: start");
    log_line("notifications: unread=", unread_count());
    draw_all();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;

    if(event->pressed) {
        if(!g_pressed) {
            g_pressed = 1;
            g_start_x = event->x;
            g_start_y = event->y;
            g_last_y = event->y;
            g_dragging = 0;
        } else {
            int dy = event->y - g_last_y;
            if(!g_dragging && event->y >= LIST_Y &&
               event->y <= LIST_Y + LIST_H &&
               (dy > 20 || dy < -20)) {
                g_dragging = 1;
            }
            if(g_dragging) qeaf_md_list_scroll(&g_list, -dy);
            g_last_y = event->y;
        }
        draw_all();
        return;
    }

    if(g_pressed) {
        if(!g_dragging) handle_tap(g_start_x, g_start_y);
        g_pressed = 0;
        g_dragging = 0;
        draw_all();
    }
}

int pause(void *handle)
{
    (void)handle;
    g_pressed = 0;
    g_dragging = 0;
    if(g_api) g_api->log_utf8("notifications: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_api) g_api->log_utf8("notifications: resume");
    draw_all();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    if(g_api) {
        g_api->log_utf8("notifications: stop");
        log_line("notifications: final unread=", unread_count());
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}
