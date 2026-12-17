/* Windows compatibility layer for the LinuxViolet QEAF host runtime port.
 *
 * Force-included (-include win_compat.h) so the copied runtime sources keep
 * their POSIX shape: this header maps CRT names, provides the missing POSIX
 * pieces (mmap/mprotect, monotonic clock, poll) and switches socket calls to
 * the winsock helpers in win_compat.c. Headers only - implementations live in
 * src/win_compat.c.
 */
#ifndef QEAF_WIN_COMPAT_H
#define QEAF_WIN_COMPAT_H

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>

/* CRT aliases. Sockets are closed with qeaf_sock_close(), never close(). */
#define open _open
#define read _read
#define write _write
#define unlink _unlink
#define mkdir(p, m) _mkdir(p)
#define rmdir _rmdir
#define getpid _getpid
#define fsync _commit

#ifndef SIGQUIT
#define SIGQUIT 3
#endif
#ifndef SIGSTOP
#define SIGSTOP 19
#endif
#ifndef EHOSTDOWN
#define EHOSTDOWN 10065
#endif

void sync(void);
struct tm *localtime_r(const time_t *t, struct tm *out);

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif

/* ---- sockets (qeaf_host.c uses these instead of raw POSIX calls) -------- */
typedef intptr_t qeaf_sock_t;
#define QEAF_SOCK_INVALID ((qeaf_sock_t)-1)

void qeaf_win_init(void);
qeaf_sock_t qeaf_sock_open(int type);
int qeaf_sock_nonblock(qeaf_sock_t s);
int qeaf_sock_connect(qeaf_sock_t s, const struct sockaddr *sa, int len);
int qeaf_sock_wait_write(qeaf_sock_t s);
int qeaf_sock_soerror(qeaf_sock_t s);
int qeaf_sock_send(qeaf_sock_t s, const void *data, int len);
int qeaf_sock_recv(qeaf_sock_t s, void *buffer, int cap);
int qeaf_sock_close(qeaf_sock_t s);
/* Maps the last winsock error to a QEAF_NET_ERR_* value. */
int qeaf_sock_last_error(void);

/* ---- time --------------------------------------------------------------- */
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
int qeaf_clock_gettime(int clock_id, struct timespec *ts);
#define clock_gettime qeaf_clock_gettime

/* ---- memory mapping (qen_loader.c) -------------------------------------- */
#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define PROT_EXEC 0x4
#define MAP_PRIVATE 0x2
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void *)-1)
void *mmap(void *addr, size_t len, int prot, int flags, int fd, long offset);
int munmap(void *addr, size_t len);
int mprotect(void *addr, size_t len, int prot);
#define _SC_PAGESIZE 30
long sysconf(int name);

/* ---- misc -------------------------------------------------------------- */
char *qeaf_realpath(const char *path, char *resolved);
#define realpath qeaf_realpath
#define WIFEXITED(s) (1)
#define WEXITSTATUS(s) (s)

#endif /* _WIN32 */
#endif /* QEAF_WIN_COMPAT_H */
