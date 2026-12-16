#ifndef NOVA_DOOM_SYS_STAT_H
#define NOVA_DOOM_SYS_STAT_H
#include <sys/types.h>
struct stat { unsigned int st_mode; unsigned long st_size; };
#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
int stat(const char *path, struct stat *st);
int mkdir(const char *path, mode_t mode);
#endif
