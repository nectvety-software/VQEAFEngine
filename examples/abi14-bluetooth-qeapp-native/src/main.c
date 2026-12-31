/* ABI v14 acceptance probe: host-brokered Bluetooth.
 *
 * Runs headless on the Windows host port:
 *   - adapter info line (ready or unavailable, depending on the radio);
 *   - scan start / poll / stop on the NS_BTH lookup;
 *   - bad MAC address and bad channel report QEAF_BT_ERR_ARG;
 *   - bad handle reports QEAF_BT_ERR_ARG;
 *   - RFCOMM open to a bogus address fails cleanly (negative error, never
 *     a crash) and close of that handle reports QEAF_BT_ERR_ARG;
 *   - without bt.use every call returns -2 (permission run).
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_bluetooth.h"

static const qeaf_app_api_v6 *g_api;
static char g_line[256];
static int g_state;

static char *put_str(char *p, const char *s)
{
    while(*s) *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    if(v < 0) { *p++ = '-'; v = -v; }
    if(v == 0) { *p++ = '0'; return p; }
    while(v > 0 && n < 12) { digits[n++] = (char)('0' + (v % 10)); v /= 10; }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void log1(const char *label, int value)
{
    char *p = g_line;
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = 0;
    g_api->log_utf8(g_line);
}

static void log_text(const char *label, int value, const char *text)
{
    char *p = g_line;
    if(g_api == NULL || g_api->log_utf8 == NULL) return;
    p = put_str(p, label);
    p = put_int(p, value);
    *p++ = ' ';
    p = put_str(p, text);
    *p = 0;
    g_api->log_utf8(g_line);
}

static void run_probe(void)
{
    char line[160];
    int n, scan;

    n = qeaf_bt_info(g_api, line, sizeof(line));
    if(n >= 0) log_text("V14-INFO ", n >= 0 ? n : 0, line);
    else log1("V14-INFO ", n);

    scan = qeaf_bt_scan_start(g_api, 0);
    if(scan > 0) {
        n = qeaf_bt_scan_poll(g_api, scan, line, sizeof(line));
        log1("V14-SCAN-POLL ", n >= 0 || n == QEAF_BT_ERR_DONE ? (n > 0 ? 1 : n) : n);
        log1("V14-SCAN-STOP ", qeaf_bt_scan_stop(g_api, scan));
    } else {
        log1("V14-SCAN ", scan);
    }
    log1("V14-SCAN-BAD-HANDLE ", qeaf_bt_scan_poll(g_api, 7, line, sizeof(line)));

    log1("V14-OPEN-BADMAC ", qeaf_bt_open(g_api, "not-a-mac", 1));
    log1("V14-OPEN-BADCHAN ", qeaf_bt_open(g_api, "AA:BB:CC:DD:EE:FF", 99));
    n = qeaf_bt_open(g_api, "AA:BB:CC:DD:EE:FF", 1);
    if(n > 0) {
        int st = qeaf_bt_state(g_api, n);
        log1("V14-OPEN-STATE ", st >= 0 ? (st == QEAF_BT_OPEN ? 1 : 0) : st);
        log1("V14-CLOSE ", qeaf_bt_close(g_api, n));
    } else {
        log1("V14-OPEN ", n);
    }
    log1("V14-BAD-STATE ", qeaf_bt_state(g_api, 9));
    log1("V14-SEND-CLOSED ", qeaf_bt_send(g_api, 9, "x", 1));
    log1("V14-RECV-CLOSED ", qeaf_bt_recv(g_api, 9, line, sizeof(line)));
    log1("V14-CLOSE-BAD ", qeaf_bt_close(g_api, 9));
}

void *create(const qeaf_app_api_v2 *api)
{
    g_api = (const qeaf_app_api_v6 *)api;
    if(g_api == NULL || g_api->abi_version < 14) return NULL;
    log1("V14-CREATE abi=", (int)g_api->abi_version);
    return &g_state;
}

int start(void *handle) { (void)handle; run_probe(); return 0; }
int pause(void *handle) { (void)handle; return 0; }
int resume(void *handle) { (void)handle; return 0; }
int stop(void *handle) { (void)handle; return 0; }
void destroy(void *handle) { (void)handle; }
