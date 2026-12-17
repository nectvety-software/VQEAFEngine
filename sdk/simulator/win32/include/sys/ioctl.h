/* No evdev on Windows: input_open() is only reached on the device path, but
 * it is still compiled, so provide the names it uses. */
#ifndef QEAF_WIN_SYS_IOCTL_H
#define QEAF_WIN_SYS_IOCTL_H
#include "win_compat.h"
#define EVIOCGNAME(len) (0)
static inline int qeaf_win_ioctl(int fd, unsigned long request, ...)
{
    (void)fd; (void)request;
    return -1;
}
#define ioctl qeaf_win_ioctl
#endif
