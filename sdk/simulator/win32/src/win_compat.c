/* Implementations of the Windows shims declared in win_compat.h. */
#include "win_compat.h"
#include "qeaf_api.h"

#include <stdio.h>
#include <string.h>

/* ---- process-wide init --------------------------------------------------- */

static void win_init(void)
{
    WSADATA data;
    (void)WSAStartup(MAKEWORD(2, 2), &data);
}

void qeaf_win_init(void)
{
    static int done;
    if(done) return;
    done = 1;
    win_init();
}

/* Runs before main() on the mingw target so winsock is ready everywhere. */
#if defined(__GNUC__)
__attribute__((constructor)) static void qeaf_win_constructor(void)
{
    qeaf_win_init();
}
#endif

/* ---- winsock wrappers ---------------------------------------------------- */

static int map_wsa_error(int code)
{
    switch(code) {
    case 0: return 0;
    case WSAEWOULDBLOCK: return QEAF_NET_ERR_AGAIN;
    case WSAEINTR: return QEAF_NET_ERR_AGAIN;
    case WSAECONNREFUSED: return QEAF_NET_ERR_REFUSED;
    case WSAETIMEDOUT: return QEAF_NET_ERR_TIMEOUT;
    case WSAENETUNREACH:
    case WSAEHOSTUNREACH:
    case WSAEHOSTDOWN:
    case WSAENETDOWN:
        return QEAF_NET_ERR_UNREACH;
    case WSAECONNRESET:
    case WSAECONNABORTED:
    case WSAENOTCONN:
    case WSAESHUTDOWN:
        return QEAF_NET_ERR_CLOSED;
    default:
        return QEAF_NET_ERR_GENERIC;
    }
}

int qeaf_sock_last_error(void)
{
    return map_wsa_error(WSAGetLastError());
}

qeaf_sock_t qeaf_sock_open(int type)
{
    SOCKET s = socket(AF_INET, type, 0);
    return s == INVALID_SOCKET ? QEAF_SOCK_INVALID : (qeaf_sock_t)s;
}

int qeaf_sock_nonblock(qeaf_sock_t s)
{
    u_long mode = 1;
    return ioctlsocket((SOCKET)s, FIONBIO, &mode) == 0 ? 0 : -1;
}

int qeaf_sock_connect(qeaf_sock_t s, const struct sockaddr *sa, int len)
{
    return connect((SOCKET)s, sa, len);
}

int qeaf_sock_wait_write(qeaf_sock_t s)
{
    WSAPOLLFD pfd;
    pfd.fd = (SOCKET)s;
    pfd.events = POLLOUT;
    pfd.revents = 0;
    int rc = WSAPoll(&pfd, 1, 0);
    if(rc <= 0) return rc;
    return (pfd.revents & (POLLOUT | POLLERR | POLLHUP)) ? 1 : 0;
}

int qeaf_sock_soerror(qeaf_sock_t s)
{
    int err = 0;
    int len = (int)sizeof(err);
    if(getsockopt((SOCKET)s, SOL_SOCKET, SO_ERROR, (char *)&err, &len) != 0)
        err = WSAGetLastError();
    return map_wsa_error(err);
}

int qeaf_sock_send(qeaf_sock_t s, const void *data, int len)
{
    return send((SOCKET)s, (const char *)data, len, 0);
}

int qeaf_sock_recv(qeaf_sock_t s, void *buffer, int cap)
{
    return recv((SOCKET)s, (char *)buffer, cap, 0);
}

int qeaf_sock_close(qeaf_sock_t s)
{
    if(s == QEAF_SOCK_INVALID) return -1;
    return closesocket((SOCKET)s) == 0 ? 0 : -1;
}

/* ---- time ---------------------------------------------------------------- */

int qeaf_clock_gettime(int clock_id, struct timespec *ts)
{
    (void)clock_id;
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if(frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    ts->tv_sec = (time_t)(counter.QuadPart / frequency.QuadPart);
    ts->tv_nsec = (long)((counter.QuadPart % frequency.QuadPart) * 1000000000LL /
                         frequency.QuadPart);
    return 0;
}

/* ---- memory mapping ------------------------------------------------------ */

static DWORD protection_for(int prot)
{
    int read = (prot & PROT_READ) != 0;
    int write = (prot & PROT_WRITE) != 0;
    int exec = (prot & PROT_EXEC) != 0;
    if(exec && write) return PAGE_EXECUTE_READWRITE;
    if(exec && read) return PAGE_EXECUTE_READ;
    if(exec) return PAGE_EXECUTE;
    if(write) return PAGE_READWRITE;
    if(read) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

void *mmap(void *addr, size_t len, int prot, int flags, int fd, long offset)
{
    (void)flags;
    (void)fd;
    (void)offset;
    void *p = VirtualAlloc(addr, len, MEM_COMMIT | MEM_RESERVE,
                          protection_for(prot));
    return p != NULL ? p : MAP_FAILED;
}

int munmap(void *addr, size_t len)
{
    (void)len;
    return VirtualFree(addr, 0, MEM_RELEASE) ? 0 : -1;
}

int mprotect(void *addr, size_t len, int prot)
{
    DWORD old = 0;
    return VirtualProtect(addr, len, protection_for(prot), &old) ? 0 : -1;
}

long sysconf(int name)
{
    if(name == _SC_PAGESIZE) {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        return (long)info.dwPageSize;
    }
    return -1;
}

/* ---- misc ---------------------------------------------------------------- */

void sync(void) {}

struct tm *localtime_r(const time_t *t, struct tm *out)
{
    struct tm *p = localtime(t);
    if(p == NULL) return NULL;
    *out = *p;
    return out;
}

char *qeaf_realpath(const char *path, char *resolved)
{
    /* 700 matches the only caller's buffer (qeaf_host.c file paths). */
    return _fullpath(resolved, path, 700);
}
