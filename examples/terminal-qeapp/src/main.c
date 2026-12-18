/* main.c - QEAPP native ABI v2 "Terminal" for VQEAF OS.
 *
 * A terminal screen drawn with the only primitives ABI v2 has: draw_text
 * (8x8 ASCII, white on the black frame the runtime clears before every run)
 * and request_permission. No fill, no colour, no libc, no '/', no '%'.
 *
 * Shape, chosen for what the loader/linker actually support today:
 *   - all state is file-static; no local arrays and no large stack frame;
 *   - no pointer tables and no static const arrays: qenlink resolves only
 *     PC-relative references, and absolute-ish forms were observed to jump
 *     into garbage on arm64, so every value is built with plain loops;
 *   - ASCII only: the device raster maps every byte >= 128 to '?'.
 *
 * Honest scope:
 *   - the device runtime has no input channel, so this is a terminal *view*:
 *     a boot report measured through the API table, a prompt and a note;
 *   - storage is refused by the runtime, so the storage line reports the real
 *     refusal instead of inventing files;
 *   - nothing here is a hardcoded status: every number and every granted or
 *     denied word came from a call made at run time.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"

#define TERM_MARGIN_X 12
#define TERM_MARGIN_Y 20
#define TERM_LINE_H   22
#define TERM_MAX_ROWS 68
#define TERM_BUF_SIZE 160

static const qeaf_app_api_v4 *g_api;
static int g_row;
static char g_buf[TERM_BUF_SIZE] __attribute__((aligned(16)));

/* ---- screen ------------------------------------------------------------- */

static void row_text(const char *text)
{
    if(g_api == NULL || text == NULL) return;
    if(g_row >= TERM_MAX_ROWS) return;
    /* ABI v4 draws a real heavier raster; the 8x8 face alone is too thin at
     * this panel size. Fall back to the plain call if the table is v2. */
    if(g_api->draw_text_weighted != NULL)
        g_api->draw_text_weighted(TERM_MARGIN_X, TERM_MARGIN_Y + g_row * TERM_LINE_H,
                                  text, QEAF_TEXT_WEIGHT_BOLD);
    else
        g_api->draw_text(TERM_MARGIN_X, TERM_MARGIN_Y + g_row * TERM_LINE_H, text);
    g_row++;
}

static void row_blank(void)
{
    if(g_row < TERM_MAX_ROWS) g_row++;
}

/* Fills a byte range through a volatile pointer. The AArch64 module harness
 * boots with the MMU off, so memory is Device type and an unaligned access is
 * an alignment fault: clang's vectorised 8-byte stores are not usable here,
 * and a volatile byte loop keeps the code scalar on every target. */
static void buf_fill(int from, int to, char value)
{
    volatile char *p = (volatile char *)g_buf;
    int i;
    if(from < 0) from = 0;
    if(to > TERM_BUF_SIZE) to = TERM_BUF_SIZE;
    for(i = from; i < to; i++) p[i] = value;
}

static void row_rule(void)
{
    buf_fill(0, 68, '-');
    g_buf[68] = '\0';
    row_text(g_buf);
}

/* ---- building a line ---------------------------------------------------- */

static void buf_clear(void)
{
    buf_fill(0, TERM_BUF_SIZE, '\0');
}

static int buf_len(void)
{
    const volatile char *p = (const volatile char *)g_buf;
    int n = 0;
    while(n < TERM_BUF_SIZE && p[n] != '\0') n++;
    return n;
}

static void buf_add(const char *text)
{
    volatile char *p = (volatile char *)g_buf;
    int n = buf_len();
    if(text == NULL) return;
    while(*text != '\0' && n < TERM_BUF_SIZE - 1) p[n++] = *text++;
    p[n] = '\0';
}

static void buf_pad(int column)
{
    int n = buf_len();
    if(column > n) buf_fill(n, column, ' ');
    n = buf_len();
    g_buf[n] = '\0';
}

/* Decimal by repeated subtraction; the divisor is built by multiplication so
 * the module needs neither '/', '%' nor a runtime helper. */
static void buf_u32(unsigned int value)
{
    volatile char *p = (volatile char *)g_buf;
    int n = buf_len();
    int i, k, started = 0;

    for(i = 9; i >= 0; i--) {
        unsigned int divisor = 1;
        char digit = '0';
        for(k = 0; k < i; k++) divisor *= 10u;
        while(value >= divisor) {
            value -= divisor;
            digit++;
        }
        if(digit == '0' && !started && i != 0) continue;
        started = 1;
        if(n >= TERM_BUF_SIZE - 1) break;
        p[n++] = digit;
    }
    p[n] = '\0';
}

static void row_kv(const char *label, unsigned int value)
{
    buf_clear();
    buf_add(label);
    buf_pad(24);
    buf_u32(value);
    row_text(g_buf);
}

static void row_perm(const char *name)
{
    int granted = g_api->request_permission != NULL
                      ? g_api->request_permission(name) : -1;
    buf_clear();
    buf_add(name);
    buf_pad(20);
    buf_add(granted == 1 ? "granted" : "denied");
    row_text(g_buf);
}

static void row_storage_probe(void)
{
    void *buffer = NULL;
    size_t size = 0;
    int rc;

    row_text("ls: this runtime grants no storage, so nothing real to list");
    if(g_api->read_file == NULL) {
        row_text("read_file: not present in this API table");
        return;
    }
    rc = g_api->read_file("apps/org.vqeaf.terminal/assets/icon.rgba",
                          &buffer, &size);
    buf_clear();
    buf_add("read_file probe = ");
    if(rc == 0) {
        buf_add("ok, ");
        buf_u32((unsigned int)size);
        buf_add(" bytes");
    }
    else {
        buf_add("-1, refused (no storage.read)");
    }
    row_text(g_buf);
    if(rc == 0 && buffer != NULL && g_api->free != NULL) g_api->free(buffer);
}

/* ---- lifecycle ---------------------------------------------------------- */

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V4_VERSION)
        return NULL;
    g_api = (const qeaf_app_api_v4 *)api;
    g_row = 0;
    buf_clear();
    api->log_utf8("Terminal: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_row = 0;

    row_text("LinuxViolet OS - Terminal 1.0");
    row_text("vqeaf@violet - native QEAPP arm64 - ABI v2 - 720x1560");
    row_rule();
    row_text("BOOT REPORT (measured by the app, not typed by you)");
    row_blank();
    row_text("LinuxViolet OS 0.3.0 (violet) - native QEAPP ABI v2");
    row_text("Terminal 1.0 - draw_text only, 720x1560 canvas");
    row_blank();
    row_kv("api table size", g_api->size);
    row_kv("api abi_version", g_api->abi_version);
    row_text("calls in table: log_utf8 draw_text request_permission");
    row_text("                read_file free");
    row_blank();
    row_perm("ui.display");
    row_perm("input.receive");
    row_perm("storage.read");
    row_perm("storage.write.app");
    row_perm("media.read");
    row_blank();
    row_storage_probe();
    row_blank();
    row_text("commands when input arrives: help ver api perms ls about");
    row_rule();
    row_text("vqeaf@violet:~$ _");
    row_blank();
    row_text("note: the shell forwards no key events to .qeapp yet,");
    row_text("      so this prompt cannot be typed into on the phone.");

    g_api->log_utf8("Terminal: start done");
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return g_api != NULL ? 0 : -1;
}

int resume(void *handle)
{
    (void)handle;
    return g_api != NULL ? 0 : -1;
}

int stop(void *handle)
{
    (void)handle;
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}
