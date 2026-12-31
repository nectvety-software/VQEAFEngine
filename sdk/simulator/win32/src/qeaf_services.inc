/* ABI v10-v14 services for the Windows host port.
 *
 * Included by qeaf_host.c after the v9 network section, so the tables below
 * can reuse the frozen v6-v9 entries. v10 (system overlay), v11 (PCM audio)
 * and v12 (GPU) are not implemented in this port: their table slots return
 * the matching *_ERR_GENERIC so the prefix stays valid. v13 (host-brokered
 * HTTP/HTTPS + gRPC unary) and v14 (host-brokered Bluetooth scan/RFCOMM) are
 * implemented with WinHTTP and Winsock AF_BTH.
 */
#if defined(_WIN32)
#include <winhttp.h>
#include <ws2bth.h>
#ifndef WINHTTP_QUERY_FLAG_TRAILER
#define WINHTTP_QUERY_FLAG_TRAILER 0x20000000u
#endif
#endif

/* ---------- ABI v13: host-brokered HTTP/HTTPS and gRPC ---------- */

#define QEAF_WEB_URL_MAX 1024
#define QEAF_WEB_HDR_MAX 4096
#define QEAF_WEB_RESP_HDR_MAX 8192

typedef struct {
    volatile LONG phase;   /* 0 free, 1 running, 2 ready, 3 failed */
    int error;
    int status;
    int method;
    size_t read_pos;
    size_t body_len;
    size_t resp_len;
    char url[QEAF_WEB_URL_MAX];
    char headers[QEAF_WEB_HDR_MAX];
    char resp_headers[QEAF_WEB_RESP_HDR_MAX];
    unsigned char body[QEAF_HTTP_SERVICE_MAX_IO];
    unsigned char resp[QEAF_HTTP_SERVICE_MAX_IO];
    HANDLE thread;
} qeaf_web_slot_t;

static qeaf_web_slot_t g_web[QEAF_HTTP_SERVICE_MAX];

typedef struct {
    volatile LONG phase;
    int error;
    int grpc_status;
    size_t resp_len;
    unsigned char *resp_out;
    size_t resp_cap;
    size_t req_len;
    char url[QEAF_WEB_URL_MAX];
    char metadata[QEAF_WEB_HDR_MAX];
    char message[256];
    unsigned char req[QEAF_GRPC_MAX_IO];
    HANDLE thread;
} qeaf_grpc_slot_t;

static qeaf_grpc_slot_t g_grpc[QEAF_GRPC_MAX_CALLS];

static void qeaf_ascii_to_wide(const char *src, wchar_t *dst, int cap)
{
    int i = 0;
    if (src != NULL) {
        for (; src[i] != '\0' && i < cap - 1; i++)
            dst[i] = (wchar_t)(unsigned char)src[i];
    }
    dst[i] = L'\0';
}

static void qeaf_wide_to_ascii(const wchar_t *src, char *dst, size_t cap)
{
    size_t i = 0;
    if (cap == 0) return;
    if (src != NULL) {
        for (; src[i] != 0 && i + 1 < cap; i++) dst[i] = (char)(src[i] & 0x7f);
    }
    dst[i] = '\0';
}

static int qeaf_web_winerr(DWORD e)
{
    switch (e) {
    case 12037: case 12038: case 12045: case 12057:
    case 12157: case 12169: case 12170: case 12171: case 12172: case 12175:
        return QEAF_HTTP_SVC_ERR_TLS;
    default:
        return QEAF_HTTP_SVC_ERR_NET;
    }
}

static int qeaf_permission_strnicmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return (int)(unsigned char)ca - (int)(unsigned char)cb;
    }
    return 0;
}

static int qeaf_web_is_method(int method)
{
    return method >= QEAF_HTTP_SVC_GET && method <= QEAF_HTTP_SVC_OPTIONS;
}

#if defined(_WIN32)
static const wchar_t *qeaf_web_verb(int method)
{
    switch (method) {
    case QEAF_HTTP_SVC_POST: return L"POST";
    case QEAF_HTTP_SVC_PUT: return L"PUT";
    case QEAF_HTTP_SVC_DELETE: return L"DELETE";
    case QEAF_HTTP_SVC_PATCH: return L"PATCH";
    case QEAF_HTTP_SVC_HEAD: return L"HEAD";
    case QEAF_HTTP_SVC_OPTIONS: return L"OPTIONS";
    case QEAF_HTTP_SVC_GET:
    default: return L"GET";
    }
}

/* Cracks a URL into host, port, scheme (https or not) and full path+query.
 * Returns 0 on success. */
static int qeaf_web_crack(const char *url, wchar_t *host, size_t host_cap,
                          wchar_t *path, size_t path_cap,
                          INTERNET_PORT *port, int *secure)
{
    wchar_t wurl[QEAF_WEB_URL_MAX];
    wchar_t wpath[QEAF_WEB_URL_MAX];
    wchar_t wextra[1024];
    URL_COMPONENTS uc;
    size_t i = 0, j = 0;
    if (strlen(url) >= sizeof(wurl) / sizeof(wurl[0])) return -1;
    qeaf_ascii_to_wide(url, wurl, (int)(sizeof(wurl) / sizeof(wurl[0])));
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)host_cap;
    uc.lpszUrlPath = wpath;
    uc.dwUrlPathLength = (DWORD)(sizeof(wpath) / sizeof(wpath[0])) - 1;
    uc.lpszExtraInfo = wextra;
    uc.dwExtraInfoLength = (DWORD)(sizeof(wextra) / sizeof(wextra[0])) - 1;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return -1;
    if (uc.nScheme != INTERNET_SCHEME_HTTP && uc.nScheme != INTERNET_SCHEME_HTTPS)
        return -1;
    *secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
    *port = uc.nPort;
    while (wpath[i] != 0 && j + 1 < path_cap) path[j++] = wpath[i++];
    i = 0;
    while (wextra[i] != 0 && j + 1 < path_cap) path[j++] = wextra[i++];
    path[j] = 0;
    return 0;
}

/* Response header lookup over the raw CRLF header block. Returns the length
 * of the trimmed value copied to out (NUL-terminated) or 0 when absent. */
static int qeaf_web_find_header(const char *block, const char *name, char *out,
                                size_t cap)
{
    size_t name_len = strlen(name);
    const char *p = block;
    while (p != NULL && *p != '\0') {
        const char *line_end = p;
        while (*line_end != '\0' && *line_end != '\n') line_end++;
        if ((size_t)(line_end - p) > name_len && p[name_len] == ':' &&
            qeaf_permission_strnicmp(p, name, name_len) == 0) {
            const char *v = p + name_len + 1;
            const char *stop = line_end;
            size_t n;
            while (v < stop && (*v == ' ' || *v == '\t')) v++;
            while (stop > v && (stop[-1] == '\r' || stop[-1] == ' ' || stop[-1] == '\t'))
                stop--;
            n = (size_t)(stop - v);
            if (n + 1 > cap) n = cap > 0 ? cap - 1 : 0;
            for (size_t i = 0; i < n; i++) out[i] = v[i];
            if (cap > 0) out[n] = '\0';
            return (int)n;
        }
        p = (*line_end == '\n') ? line_end + 1 : NULL;
    }
    return 0;
}

static int qeaf_web_run(qeaf_web_slot_t *s)
{
    wchar_t host[256], path[QEAF_WEB_URL_MAX], wheaders[QEAF_WEB_HDR_MAX];
    wchar_t whdr[4096];
    INTERNET_PORT port = 0;
    int secure = 0, err = 0;
    DWORD status = 0, slen = sizeof(status), hlen = 0;
    HINTERNET ses = NULL, con = NULL, req = NULL;

    if (qeaf_web_crack(s->url, host, 256, path, QEAF_WEB_URL_MAX, &port, &secure) != 0)
        return QEAF_HTTP_SVC_ERR_ARG;
    ses = WinHttpOpen(L"QEAF/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (ses == NULL) return qeaf_web_winerr(GetLastError());
    {
        DWORD t = 15000;
        DWORD pol = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetTimeouts(ses, t, t, t, t);
        WinHttpSetOption(ses, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    }
    con = WinHttpConnect(ses, host, port, 0);
    if (con == NULL) {
        err = qeaf_web_winerr(GetLastError());
        goto done;
    }
    req = WinHttpOpenRequest(con, qeaf_web_verb(s->method), path, NULL,
                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                             secure ? WINHTTP_FLAG_SECURE : 0);
    if (req == NULL) {
        err = qeaf_web_winerr(GetLastError());
        goto done;
    }
    if (s->headers[0] != '\0') {
        qeaf_ascii_to_wide(s->headers, wheaders, QEAF_WEB_HDR_MAX);
        WinHttpAddRequestHeaders(req, wheaders, (DWORD)-1,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            s->body_len > 0 ? (LPVOID)s->body : WINHTTP_NO_REQUEST_DATA,
                            (DWORD)s->body_len, (DWORD)s->body_len, 0)) {
        err = qeaf_web_winerr(GetLastError());
        goto done;
    }
    if (!WinHttpReceiveResponse(req, NULL)) {
        err = qeaf_web_winerr(GetLastError());
        goto done;
    }
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen,
                             WINHTTP_HEADER_NAME_BY_INDEX)) {
        err = qeaf_web_winerr(GetLastError());
        goto done;
    }
    s->status = (int)status;

    hlen = (DWORD)(sizeof(whdr) - sizeof(wchar_t));
    if (WinHttpQueryHeaders(req, WINHTTP_QUERY_RAW_HEADERS_CRLF,
                            WINHTTP_HEADER_NAME_BY_INDEX, whdr, &hlen,
                            WINHTTP_HEADER_NAME_BY_INDEX))
        qeaf_wide_to_ascii(whdr, s->resp_headers, sizeof(s->resp_headers));

    for (;;) {
        DWORD avail = 0, want, readb = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) {
            err = qeaf_web_winerr(GetLastError());
            break;
        }
        if (avail == 0) break;
        if (s->resp_len >= sizeof(s->resp)) {
            err = QEAF_HTTP_SVC_ERR_TOO_LARGE;
            break;
        }
        want = avail;
        if ((size_t)want > sizeof(s->resp) - s->resp_len) {
            err = QEAF_HTTP_SVC_ERR_TOO_LARGE;
            break;
        }
        if (!WinHttpReadData(req, s->resp + s->resp_len, want, &readb)) {
            err = qeaf_web_winerr(GetLastError());
            break;
        }
        if (readb == 0) break;
        s->resp_len += readb;
    }
    if (err == 0 && s->resp_len > sizeof(s->resp)) err = QEAF_HTTP_SVC_ERR_TOO_LARGE;

done:
    if (req != NULL) WinHttpCloseHandle(req);
    if (con != NULL) WinHttpCloseHandle(con);
    if (ses != NULL) WinHttpCloseHandle(ses);
    return err;
}

static DWORD WINAPI qeaf_web_worker(LPVOID param)
{
    qeaf_web_slot_t *s = (qeaf_web_slot_t *)param;
    int err = qeaf_web_run(s);
    s->error = err;
    InterlockedExchange(&s->phase, err == 0 ? 2 : 3);
    return 0;
}
#endif

static int QEAF_APP_CALL api_http_start(int method, const char *url,
                                        const char *headers, const void *body,
                                        size_t body_len)
{
    int slot = -1;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_HTTP_SVC_ERR_PERM; }
    if (!qeaf_web_is_method(method) || url == NULL || url[0] == '\0' ||
        strlen(url) >= QEAF_WEB_URL_MAX || body_len > QEAF_HTTP_SERVICE_MAX_IO ||
        (body_len > 0 && body == NULL))
        return QEAF_HTTP_SVC_ERR_ARG;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0)
        return QEAF_HTTP_SVC_ERR_ARG;
    if (headers != NULL && strlen(headers) >= QEAF_WEB_HDR_MAX)
        return QEAF_HTTP_SVC_ERR_ARG;
    for (int i = 0; i < (int)QEAF_HTTP_SERVICE_MAX; i++) {
        if (InterlockedCompareExchange(&g_web[i].phase, 0, 0) == 0) { slot = i; break; }
    }
    if (slot < 0) return QEAF_HTTP_SVC_ERR_LIMIT;
#if defined(_WIN32)
    {
        qeaf_web_slot_t *s = &g_web[slot];
        memset(s, 0, sizeof(*s));
        s->method = method;
        s->body_len = body_len;
        strcpy(s->url, url);
        if (headers != NULL) strcpy(s->headers, headers);
        if (body_len > 0) memcpy(s->body, body, body_len);
        InterlockedExchange(&s->phase, 1);
        s->thread = CreateThread(NULL, 0, qeaf_web_worker, s, 0, NULL);
        if (s->thread == NULL) {
            InterlockedExchange(&s->phase, 0);
            return QEAF_HTTP_SVC_ERR_GENERIC;
        }
        return slot + 1;
    }
#else
    (void)slot;
    return QEAF_HTTP_SVC_ERR_GENERIC;
#endif
}

/* Returns the slot for a live handle, or NULL. */
static qeaf_web_slot_t *qeaf_web_slot(int handle)
{
    if (handle < 1 || handle > (int)QEAF_HTTP_SERVICE_MAX) return NULL;
    qeaf_web_slot_t *s = &g_web[handle - 1];
    return InterlockedCompareExchange(&s->phase, 0, 0) != 0 ? s : NULL;
}

static int QEAF_APP_CALL api_http_poll(int handle)
{
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_HTTP_SVC_ERR_PERM; }
    qeaf_web_slot_t *s = qeaf_web_slot(handle);
    LONG phase;
    if (s == NULL) return QEAF_HTTP_SVC_ERR_ARG;
    phase = InterlockedCompareExchange(&s->phase, 0, 0);
    if (phase == 2) return 1;
    if (phase == 3) return s->error;
    return 0;
}

static int QEAF_APP_CALL api_http_status(int handle)
{
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_HTTP_SVC_ERR_PERM; }
    qeaf_web_slot_t *s = qeaf_web_slot(handle);
    LONG phase;
    if (s == NULL) return QEAF_HTTP_SVC_ERR_ARG;
    phase = InterlockedCompareExchange(&s->phase, 0, 0);
    if (phase == 3) return s->error;
    if (phase != 2) return QEAF_HTTP_SVC_ERR_AGAIN;
    return s->status;
}

static int QEAF_APP_CALL api_http_header(int handle, const char *name,
                                         char *out, size_t cap)
{
    qeaf_web_slot_t *s;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_HTTP_SVC_ERR_PERM; }
    if (name == NULL || out == NULL || cap == 0) return QEAF_HTTP_SVC_ERR_ARG;
    s = qeaf_web_slot(handle);
    if (s == NULL) return QEAF_HTTP_SVC_ERR_ARG;
    if (InterlockedCompareExchange(&s->phase, 0, 0) != 2) return QEAF_HTTP_SVC_ERR_AGAIN;
    return qeaf_web_find_header(s->resp_headers, name, out, cap);
}

static int QEAF_APP_CALL api_http_read(int handle, void *buffer, size_t cap)
{
    qeaf_web_slot_t *s;
    size_t left, take;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_HTTP_SVC_ERR_PERM; }
    s = qeaf_web_slot(handle);
    if (s == NULL || (buffer == NULL && cap > 0)) return QEAF_HTTP_SVC_ERR_ARG;
    if (InterlockedCompareExchange(&s->phase, 0, 0) != 2) return QEAF_HTTP_SVC_ERR_AGAIN;
    left = s->resp_len - s->read_pos;
    if (left == 0) return 0;
    take = cap < left ? cap : left;
    if (take > QEAF_HTTP_SERVICE_MAX_IO) take = QEAF_HTTP_SERVICE_MAX_IO;
    memcpy(buffer, s->resp + s->read_pos, take);
    s->read_pos += take;
    return (int)take;
}

static int QEAF_APP_CALL api_http_close(int handle)
{
    qeaf_web_slot_t *s = qeaf_web_slot(handle);
    if (s == NULL) return QEAF_HTTP_SVC_ERR_ARG;
#if defined(_WIN32)
    if (s->thread != NULL) {
        WaitForSingleObject(s->thread, 20000);
        CloseHandle(s->thread);
    }
#endif
    memset(s, 0, sizeof(*s));
    return 0;
}

/* ---------- ABI v13: gRPC unary calls (TLS + HTTP/2 on the host) ---------- */

#if defined(_WIN32)
static int qeaf_grpc_query(HINTERNET req, const wchar_t *name, char *out,
                           size_t cap)
{
    wchar_t wv[256];
    DWORD len = sizeof(wv);
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM | WINHTTP_QUERY_FLAG_TRAILER,
                             name, wv, &len, WINHTTP_HEADER_NAME_BY_INDEX)) {
        len = sizeof(wv);
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, wv, &len,
                                 WINHTTP_HEADER_NAME_BY_INDEX))
            return -1;
    }
    qeaf_wide_to_ascii(wv, out, cap);
    return (int)strlen(out);
}

static int qeaf_grpc_run(qeaf_grpc_slot_t *s)
{
    wchar_t host[256], path[QEAF_WEB_URL_MAX], wheaders[QEAF_WEB_HDR_MAX];
    INTERNET_PORT port = 0;
    int secure = 0, err = 0, grpc_status = 2;
    DWORD status = 0, slen = sizeof(status), flen;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    unsigned char *frame = NULL, *body = NULL;
    size_t body_len = 0;
    char text[64];

    if (strncmp(s->url, "https://", 8) != 0) return QEAF_GRPC_ERR_ARG;
    if (qeaf_web_crack(s->url, host, 256, path, QEAF_WEB_URL_MAX, &port, &secure) != 0 ||
        !secure)
        return QEAF_GRPC_ERR_ARG;
    flen = (DWORD)(5 + s->req_len);
    frame = (unsigned char *)malloc(flen);
    body = (unsigned char *)malloc(QEAF_GRPC_MAX_IO + 8);
    if (frame == NULL || body == NULL) {
        err = QEAF_GRPC_ERR_GENERIC;
        goto done;
    }
    frame[0] = 0;
    frame[1] = (unsigned char)((s->req_len >> 24) & 0xff);
    frame[2] = (unsigned char)((s->req_len >> 16) & 0xff);
    frame[3] = (unsigned char)((s->req_len >> 8) & 0xff);
    frame[4] = (unsigned char)(s->req_len & 0xff);
    if (s->req_len > 0) memcpy(frame + 5, s->req, s->req_len);

    ses = WinHttpOpen(L"QEAF/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (ses == NULL) { err = qeaf_web_winerr(GetLastError()) == QEAF_HTTP_SVC_ERR_TLS
                                      ? QEAF_GRPC_ERR_TLS : QEAF_GRPC_ERR_NET; goto done; }
    {
        DWORD t = 15000;
        WinHttpSetTimeouts(ses, t, t, t, t);
    }
    con = WinHttpConnect(ses, host, port, 0);
    if (con == NULL) { err = QEAF_GRPC_ERR_NET; goto done; }
    req = WinHttpOpenRequest(con, L"POST", path, NULL, WINHTTP_NO_REFERER,
                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (req == NULL) { err = QEAF_GRPC_ERR_NET; goto done; }
    {
        DWORD proto = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(req, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &proto, sizeof(proto));
    }
    strcpy(s->message, "");
    {
        char hdr[QEAF_WEB_HDR_MAX];
        size_t n = 0;
        const char *base = "Content-Type: application/grpc\r\nTE: trailers\r\n";
        while (*base != '\0' && n + 1 < sizeof(hdr)) hdr[n++] = *base++;
        for (size_t i = 0; s->metadata[i] != '\0' && n + 1 < sizeof(hdr); i++)
            hdr[n++] = s->metadata[i];
        hdr[n] = '\0';
        qeaf_ascii_to_wide(hdr, wheaders, QEAF_WEB_HDR_MAX);
        WinHttpAddRequestHeaders(req, wheaders, (DWORD)-1,
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, frame, flen, flen, 0)) {
        DWORD e = GetLastError();
        err = qeaf_web_winerr(e) == QEAF_HTTP_SVC_ERR_TLS ? QEAF_GRPC_ERR_TLS : QEAF_GRPC_ERR_NET;
        goto done;
    }
    if (!WinHttpReceiveResponse(req, NULL)) {
        DWORD e = GetLastError();
        err = qeaf_web_winerr(e) == QEAF_HTTP_SVC_ERR_TLS ? QEAF_GRPC_ERR_TLS : QEAF_GRPC_ERR_NET;
        goto done;
    }
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen,
                        WINHTTP_HEADER_NAME_BY_INDEX);
    for (;;) {
        DWORD avail = 0, want, readb = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) { err = QEAF_GRPC_ERR_NET; break; }
        if (avail == 0) break;
        if (body_len >= QEAF_GRPC_MAX_IO + 5) { err = QEAF_GRPC_ERR_TOO_LARGE; break; }
        want = avail;
        if (body_len + want > QEAF_GRPC_MAX_IO + 5) {
            err = QEAF_GRPC_ERR_TOO_LARGE;
            break;
        }
        if (!WinHttpReadData(req, body + body_len, want, &readb)) { err = QEAF_GRPC_ERR_NET; break; }
        if (readb == 0) break;
        body_len += readb;
    }
    if (err != 0) goto done;
    /* Only a 200 response carries a gRPC frame. Any other HTTP status is
     * mapped to grpc-status below and its body is ignored. */
    if (status == 200) {
        if (body_len >= 5) {
            size_t msg_len = ((size_t)body[1] << 24) | ((size_t)body[2] << 16) |
                             ((size_t)body[3] << 8) | (size_t)body[4];
            if (body_len < 5 + msg_len) { err = QEAF_GRPC_ERR_PROTO; goto done; }
            if (msg_len > s->resp_cap) { err = QEAF_GRPC_ERR_TOO_LARGE; goto done; }
            if (msg_len > 0 && s->resp_out != NULL) memcpy(s->resp_out, body + 5, msg_len);
            s->resp_len = msg_len;
        } else if (body_len > 0) {
            err = QEAF_GRPC_ERR_PROTO;
            goto done;
        } else {
            s->resp_len = 0;
        }
    }
    if (qeaf_grpc_query(req, L"grpc-status", text, sizeof(text)) > 0) {
        int v = 0;
        for (const char *p = text; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0');
        grpc_status = v;
    } else if (status == 404) {
        grpc_status = 12;
    } else if (status == 401) {
        grpc_status = 16;
    } else if (status == 403) {
        grpc_status = 7;
    } else if (status == 429 || status == 502 || status == 503 || status == 504) {
        grpc_status = 14;
    } else if (status != 200) {
        grpc_status = 2;
    }
    qeaf_grpc_query(req, L"grpc-message", s->message, sizeof(s->message));
    s->grpc_status = grpc_status;

done:
    free(frame);
    free(body);
    if (req != NULL) WinHttpCloseHandle(req);
    if (con != NULL) WinHttpCloseHandle(con);
    if (ses != NULL) WinHttpCloseHandle(ses);
    return err;
}

static DWORD WINAPI qeaf_grpc_worker(LPVOID param)
{
    qeaf_grpc_slot_t *s = (qeaf_grpc_slot_t *)param;
    int err = qeaf_grpc_run(s);
    s->error = err;
    InterlockedExchange(&s->phase, err == 0 ? 2 : 3);
    return 0;
}
#endif

static qeaf_grpc_slot_t *qeaf_grpc_slot(int handle)
{
    if (handle < 1 || handle > (int)QEAF_GRPC_MAX_CALLS) return NULL;
    qeaf_grpc_slot_t *s = &g_grpc[handle - 1];
    return InterlockedCompareExchange(&s->phase, 0, 0) != 0 ? s : NULL;
}

static int QEAF_APP_CALL api_grpc_call(const char *url, const void *request,
                                       size_t request_len, const char *metadata,
                                       void *response, size_t response_cap)
{
    int slot = -1;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_GRPC_ERR_PERM; }
    if (url == NULL || url[0] == '\0' || strlen(url) >= QEAF_WEB_URL_MAX ||
        request_len > QEAF_GRPC_MAX_IO || (request_len > 0 && request == NULL) ||
        (response_cap > 0 && response == NULL))
        return QEAF_GRPC_ERR_ARG;
    if (strncmp(url, "https://", 8) != 0) return QEAF_GRPC_ERR_ARG;
    if (metadata != NULL && strlen(metadata) >= QEAF_WEB_HDR_MAX)
        return QEAF_GRPC_ERR_ARG;
    for (int i = 0; i < (int)QEAF_GRPC_MAX_CALLS; i++) {
        if (InterlockedCompareExchange(&g_grpc[i].phase, 0, 0) == 0) { slot = i; break; }
    }
    if (slot < 0) return QEAF_GRPC_ERR_LIMIT;
#if defined(_WIN32)
    {
        qeaf_grpc_slot_t *s = &g_grpc[slot];
        memset(s, 0, sizeof(*s));
        strcpy(s->url, url);
        if (metadata != NULL) strcpy(s->metadata, metadata);
        if (request_len > 0) memcpy(s->req, request, request_len);
        s->req_len = request_len;
        s->resp_out = (unsigned char *)response;
        s->resp_cap = response_cap;
        InterlockedExchange(&s->phase, 1);
        s->thread = CreateThread(NULL, 0, qeaf_grpc_worker, s, 0, NULL);
        if (s->thread == NULL) {
            InterlockedExchange(&s->phase, 0);
            return QEAF_GRPC_ERR_GENERIC;
        }
        return slot + 1;
    }
#else
    (void)slot;
    return QEAF_GRPC_ERR_GENERIC;
#endif
}

static int QEAF_APP_CALL api_grpc_poll(int handle)
{
    qeaf_grpc_slot_t *s;
    LONG phase;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_GRPC_ERR_PERM; }
    s = qeaf_grpc_slot(handle);
    if (s == NULL) return QEAF_GRPC_ERR_ARG;
    phase = InterlockedCompareExchange(&s->phase, 0, 0);
    if (phase == 2) return (int)s->resp_len;
    if (phase == 3) return s->error;
    return QEAF_GRPC_ERR_AGAIN;
}

static int QEAF_APP_CALL api_grpc_status(int handle)
{
    qeaf_grpc_slot_t *s;
    LONG phase;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_GRPC_ERR_PERM; }
    s = qeaf_grpc_slot(handle);
    if (s == NULL) return QEAF_GRPC_ERR_ARG;
    phase = InterlockedCompareExchange(&s->phase, 0, 0);
    if (phase == 3) return s->error;
    if (phase != 2) return QEAF_GRPC_ERR_STATE;
    return s->grpc_status;
}

static int QEAF_APP_CALL api_grpc_message(int handle, char *out, size_t cap)
{
    qeaf_grpc_slot_t *s;
    LONG phase;
    if (!(g_granted & QEAF_PERM_NET_INTERNET)) { host_denied("net.internet"); return QEAF_GRPC_ERR_PERM; }
    if (out == NULL || cap == 0) return QEAF_GRPC_ERR_ARG;
    s = qeaf_grpc_slot(handle);
    if (s == NULL) return QEAF_GRPC_ERR_ARG;
    phase = InterlockedCompareExchange(&s->phase, 0, 0);
    if (phase != 2) return QEAF_GRPC_ERR_STATE;
    {
        size_t n = strlen(s->message);
        if (n + 1 > cap) n = cap - 1;
        memcpy(out, s->message, n);
        out[n] = '\0';
        return (int)n;
    }
}

static int QEAF_APP_CALL api_grpc_close(int handle)
{
    qeaf_grpc_slot_t *s = qeaf_grpc_slot(handle);
    if (s == NULL) return QEAF_GRPC_ERR_ARG;
#if defined(_WIN32)
    if (s->thread != NULL) {
        WaitForSingleObject(s->thread, 20000);
        CloseHandle(s->thread);
    }
#endif
    memset(s, 0, sizeof(*s));
    return 0;
}

/* ---------- ABI v14: host-brokered Bluetooth ---------- */

#ifndef WSA_E_NO_MORE
#define WSA_E_NO_MORE 10109
#endif

static int qeaf_bt_strstr_ci(const char *haystack, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0) return 1;
    for (const char *p = haystack; *p != '\0'; p++) {
        if (qeaf_permission_strnicmp(p, needle, n) == 0) return 1;
    }
    return 0;
}

static int qeaf_bt_parse_addr(const char *text, ULONGLONG *out)
{
    ULONGLONG v = 0;
    int sextets = 0, digits = 0;
    if (text == NULL) return -1;
    for (const char *p = text; *p != '\0'; p++) {
        if (*p == ':' || *p == '-') {
            if (digits == 0) return -1;
            digits = 0;
            sextets++;
            continue;
        }
        int d;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
        else return -1;
        v = (v << 4) | (ULONGLONG)d;
        if (++digits > 2) return -1;
    }
    if (digits == 0) return -1;
    sextets++;
    if (sextets != 6) return -1;
    *out = v;
    return 0;
}

static size_t qeaf_bt_format_addr(ULONGLONG addr, char *out)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t n = 0;
    for (int i = 5; i >= 0; i--) {
        unsigned byte = (unsigned)((addr >> (8 * i)) & 0xff);
        out[n++] = hex[byte >> 4];
        out[n++] = hex[byte & 0x0f];
        if (i > 0) out[n++] = ':';
    }
    out[n] = '\0';
    return n;
}

#if defined(_WIN32)
typedef struct {
    int used;
    HANDLE lookup;
    char filter[64];
} qeaf_bt_scan_slot_t;

static qeaf_bt_scan_slot_t g_bt_scan[QEAF_BT_MAX_SCANS];

static int qeaf_bt_wsa(int e)
{
    switch (e) {
    case WSAEWOULDBLOCK: return QEAF_BT_ERR_AGAIN;
    case WSAECONNREFUSED: return QEAF_BT_ERR_REFUSED;
    case WSAENOTCONN:
    case WSAECONNRESET:
    case WSAECONNABORTED:
    case WSAESHUTDOWN: return QEAF_BT_ERR_CLOSED;
    case WSAENETUNREACH:
    case WSAEHOSTUNREACH:
    case WSAENETDOWN: return QEAF_BT_ERR_UNAVAILABLE;
    default: return QEAF_BT_ERR_GENERIC;
    }
}
#endif

/* Starts a BT device discovery using Winsock NS_BTH lookup. */
static int QEAF_APP_CALL api_bt_scan_start(const char *name_filter)
{
    int slot = -1;
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (name_filter != NULL && strlen(name_filter) >= 64) return QEAF_BT_ERR_ARG;
    for (int i = 0; i < (int)QEAF_BT_MAX_SCANS; i++) {
        if (!g_bt_scan[i].used) { slot = i; break; }
    }
    if (slot < 0) return QEAF_BT_ERR_LIMIT;
#if defined(_WIN32)
    {
        WSAQUERYSETW qs;
        HANDLE h = NULL;
        memset(&qs, 0, sizeof(qs));
        qs.dwSize = sizeof(qs);
        qs.dwNameSpace = NS_BTH;
        if (WSALookupServiceBeginW(&qs, LUP_CONTAINERS | LUP_RETURN_NAME |
                                   LUP_RETURN_ADDR | LUP_RETURN_BLOB, &h) != 0)
            return QEAF_BT_ERR_UNAVAILABLE;
        memset(&g_bt_scan[slot], 0, sizeof(g_bt_scan[slot]));
        g_bt_scan[slot].used = 1;
        g_bt_scan[slot].lookup = h;
        if (name_filter != NULL) {
            strncpy(g_bt_scan[slot].filter, name_filter, sizeof(g_bt_scan[slot].filter) - 1);
            g_bt_scan[slot].filter[sizeof(g_bt_scan[slot].filter) - 1] = '\0';
        }
        return slot + 1;
    }
#else
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_scan_poll(int scan, char *out, size_t cap)
{
    qeaf_bt_scan_slot_t *sl;
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (scan < 1 || scan > (int)QEAF_BT_MAX_SCANS || !g_bt_scan[scan - 1].used)
        return QEAF_BT_ERR_ARG;
    if (out == NULL || cap < 20) return QEAF_BT_ERR_ARG;
    sl = &g_bt_scan[scan - 1];
#if defined(_WIN32)
    for (;;) {
        unsigned char raw[2048];
        WSAQUERYSETW *qs = (WSAQUERYSETW *)raw;
        DWORD len = (DWORD)sizeof(raw);
        SOCKADDR_BTH *bth;
        char name[128], addr[24];
        size_t n = 0;
        memset(raw, 0, sizeof(raw));
        if (WSALookupServiceNextW(sl->lookup, LUP_RETURN_NAME | LUP_RETURN_ADDR,
                                  &len, qs) != 0) {
            int e = WSAGetLastError();
#ifdef WSAENOMORE
            if (e == WSAENOMORE) e = WSA_E_NO_MORE;
#endif
            if (e == WSA_E_NO_MORE) return QEAF_BT_ERR_DONE;
            if (e == WSAEWOULDBLOCK) return 0;
            return QEAF_BT_ERR_UNAVAILABLE;
        }
        if (qs->lpcsaBuffer == NULL || qs->lpcsaBuffer->RemoteAddr.lpSockaddr == NULL)
            continue;
        if (qs->lpcsaBuffer->RemoteAddr.lpSockaddr->sa_family != AF_BTH) continue;
        bth = (SOCKADDR_BTH *)qs->lpcsaBuffer->RemoteAddr.lpSockaddr;
        qeaf_wide_to_ascii(qs->lpszServiceInstanceName, name, sizeof(name));
        if (sl->filter[0] != '\0' && !qeaf_bt_strstr_ci(name, sl->filter)) continue;
        qeaf_bt_format_addr((ULONGLONG)bth->btAddr, addr);
        while (addr[n] != '\0' && n + 1 < cap) { out[n] = addr[n]; n++; }
        if (n + 1 < cap) out[n++] = '\t';
        for (size_t i = 0; name[i] != '\0' && n + 1 < cap; i++) out[n++] = name[i];
        out[n] = '\0';
        return (int)n;
    }
#else
    (void)sl;
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_scan_stop(int scan)
{
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (scan < 1 || scan > (int)QEAF_BT_MAX_SCANS || !g_bt_scan[scan - 1].used)
        return QEAF_BT_ERR_ARG;
#if defined(_WIN32)
    if (g_bt_scan[scan - 1].lookup != NULL)
        WSALookupServiceEnd(g_bt_scan[scan - 1].lookup);
#endif
    memset(&g_bt_scan[scan - 1], 0, sizeof(g_bt_scan[scan - 1]));
    return 0;
}

#if defined(_WIN32)
typedef struct {
    int used;
    SOCKET fd;
    int state;
} qeaf_bt_conn_t;

static qeaf_bt_conn_t g_bt_conn[QEAF_BT_MAX_CONNECTIONS];
#endif

static int QEAF_APP_CALL api_bt_open(const char *address, uint16_t channel)
{
    int slot = -1;
    ULONGLONG addr = 0;
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (qeaf_bt_parse_addr(address, &addr) != 0) return QEAF_BT_ERR_ARG;
    if (channel == 0) channel = 1;
    if (channel > 30) return QEAF_BT_ERR_ARG;
    for (int i = 0; i < (int)QEAF_BT_MAX_CONNECTIONS; i++) {
        if (!g_bt_conn[i].used) { slot = i; break; }
    }
    if (slot < 0) return QEAF_BT_ERR_LIMIT;
#if defined(_WIN32)
    {
        SOCKET s = socket(AF_BTH, SOCK_STREAM, BTHPROTO_RFCOMM);
        SOCKADDR_BTH sa;
        u_long nb = 1;
        int rc;
        if (s == INVALID_SOCKET) return QEAF_BT_ERR_UNAVAILABLE;
        ioctlsocket(s, FIONBIO, &nb);
        memset(&sa, 0, sizeof(sa));
        sa.addressFamily = AF_BTH;
        sa.btAddr = (BTH_ADDR)addr;
        sa.port = (ULONG)channel;
        rc = connect(s, (struct sockaddr *)&sa, sizeof(sa));
        if (rc != 0) {
            int e = WSAGetLastError();
            if (e != WSAEWOULDBLOCK) {
                closesocket(s);
                return qeaf_bt_wsa(e);
            }
        }
        memset(&g_bt_conn[slot], 0, sizeof(g_bt_conn[slot]));
        g_bt_conn[slot].used = 1;
        g_bt_conn[slot].fd = s;
        g_bt_conn[slot].state = rc == 0 ? QEAF_BT_OPEN : QEAF_BT_CONNECTING;
        return slot + 1;
    }
#else
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_state(int conn)
{
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (conn < 1 || conn > (int)QEAF_BT_MAX_CONNECTIONS || !g_bt_conn[conn - 1].used)
        return QEAF_BT_ERR_ARG;
#if defined(_WIN32)
    {
        qeaf_bt_conn_t *c = &g_bt_conn[conn - 1];
        if (c->state != QEAF_BT_CONNECTING) return c->state;
        {
            fd_set wfds;
            struct timeval tv;
            int rc, soerr = 0, slen = sizeof(soerr);
            FD_ZERO(&wfds);
            FD_SET(c->fd, &wfds);
            tv.tv_sec = 0;
            tv.tv_usec = 0;
            rc = select(0, NULL, &wfds, NULL, &tv);
            if (rc <= 0) return QEAF_BT_CONNECTING;
            if (getsockopt(c->fd, SOL_SOCKET, SO_ERROR, (char *)&soerr, &slen) != 0)
                soerr = WSAGetLastError();
            if (soerr == 0) {
                c->state = QEAF_BT_OPEN;
            } else {
                closesocket(c->fd);
                c->fd = INVALID_SOCKET;
                c->state = qeaf_bt_wsa(soerr);
            }
        }
        return c->state;
    }
#else
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_send(int conn, const void *data, size_t len)
{
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (conn < 1 || conn > (int)QEAF_BT_MAX_CONNECTIONS || !g_bt_conn[conn - 1].used)
        return QEAF_BT_ERR_ARG;
    if (len > QEAF_BT_MAX_IO) len = QEAF_BT_MAX_IO;
    if (len > 0 && data == NULL) return QEAF_BT_ERR_ARG;
    if (len == 0) return 0;
#if defined(_WIN32)
    {
        qeaf_bt_conn_t *c = &g_bt_conn[conn - 1];
        int n;
        if (c->state < 0) return c->state;
        if (c->state != QEAF_BT_OPEN) return QEAF_BT_ERR_STATE;
        n = send(c->fd, (const char *)data, (int)len, 0);
        if (n == SOCKET_ERROR) return qeaf_bt_wsa(WSAGetLastError());
        return n;
    }
#else
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_recv(int conn, void *buffer, size_t cap)
{
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (conn < 1 || conn > (int)QEAF_BT_MAX_CONNECTIONS || !g_bt_conn[conn - 1].used)
        return QEAF_BT_ERR_ARG;
    if (cap > QEAF_BT_MAX_IO) cap = QEAF_BT_MAX_IO;
    if (cap > 0 && buffer == NULL) return QEAF_BT_ERR_ARG;
    if (cap == 0) return 0;
#if defined(_WIN32)
    {
        qeaf_bt_conn_t *c = &g_bt_conn[conn - 1];
        int n;
        if (c->state < 0) return c->state;
        if (c->state != QEAF_BT_OPEN) return QEAF_BT_ERR_STATE;
        n = recv(c->fd, (char *)buffer, (int)cap, 0);
        if (n == SOCKET_ERROR) return qeaf_bt_wsa(WSAGetLastError());
        return n;
    }
#else
    return QEAF_BT_ERR_UNAVAILABLE;
#endif
}

static int QEAF_APP_CALL api_bt_close(int conn)
{
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (conn < 1 || conn > (int)QEAF_BT_MAX_CONNECTIONS || !g_bt_conn[conn - 1].used)
        return QEAF_BT_ERR_ARG;
#if defined(_WIN32)
    if (g_bt_conn[conn - 1].fd != INVALID_SOCKET)
        closesocket(g_bt_conn[conn - 1].fd);
#endif
    memset(&g_bt_conn[conn - 1], 0, sizeof(g_bt_conn[conn - 1]));
    return 0;
}

static int QEAF_APP_CALL api_bt_info(char *out, size_t cap)
{
    const char *text = "Bluetooth adapter unavailable";
    size_t n;
    if (!(g_granted & QEAF_PERM_BT_USE)) { host_denied("bt.use"); return QEAF_BT_ERR_PERM; }
    if (out == NULL || cap == 0) return QEAF_BT_ERR_ARG;
#if defined(_WIN32)
    {
        WSAQUERYSETW qs;
        HANDLE h = NULL;
        memset(&qs, 0, sizeof(qs));
        qs.dwSize = sizeof(qs);
        qs.dwNameSpace = NS_BTH;
        if (WSALookupServiceBeginW(&qs, LUP_CONTAINERS | LUP_RETURN_NAME |
                                   LUP_RETURN_ADDR, &h) == 0) {
            WSALookupServiceEnd(h);
            text = "Bluetooth adapter ready";
        }
    }
#endif
    n = strlen(text);
    if (n + 1 > cap) n = cap - 1;
    memcpy(out, text, n);
    out[n] = '\0';
    return (int)n;
}

/* ---------- ABI v10/v11/v12 stubs for the Windows port ----------
 * Overlay, PCM audio and GPU are implemented by the LinuxViolet device host;
 * this headless port keeps their table slots valid but reports the matching
 * *_ERR_GENERIC so a v13/v14 module still gets the right frozen prefix. */

static int QEAF_APP_CALL api_stub_overlay_show(const qeaf_overlay_info_t *info,
                                               uint32_t *out_id)
{
    (void)info; (void)out_id;
    return QEAF_OVERLAY_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_overlay_update(uint32_t id,
                                                 const qeaf_overlay_info_t *info)
{
    (void)id; (void)info;
    return QEAF_OVERLAY_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_overlay_hide(uint32_t id)
{
    (void)id;
    return QEAF_OVERLAY_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_overlay_poll(uint32_t id, uint32_t *action_bits)
{
    (void)id; (void)action_bits;
    return QEAF_OVERLAY_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_open(uint32_t direction, uint32_t rate,
                                             uint32_t channels)
{
    (void)direction; (void)rate; (void)channels;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_write(int stream, const void *pcm,
                                              size_t bytes)
{
    (void)stream; (void)pcm; (void)bytes;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_read(int stream, void *pcm, size_t cap)
{
    (void)stream; (void)pcm; (void)cap;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_close(int stream)
{
    (void)stream;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_set_volume(uint32_t level)
{
    (void)level;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_get_volume(void)
{
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_set_route(uint32_t route)
{
    (void)route;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_audio_status(char *out, size_t cap)
{
    (void)out; (void)cap;
    return QEAF_AUDIO_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_gpu_info(qeaf_gpu_info_t *out)
{
    (void)out;
    return QEAF_GPU_ERR_GENERIC;
}

static int QEAF_APP_CALL api_stub_gpu_fill_test(uint32_t size, uint32_t pattern,
                                                uint32_t *out_first)
{
    (void)size; (void)pattern; (void)out_first;
    return QEAF_GPU_ERR_GENERIC;
}

#define QEAF_API_PREFIX_V9_FIELDS \
    api_log_utf8, api_draw_text, api_request_permission, api_read_file, api_free, \
    api_blit_pixels, api_read_file_part, api_draw_text_weighted, \
    api_layout_split_weighted, api_measure_text, api_draw_text_ex, \
    api_fill_rounded_rect, api_draw_elevation, api_write_file, api_list_dir, \
    api_remove_file, api_now_ms, api_clip_set_text, api_clip_set_uri, \
    api_clip_set_file, api_clip_peek, api_clip_count, api_clip_clear, \
    api_ime_request, api_ime_poll, api_ime_cancel, api_font_scale_percent, \
    api_net_resolve, api_net_open, api_net_state, api_net_send, api_net_recv, \
    api_net_close

#define QEAF_API_OVERLAY_FIELDS \
    api_stub_overlay_show, api_stub_overlay_update, api_stub_overlay_hide, \
    api_stub_overlay_poll

#define QEAF_API_AUDIO_FIELDS \
    api_stub_audio_open, api_stub_audio_write, api_stub_audio_read, \
    api_stub_audio_close, api_stub_audio_set_volume, api_stub_audio_get_volume, \
    api_stub_audio_set_route, api_stub_audio_status

#define QEAF_API_GPU_FIELDS \
    api_stub_gpu_info, api_stub_gpu_fill_test

#define QEAF_API_WEB_FIELDS \
    api_http_start, api_http_poll, api_http_status, api_http_header, \
    api_http_read, api_http_close, api_grpc_call, api_grpc_poll, \
    api_grpc_status, api_grpc_message, api_grpc_close

#define QEAF_API_BT_FIELDS \
    api_bt_info, api_bt_scan_start, api_bt_scan_poll, api_bt_scan_stop, \
    api_bt_open, api_bt_state, api_bt_send, api_bt_recv, api_bt_close

static const qeaf_app_api_v10 g_api_v10 = {
    sizeof(qeaf_app_api_v10), VQEAF_APP_API_V10_VERSION,
    QEAF_API_PREFIX_V9_FIELDS, QEAF_API_OVERLAY_FIELDS,
};

static const qeaf_app_api_v11 g_api_v11 = {
    sizeof(qeaf_app_api_v11), VQEAF_APP_API_V11_VERSION,
    QEAF_API_PREFIX_V9_FIELDS, QEAF_API_OVERLAY_FIELDS, QEAF_API_AUDIO_FIELDS,
};

static const qeaf_app_api_v12 g_api_v12 = {
    sizeof(qeaf_app_api_v12), VQEAF_APP_API_V12_VERSION,
    QEAF_API_PREFIX_V9_FIELDS, QEAF_API_OVERLAY_FIELDS, QEAF_API_AUDIO_FIELDS,
    QEAF_API_GPU_FIELDS,
};

static const qeaf_app_api_v13 g_api_v13 = {
    sizeof(qeaf_app_api_v13), VQEAF_APP_API_V13_VERSION,
    QEAF_API_PREFIX_V9_FIELDS, QEAF_API_OVERLAY_FIELDS, QEAF_API_AUDIO_FIELDS,
    QEAF_API_GPU_FIELDS, QEAF_API_WEB_FIELDS,
};

static const qeaf_app_api_v14 g_api_v14 = {
    sizeof(qeaf_app_api_v14), VQEAF_APP_API_V14_VERSION,
    QEAF_API_PREFIX_V9_FIELDS, QEAF_API_OVERLAY_FIELDS, QEAF_API_AUDIO_FIELDS,
    QEAF_API_GPU_FIELDS, QEAF_API_WEB_FIELDS, QEAF_API_BT_FIELDS,
};

const qeaf_app_api_v10 *qeaf_host_api_v10(void)
{
    return &g_api_v10;
}

const qeaf_app_api_v11 *qeaf_host_api_v11(void)
{
    return &g_api_v11;
}

const qeaf_app_api_v12 *qeaf_host_api_v12(void)
{
    return &g_api_v12;
}

const qeaf_app_api_v13 *qeaf_host_api_v13(void)
{
    return &g_api_v13;
}

const qeaf_app_api_v14 *qeaf_host_api_v14(void)
{
    return &g_api_v14;
}
