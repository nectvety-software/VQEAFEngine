/* ABI v9 acceptance probe: host-brokered internet connectivity.
 *
 * Runs headless on LinuxViolet qeaf-run-host (the runtime brokers every
 * socket; the module has no libc and no syscall):
 *   - resolve: dotted IPv4 literal, localhost hostname, bad arguments;
 *   - permission gate: without net.internet every network call is -2;
 *   - TCP connect to a closed loopback port reports QEAF_NET_ERR_REFUSED;
 *   - TCP echo round trip against a loopback server on 127.0.0.1:47819
 *     (started by test-host.sh) using the non-blocking state machine;
 *   - eight sockets open at once, the ninth reports QEAF_NET_ERR_LIMIT;
 *   - bad handles and bad ports report QEAF_NET_ERR_ARG.
 *
 * The probe polls synchronously with a bounded budget so the headless host
 * run needs no timer. A real app must poll qeaf_net_state() from on_tick()
 * instead of spinning here.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_net.h"

#define PROBE_ECHO_PORT 47819
#define PROBE_REFUSED_PORT 47817
/* A listener that accepts nothing; its backlog holds the eight sockets the
 * limit check opens. */
#define PROBE_LIMIT_PORT 47818
/* Bounded spin: each iteration is a non-blocking host call, and the loopback
 * peer is another process the kernel schedules while we poll. */
#define POLL_BUDGET 2000000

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

static void log_text(const char *label, int value, const char *text)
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

/* Polls net_state() until OPEN (>= 0) or a negative error. */
static int wait_open(int sock)
{
    for(int i = 0; i < POLL_BUDGET; i++) {
        int st = qeaf_net_state(g_api, sock);
        if(st < 0) return st;
        if(st == QEAF_NET_OPEN) return st;
    }
    return QEAF_NET_ERR_TIMEOUT;
}

static void run_refused(void)
{
    int sock = qeaf_net_open(g_api, QEAF_NET_TCP, "127.0.0.1",
                             PROBE_REFUSED_PORT);
    if(sock <= 0) {
        log_line("V9-OPEN-REFUSED ", sock, NULL);
        return;
    }
    log_line("V9-CONNECT-REFUSED ", wait_open(sock), NULL);
    log_line("V9-CLOSE-REFUSED ", qeaf_net_close(g_api, sock), NULL);
}

static void run_echo(void)
{
    char buf[64];
    int sock = qeaf_net_open(g_api, QEAF_NET_TCP, "127.0.0.1", PROBE_ECHO_PORT);
    if(sock <= 0) {
        log_line("V9-ECHO-OPEN ", sock, NULL);
        return;
    }
    int st = wait_open(sock);
    if(st != QEAF_NET_OPEN) {
        log_line("V9-ECHO-CONNECT ", st, NULL);
        qeaf_net_close(g_api, sock);
        return;
    }
    int sent = qeaf_net_send(g_api, sock, "ping", 4);
    log_line("V9-SEND ", sent, NULL);
    if(sent != 4) {
        qeaf_net_close(g_api, sock);
        return;
    }
    int got = QEAF_NET_ERR_AGAIN;
    for(int i = 0; i < POLL_BUDGET; i++) {
        got = qeaf_net_recv(g_api, sock, buf, sizeof(buf) - 1);
        if(got != QEAF_NET_ERR_AGAIN) break;
    }
    if(got > 0) {
        buf[got] = 0;
        log_text("V9-ECHO ", got, buf);
    } else {
        log_line("V9-ECHO ", got, NULL);
    }
    log_line("V9-CLOSE ", qeaf_net_close(g_api, sock), NULL);
}

static void run_limit(void)
{
    int socks[QEAF_NET_MAX_SOCKETS];
    int opened = 0;
    for(unsigned i = 0; i < QEAF_NET_MAX_SOCKETS; i++) {
        socks[i] = qeaf_net_open(g_api, QEAF_NET_TCP, "127.0.0.1",
                                 PROBE_LIMIT_PORT);
        if(socks[i] > 0) opened++;
    }
    log_line("V9-LIMIT-OPENED ", opened, NULL);
    log_line("V9-LIMIT ", qeaf_net_open(g_api, QEAF_NET_TCP, "127.0.0.1",
                                        PROBE_LIMIT_PORT), NULL);
    for(unsigned i = 0; i < QEAF_NET_MAX_SOCKETS; i++) {
        if(socks[i] > 0) qeaf_net_close(g_api, socks[i]);
    }
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || qeaf_api_v9(api) == NULL) return NULL;
    g_api = api;
    return (void *)&g_api;
}

int start(void *handle)
{
    (void)handle;
    char ip[32];

    log_line("V9-CREATE abi=", 9, NULL);

    int r = qeaf_net_resolve(g_api, "127.0.0.1", ip, sizeof(ip));
    if(r == QEAF_NET_ERR_PERM) {
        /* Without net.internet every network call is refused by the host. */
        log_line("V9-RESOLVE ", r, NULL);
        log_line("V9-OPEN ", qeaf_net_open(g_api, QEAF_NET_TCP,
                                           "127.0.0.1", 80), NULL);
        log_line("V9-START ", 1, NULL);
        return 0;
    }
    if(r > 0) log_text("V9-RESOLVE ", r, ip);
    else log_line("V9-RESOLVE ", r, NULL);

    r = qeaf_net_resolve(g_api, "localhost", ip, sizeof(ip));
    if(r > 0) log_text("V9-RESOLVE-LOCALHOST ", r, ip);
    else log_line("V9-RESOLVE-LOCALHOST ", r, NULL);

    log_line("V9-RESOLVE-EMPTY ",
             qeaf_net_resolve(g_api, "", ip, sizeof(ip)), NULL);
    log_line("V9-RESOLVE-SMALL ",
             qeaf_net_resolve(g_api, "127.0.0.1", ip, 8), NULL);
    log_line("V9-OPEN-BADPORT ",
             qeaf_net_open(g_api, QEAF_NET_TCP, "127.0.0.1", 0), NULL);
    log_line("V9-OPEN-BADKIND ",
             qeaf_net_open(g_api, (qeaf_net_kind_t)9, "127.0.0.1", 80), NULL);
    log_line("V9-BAD-STATE ", qeaf_net_state(g_api, 0), NULL);
    log_line("V9-BAD-CLOSE ", qeaf_net_close(g_api, 99), NULL);

    run_refused();
    run_echo();
    run_limit();

    log_line("V9-START ", 1, NULL);
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_line("V9-STOP ", 1, NULL);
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
