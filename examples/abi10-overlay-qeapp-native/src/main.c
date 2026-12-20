/* ABI v10 acceptance probe: OS-owned system overlay.
 *
 * Runs headless on LinuxViolet qeaf-run-host:
 *   - shows three overlays (progress, indeterminate, done);
 *   - the fourth is refused with QEAF_OVERLAY_ERR_LIMIT;
 *   - updates progress, rejects an unknown id;
 *   - polls action bits (none yet) and hides one overlay;
 *   - without ui.overlay every call is refused with QEAF_OVERLAY_ERR_PERM.
 *
 * The runtime draws the pills into the canvas before the snapshot, so the
 * host test can verify the overlay pixels without any app drawing.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"

static const qeaf_app_api_v6 *g_api;
static char g_line[128];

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

static void log_line(const char *label, int value)
{
    char *p = g_line;
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = 0;
    g_api->log_utf8(g_line);
}

static void info_fill(qeaf_overlay_info_t *info, const char *title,
                      const char *detail, uint32_t progress, uint32_t flags,
                      uint8_t state)
{
    for(size_t i = 0; i < sizeof(*info); i++) ((uint8_t *)info)[i] = 0;
    info->size = (uint32_t)sizeof(*info);
    info->progress = progress;
    info->flags = flags;
    info->state = state;
    for(size_t i = 0; title && title[i] && i + 1 < sizeof(info->title); i++)
        info->title[i] = title[i];
    for(size_t i = 0; detail && detail[i] && i + 1 < sizeof(info->detail); i++)
        info->detail[i] = detail[i];
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL) return NULL;
    g_api = api;
    return (void *)&g_api;
}

int start(void *handle)
{
    (void)handle;
    const qeaf_app_api_v10 *v10 = qeaf_api_v10(g_api);
    log_line("V10-CREATE abi=", v10 != NULL ? 10 : 0);
    if(v10 == NULL || v10->overlay_show == NULL) {
        log_line("V10-START ", 0);
        return 0;
    }

    qeaf_overlay_info_t info;
    uint32_t id1 = 0, id2 = 0, id3 = 0, id4 = 0;

    info_fill(&info, "Downloading map", "12 MB / 48 MB", 250,
              QEAF_OVERLAY_CANCELLABLE, QEAF_OVERLAY_RUNNING);
    log_line("V10-SHOW1 ", v10->overlay_show(&info, &id1));
    info_fill(&info, "Sync photos", "Dang tai anh",
              QEAF_OVERLAY_PROGRESS_INDETERMINATE, 0, QEAF_OVERLAY_RUNNING);
    log_line("V10-SHOW2 ", v10->overlay_show(&info, &id2));
    info_fill(&info, "Cap nhat he thong", "Da tai xong", 1000, 0,
              QEAF_OVERLAY_DONE);
    log_line("V10-SHOW3 ", v10->overlay_show(&info, &id3));
    info_fill(&info, "Overflow", NULL, 0, 0, QEAF_OVERLAY_RUNNING);
    log_line("V10-LIMIT ", v10->overlay_show(&info, &id4));

    info_fill(&info, "Downloading map", "36 MB / 48 MB", 750,
              QEAF_OVERLAY_CANCELLABLE, QEAF_OVERLAY_RUNNING);
    log_line("V10-UPDATE ", v10->overlay_update(id1, &info));
    log_line("V10-BADUPDATE ", v10->overlay_update(999, &info));
    uint32_t bits = 1;
    log_line("V10-POLL ", v10->overlay_poll(id1, &bits));
    log_line("V10-POLLBITS ", (int)bits);
    log_line("V10-HIDE2 ", v10->overlay_hide(id2));
    log_line("V10-BADHIDE ", v10->overlay_hide(id2));
    log_line("V10-START ", 1);
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_line("V10-STOP ", 1);
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}
