#ifndef NOVA_DOOM_UNISTD_H
#define NOVA_DOOM_UNISTD_H
#include <stddef.h>
typedef long ssize_t;
typedef int pid_t;
int close(int fd);
ssize_t read(int fd, void *buf, size_t n);
ssize_t write(int fd, const void *buf, size_t n);
unsigned int sleep(unsigned int s);
int usleep(unsigned int us);
#endif
