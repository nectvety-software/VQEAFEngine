/* ABI v11 acceptance probe: OS-brokered PCM audio service.
 *
 * On LinuxViolet qeaf-run-host (with nova-audiod --mock) this checks:
 *   - the v11 table exposes audio_open/write/read/close/volume/route/status;
 *   - a playback stream accepts aligned S16_LE frames and reports busy for a
 *     second concurrent playback opener;
 *   - a capture stream returns S16_LE frames; bad args and bad handles map to
 *     QEAF_AUDIO_ERR_ARG / QEAF_AUDIO_ERR_ID;
 *   - media volume, route and status round-trip through the OS service;
 *   - without audio.playback/audio.capture every audio call returns
 *     QEAF_AUDIO_ERR_PERM (-2).
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_audio.h"

static const qeaf_app_api_v6 *g_api;
static int g_denied;
static char g_line[700];
static uint8_t g_pcm[1920];      /* 480 stereo S16_LE frames (10 ms @ 48 kHz) */
static uint8_t g_cap[320];       /* 160 mono S16_LE frames */

static char *put_str(char *p, const char *s)
{
    if(s != NULL) {
        while(*s && p < g_line + sizeof(g_line) - 2) *p++ = *s++;
    }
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

static void log_int(const char *label, int value)
{
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    char *p = put_str(g_line, label);
    p = put_int(p, value);
    *p = 0;
    g_api->log_utf8(g_line);
}

static void log_text(const char *label, const char *text)
{
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    char *p = put_str(g_line, label);
    p = put_str(p, text != NULL ? text : "(null)");
    *p = 0;
    g_api->log_utf8(g_line);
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
    const qeaf_app_api_v11 *v11 = qeaf_api_v11(g_api);
    log_int("V11-CREATE abi=", v11 != NULL ? 11 : 0);
    if(!qeaf_audio_has_service(g_api)) {
        log_int("V11-SERVICE ", 0);
        log_int("V11-START ", 0);
        return 0;
    }
    log_int("V11-SERVICE ", 1);

    /* Argument and handle validation before opening anything. */
    log_int("V11-OPEN-BADRATE ", qeaf_audio_open(g_api, QEAF_AUDIO_PLAYBACK, 123, 2));
    log_int("V11-OPEN-BADDIR ", qeaf_audio_open(g_api, (qeaf_audio_direction_t)99, 48000, 2));
    log_int("V11-CLOSE-BAD ", qeaf_audio_close(g_api, 99));

    int play = qeaf_audio_open(g_api, QEAF_AUDIO_PLAYBACK, 48000, 2);
    g_denied = play == QEAF_AUDIO_ERR_PERM;
    log_int("V11-OPEN ", play);
    if(play > 0) {
        int second = qeaf_audio_open(g_api, QEAF_AUDIO_PLAYBACK, 48000, 2);
        log_int("V11-BUSY ", second);
        log_int("V11-WRITE ", qeaf_audio_write(g_api, play, g_pcm, sizeof(g_pcm)));
        log_int("V11-WRITE-ARG ", qeaf_audio_write(g_api, play, g_pcm, 6));
        log_int("V11-CLOSE ", qeaf_audio_close(g_api, play));
        log_int("V11-CLOSE-TWICE ", qeaf_audio_close(g_api, play));
    }

    int cap = qeaf_audio_open(g_api, QEAF_AUDIO_CAPTURE, 48000, 1);
    log_int("V11-CAP-OPEN ", cap);
    if(cap > 0) {
        int bytes = QEAF_AUDIO_ERR_AGAIN;
        for(int i = 0; i < 500000; i++) {
            bytes = qeaf_audio_read(g_api, cap, g_cap, sizeof(g_cap));
            if(bytes != QEAF_AUDIO_ERR_AGAIN) break;
        }
        log_int("V11-READ ", bytes);
        log_int("V11-CAP-CLOSE ", qeaf_audio_close(g_api, cap));
    }

    log_int("V11-VOL-SET ", qeaf_audio_set_volume(g_api, 60));
    log_int("V11-VOL-GET ", qeaf_audio_get_volume(g_api));
    log_int("V11-VOL-BAD ", qeaf_audio_set_volume(g_api, 150));
    log_int("V11-ROUTE ", qeaf_audio_set_route(g_api, QEAF_AUDIO_ROUTE_SPEAKER));
    log_int("V11-ROUTE-BAD ", qeaf_audio_set_route(g_api, 99));
    char status[256] = { 0 };
    int slen = qeaf_audio_status(g_api, status, sizeof(status));
    log_int("V11-STATUS-LEN-POS ", slen > 0 ? 1 : 0);
    log_text("V11-STATUS ", status);
    log_int("V11-START ", 1);
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    /* Without audio permissions the start probe never opened a handle; check
     * that close() is denied too instead of returning QEAF_AUDIO_ERR_ID. */
    if(g_denied) {
        log_int("V11-DENY-CLOSE ", qeaf_audio_close(g_api, 1));
    }
    log_int("V11-STOP ", 1);
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}
