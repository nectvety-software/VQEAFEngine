/* Minimal freestanding stdio for the Doom QEAPP. Only the WAD file and
 * printf-style formatting used by the game are implemented. */
#ifndef NOVA_DOOM_STDIO_H
#define NOVA_DOOM_STDIO_H
#include <stddef.h>
#include <stdarg.h>

typedef struct nova_FILE FILE;
extern FILE *stdin, *stdout, *stderr;

#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

FILE *fopen(const char *path, const char *mode);
int fclose(FILE *f);
size_t fread(void *ptr, size_t size, size_t nmemb, FILE *f);
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *f);
int fseek(FILE *f, long offset, int whence);
long ftell(FILE *f);
int feof(FILE *f);
int fflush(FILE *f);
int ferror(FILE *f);
char *fgets(char *s, int size, FILE *f);
int fgetc(FILE *f);
int fputc(int c, FILE *f);
int putchar(int c);
int puts(const char *s);

int printf(const char *fmt, ...);
int fprintf(FILE *f, const char *fmt, ...);
int vfprintf(FILE *f, const char *fmt, va_list ap);
int sprintf(char *buf, const char *fmt, ...);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int sscanf(const char *s, const char *fmt, ...);

int remove(const char *path);
int rename(const char *oldpath, const char *newpath);

#endif
