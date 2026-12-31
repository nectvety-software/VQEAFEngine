/* ABI v13 acceptance probe: host-brokered HTTP/HTTPS + gRPC.
 *
 * Runs headless on the Windows host port with a loopback HTTP server on
 * 127.0.0.1:47830 (started by the test script):
 *   - GET /hello returns 200 and body "hello-abi13";
 *   - response header lookup (Content-Type);
 *   - Retrofit-style qeaf_rest_start() builds URL + query + auth headers;
 *   - bad URL method/argument errors;
 *   - closed port reports a negative network error;
 *   - gRPC over a plain http:// URL is rejected with QEAF_GRPC_ERR_ARG;
 *   - gRPC to a closed https port ends with a negative transport error;
 *   - without net.internet every call returns -2 (permission run).
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_web.h"
#include "qeaf_rest.h"
#include "qeaf_grpc.h"

#define PROBE_HTTP "http://127.0.0.1:47830"
#define PROBE_CLOSED_PORT 47831
#define PROBE_REST_URL "http://127.0.0.1:47830"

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

static unsigned long long now_ms(void)
{
    const qeaf_app_api_v7 *v7 = qeaf_api_v7(g_api);
    return v7 != NULL && v7->now_ms != NULL ? v7->now_ms() : 0;
}

static int wait_poll(int grpc, int handle)
{
    unsigned long long start = now_ms();
    for(unsigned long i = 0; i < 200000000ul; i++) {
        int s = grpc ? qeaf_grpc_poll(g_api, handle)
                     : qeaf_web_poll(g_api, handle);
        if(grpc) {
            if(s != QEAF_GRPC_ERR_AGAIN) return s;
        } else if(s != 0) {
            return s;
        }
        if((i & 0xffffu) == 0 && i > 0) {
            unsigned long long t = now_ms();
            if(t != 0 && t - start > 15000ull) break;
        }
    }
    return -100;
}

static int wait_http(int handle) { return wait_poll(0, handle); }
static int wait_grpc(int handle) { return wait_poll(1, handle); }

static void run_probe(void)
{
    char body[128];
    char header[64];
    int h, rc, n;

    h = qeaf_web_get(g_api, PROBE_HTTP "/hello", "Accept: text/plain\r\n");
    if(h < 0) { log1("V13-GET ", h); }
    else {
        rc = wait_http(h);
        if(rc == 1) {
            int status = qeaf_web_status(g_api, h);
            n = qeaf_web_read(g_api, h, body, sizeof(body) - 1);
            if(n < 0) n = 0;
            body[n] = '\0';
            log_text("V13-GET ", status, body);
        } else {
            log1("V13-GET-ERR ", rc);
        }
        n = qeaf_web_header(g_api, h, "Content-Type", header, sizeof(header));
        log_text("V13-HEADER ", n, n > 0 ? header : "");
        log1("V13-CLOSE ", qeaf_web_close(g_api, h));
    }

    h = qeaf_rest_start(g_api, QEAF_HTTP_SVC_GET, PROBE_REST_URL, "/hello",
                        "page=2", "token123", 0, 0);
    if(h > 0) {
        rc = wait_http(h);
        log1("V13-REST ", rc == 1 ? qeaf_web_status(g_api, h) : rc);
        qeaf_web_close(g_api, h);
    } else {
        log1("V13-REST ", h);
    }

    log1("V13-BADURL ", qeaf_web_get(g_api, "ftp://127.0.0.1/x", 0));
    log1("V13-BADMETHOD ", qeaf_web_start(g_api, 99, PROBE_HTTP "/hello", 0, 0, 0));

    h = qeaf_web_get(g_api, "http://127.0.0.1:47831/closed", 0);
    if(h > 0) {
        rc = wait_http(h);
        log1("V13-REFUSED ", rc < 0 ? rc : 0);
        qeaf_web_close(g_api, h);
    } else {
        log1("V13-REFUSED ", h);
    }

    log1("V13-GRPC-HTTP ", qeaf_grpc_call(g_api, "http://127.0.0.1:47830/x.Svc/Ping",
                                          "abc", 3, 0, body, sizeof(body)));
    h = qeaf_grpc_call(g_api, "https://127.0.0.1:47832/x.Svc/Ping", "abc", 3, 0,
                       body, sizeof(body));
    if(h > 0) {
        rc = wait_grpc(h);
        if(rc >= 0) log1("V13-GRPC-NET ", qeaf_grpc_status(g_api, h));
        else log1("V13-GRPC-NET ", rc);
        qeaf_grpc_close(g_api, h);
    } else {
        log1("V13-GRPC-NET ", h);
    }
    (void)PROBE_CLOSED_PORT;
}

void *create(const qeaf_app_api_v2 *api)
{
    g_api = (const qeaf_app_api_v6 *)api;
    if(g_api == NULL || g_api->abi_version < 13) return NULL;
    log1("V13-CREATE abi=", (int)g_api->abi_version);
    return &g_state;
}

int start(void *handle) { (void)handle; run_probe(); return 0; }
int pause(void *handle) { (void)handle; return 0; }
int resume(void *handle) { (void)handle; return 0; }
int stop(void *handle) { (void)handle; return 0; }
void destroy(void *handle) { (void)handle; }
