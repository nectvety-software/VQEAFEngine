/* ABI v7 acceptance probe: timer + app-private storage.
 *
 * This sample intentionally uses only the new surface:
 *   - manifest abi_version 7, import qeaf_app_api_v7;
 *   - on_tick(handle, now_ms, dt_ms) from the runtime;
 *   - qeaf_time.h fixed-step accumulator;
 *   - qeaf_storage.h write/read/list plus a rejected "../escape" path.
 *
 * It is the v7 counterpart to the v6 samples: qeaf-sim cannot execute it yet
 * (its source tree is gone), so the tests run it on LinuxViolet qeaf-run-host.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_storage.h"
#include "qeaf_time.h"

#define CANVAS_W 720
#define CANVAS_H 1560

typedef struct {
    const qeaf_app_api_v7 *api;
    qeaf_time_steps_t clock;
    int32_t ticks;
    int32_t storage_ok;
    char line[160];
} probe_t;

static probe_t g_probe;

static char *put_str(char *p, const char *text)
{
    while(*text != 0) *p++ = *text++;
    return p;
}

static char *put_int(char *p, int32_t value)
{
    char digits[12];
    int32_t n = 0;
    if(value < 0) {
        *p++ = '-';
        value = -value;
    }
    if(value == 0) {
        *p++ = '0';
        return p;
    }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void log_text(const char *text)
{
    if(g_probe.api != 0) g_probe.api->log_utf8(text);
}

static void log_int(const char *label, int32_t value)
{
    char *p = g_probe.line;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = 0;
    log_text(g_probe.line);
}

static void log2(const char *label, int32_t a, const char *sep, int32_t b)
{
    char *p = g_probe.line;
    p = put_str(p, label);
    p = put_int(p, a);
    p = put_str(p, sep);
    p = put_int(p, b);
    *p = 0;
    log_text(g_probe.line);
}

static void draw(void)
{
    const qeaf_app_api_v7 *api = g_probe.api;
    const qeaf_app_api_v6 *base = (const qeaf_app_api_v6 *)api;
    if(api == 0 || api->fill_rounded_rect == 0 || api->draw_text_ex == 0) return;
    uint16_t bg = QEAF_MD_RGB565(18, 34, 48);
    uint16_t card = QEAF_MD_RGB565(242, 247, 250);
    uint16_t ink = QEAF_MD_RGB565(24, 38, 50);
    (void)api->fill_rounded_rect(0, 0, CANVAS_W, CANVAS_H, 0, bg);
    qeaf_md_card(base, 54, 150, CANVAS_W - 108, 220, 32,
                 QEAF_ELEVATION_MEDIUM, card);
    qeaf_md_text_centered(base, 54, 166, CANVAS_W - 108, 90, "ABI v7", 64,
                          QEAF_TEXT_WEIGHT_BOLD, ink, card);
    qeaf_md_text_centered(base, 54, 260, CANVAS_W - 108, 50,
                          "TIMER + STORAGE", 32, QEAF_TEXT_WEIGHT_REGULAR,
                          QEAF_MD_ON_VARIANT, card);

    qeaf_md_card(base, 90, 470, CANVAS_W - 180, 130, 28,
                 QEAF_ELEVATION_LOW, card);
    char text[40];
    char *p = put_str(text, "TICK ");
    p = put_int(p, g_probe.ticks);
    *p = 0;
    qeaf_md_text_centered(base, 90, 470, CANVAS_W - 180, 130, text, 56,
                          QEAF_TEXT_WEIGHT_BOLD, ink, card);

    if(g_probe.storage_ok) {
        qeaf_md_card(base, 90, 650, CANVAS_W - 180, 94, 24,
                     QEAF_ELEVATION_LOW, QEAF_MD_SUCCESS);
        qeaf_md_text_centered(base, 90, 650, CANVAS_W - 180, 94,
                              "STORAGE OK", 36, QEAF_TEXT_WEIGHT_BOLD,
                              QEAF_MD_ON_PRIMARY, QEAF_MD_SUCCESS);
    }
}

void *create(const qeaf_app_api_v6 *base)
{
    if(base == 0 || !qeaf_api_supports_v7(base)) return 0;
    const qeaf_app_api_v7 *api = (const qeaf_app_api_v7 *)base;
    if(api->abi_version != VQEAF_APP_API_V7_VERSION) return 0;
    g_probe.api = api;
    g_probe.ticks = 0;
    g_probe.storage_ok = 0;
    api->log_utf8("V7-CREATE abi=7");
    return &g_probe;
}

int start(void *handle)
{
    probe_t *probe = (probe_t *)handle;
    if(probe == 0 || probe->api == 0) return -1;
    probe->ticks = 0;
    probe->storage_ok = 0;
    qeaf_time_steps_begin(&probe->clock, 16, 250);
    probe->api->log_utf8(qeaf_time_available((const qeaf_app_api_v6 *)probe->api)
                              ? "V7-START timer=1" : "V7-START timer=0");
    probe->api->log_utf8(qeaf_storage_available((const qeaf_app_api_v6 *)probe->api)
                              ? "V7-START storage=1" : "V7-START storage=0");
    draw();
    return 0;
}

static void exercise_storage(probe_t *probe)
{
    if(!qeaf_storage_available((const qeaf_app_api_v6 *)probe->api)) {
        log_text("V7-STORAGE-UNAVAILABLE");
        return;
    }
    int32_t wrote = qeaf_storage_write_text(
        (const qeaf_app_api_v6 *)probe->api, "tick.txt", "v7-tick");
    log_int("V7-WRITE=", wrote);

    char text[32];
    int32_t length = 0;
    int32_t read = qeaf_storage_read_text(
        (const qeaf_app_api_v6 *)probe->api, "tick.txt", text, sizeof(text),
        &length);
    if(read == 0 && length == 7) log_text("V7-READ v7-tick");
    else log_text("V7-READ-FAILED");

    int32_t escaped = qeaf_storage_write_text(
        (const qeaf_app_api_v6 *)probe->api, "../escape", "bad");
    log_int("V7-TRAVERSAL=", escaped);

    char list[256];
    int32_t listed = qeaf_storage_list(
        (const qeaf_app_api_v6 *)probe->api, "", list, sizeof(list));
    log_int("V7-LIST=", listed);
    probe->storage_ok = wrote > 0 && read == 0 && escaped < 0;
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    probe_t *probe = (probe_t *)handle;
    if(probe == 0 || probe->api == 0) return -1;
    (void)now_ms;
    probe->ticks++;
    if(probe->ticks == 1) exercise_storage(probe);
    uint32_t steps = qeaf_time_steps_add(&probe->clock, dt_ms);
    log2("V7-TICK ", probe->ticks, " dt=", (int32_t)dt_ms);
    log_int("V7-STEPS=", (int32_t)steps);
    draw();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(event == 0) return;
    log_int("V7-INPUT type=", (int32_t)event->type);
}

int pause(void *handle)
{
    (void)handle;
    log_text("V7-PAUSE");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    log_text("V7-RESUME");
    return 0;
}

int stop(void *handle)
{
    probe_t *probe = (probe_t *)handle;
    if(probe != 0) log_int("V7-STOP ticks=", probe->ticks);
    return 0;
}

void destroy(void *handle)
{
    probe_t *probe = (probe_t *)handle;
    if(probe != 0) {
        log_text("V7-DESTROY");
        probe->api = 0;
    }
}
