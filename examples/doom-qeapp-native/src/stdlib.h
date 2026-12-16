#ifndef NOVA_DOOM_STDLIB_H
#define NOVA_DOOM_STDLIB_H
#include <stddef.h>

void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *ptr, size_t size);
void free(void *ptr);

int atoi(const char *s);
double atof(const char *s);
double strtod(const char *s, char **end);
long atol(const char *s);
long strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);

int abs(int v);
long labs(long v);
void qsort(void *base, size_t n, size_t size,
	   int (*cmp)(const void *, const void *));

char *getenv(const char *name);
int putenv(char *string);
int system(const char *cmd);

void exit(int status) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

#endif
