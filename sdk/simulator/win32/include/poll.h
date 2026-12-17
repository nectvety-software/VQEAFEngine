/* winsock2.h already defines pollfd/POLL* for WSAPoll; the ported host code
 * uses qeaf_sock_wait_write() instead of poll(), so this header only keeps
 * the include working. */
#ifndef QEAF_WIN_POLL_H
#define QEAF_WIN_POLL_H
#include "win_compat.h"
#endif
