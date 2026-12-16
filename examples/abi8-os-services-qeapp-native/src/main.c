/* ABI v8 acceptance probe: shared OS clipboard, system IME contract and font
 * scale. Runs headless on LinuxViolet qeaf-run-host:
 *   - clipboard: clear, empty peek, add text (two entries + dedup), add URI,
 *     peek by kind, count, invalid file rejected;
 *   - IME: headless host has no overlay so qeaf_ime_request must return -1;
 *   - font scale: 85..150 from the OS setting (100 when absent).
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_os_services.h"

static const qeaf_app_api_v6 *g_api;
static char g_line[192];

static char *put_str(char *p, const char *s)
{
    while(*s) *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    if(v < 0) {
        *p++ = '-';
        v = -v;
    }
    if(v == 0) {
        *p++ = '0';
        return p;
    }
    while(v > 0 && n < 12) {
        digits[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void log_line(const char *a, int value, const char *b)
{
    char *p = g_line;
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    p = put_str(p, a);
    p = put_int(p, value);
    if(b != NULL) p = put_str(p, b);
    *p = 0;
    g_api->log_utf8(g_line);
}

static void log_kv(const char *label, int value, const char *text)
{
    char *p = g_line;
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    p = put_str(p, label);
    p = put_int(p, value);
    if(text != NULL) {
        *p++ = ' ';
        p = put_str(p, text);
    }
    *p = 0;
    g_api->log_utf8(g_line);
}

static void run_clipboard(void)
{
    char buf[160];
    int r;

    qeaf_clip_clear(g_api);
    log_line("V8-CLIP-EMPTY ", qeaf_clip_peek(g_api, QEAF_CLIP_TEXT, buf,
                                             sizeof(buf)), NULL);
    log_line("V8-CLIP-COUNT0 ", qeaf_clip_count(g_api), NULL);

    r = qeaf_clip_set_text(g_api, "first entry");
    log_line("V8-CLIP-TEXT1 ", r, NULL);
    r = qeaf_clip_set_text(g_api, "second entry");
    log_line("V8-CLIP-TEXT2 ", r, NULL);
    /* Same content again moves to front instead of duplicating. */
    r = qeaf_clip_set_text(g_api, "first entry");
    log_line("V8-CLIP-DEDUP ", r, NULL);
    log_line("V8-CLIP-COUNT ", qeaf_clip_count(g_api), NULL);

    r = qeaf_clip_set_uri(g_api, "https://example.com/page");
    log_line("V8-CLIP-URI-SET ", r, NULL);
    log_line("V8-CLIP-COUNT3 ", qeaf_clip_count(g_api), NULL);

    buf[0] = 0;
    r = qeaf_clip_peek(g_api, QEAF_CLIP_TEXT, buf, sizeof(buf));
    log_kv("V8-CLIP-PEEK-TEXT ", r, buf);
    buf[0] = 0;
    r = qeaf_clip_peek(g_api, QEAF_CLIP_URI, buf, sizeof(buf));
    log_kv("V8-CLIP-PEEK-URI ", r, buf);
    buf[0] = 0;
    r = qeaf_clip_peek(g_api, 0, buf, sizeof(buf));
    log_kv("V8-CLIP-PEEK-ANY ", r, buf);
    buf[0] = 0;
    r = qeaf_clip_peek(g_api, QEAF_CLIP_FILE, buf, sizeof(buf));
    log_line("V8-CLIP-PEEK-FILE ", r, NULL);

    /* File clipboard requires storage.read and an existing regular file. */
    log_line("V8-CLIP-BADFILE ", qeaf_clip_set_file(g_api, "no-such.qep"),
             NULL);
    log_line("V8-CLIP-EMPTYTEXT ", qeaf_clip_set_text(g_api, ""), NULL);
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || qeaf_api_v8(api) == NULL) return NULL;
    g_api = api;
    return (void *)&g_api;
}

int start(void *handle)
{
    (void)handle;
    int font = qeaf_font_scale_percent(g_api);
    log_line("V8-CREATE abi=8 font=", font, NULL);
    if(font < 85 || font > 150) log_line("V8-BAD-FONT ", font, NULL);
    run_clipboard();
    /* Headless host disables the IME overlay, so the request must fail. */
    log_line("V8-IME-HEADLESS ", qeaf_ime_request(g_api, QEAF_IME_TEXT, ""),
             NULL);
    log_line("V8-START ", 1, NULL);
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    qeaf_clip_clear(g_api);
    log_line("V8-STOP ", 1, NULL);
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    (void)event;
}
