/* Freestanding libc subset for the Doom QEAPP.
 *
 * Doom uses a zone allocator, stdio for the WAD and a lot of printf-family
 * formatting for menus/HUD. This file provides the smallest set that makes
 * those paths work without a host libc. No syscalls: file I/O is the WAD
 * image loaded once through read_file(), and every other file operation is
 * a harmless stub (no config/save support).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

int errno;

/* ---------------- allocator ---------------- */

#define NOVA_HEAP_SIZE (6u * 1024u * 1024u + 512u * 1024u)
#define NOVA_ALIGN 16u
typedef struct nova_block {
	size_t size;
	struct nova_block *next;
	int free;
} nova_block;

static unsigned char nova_heap[NOVA_HEAP_SIZE] __attribute__((aligned(16)));
static nova_block *nova_head;
extern void nova_doom_abort(int status);

static void nova_heap_init(void)
{
	if (nova_head != NULL)
		return;
	nova_head = (nova_block *)nova_heap;
	nova_head->size = NOVA_HEAP_SIZE - sizeof(nova_block);
	nova_head->next = NULL;
	nova_head->free = 1;
}

void *malloc(size_t size)
{
	nova_heap_init();
	if (size == 0)
		return NULL;
	size = (size + NOVA_ALIGN - 1) & ~(size_t)(NOVA_ALIGN - 1);
	for (nova_block *b = nova_head; b != NULL; b = b->next) {
		if (!b->free || b->size < size)
			continue;
		if (b->size >= size + sizeof(nova_block) + NOVA_ALIGN) {
			nova_block *n = (nova_block *)((unsigned char *)b +
						       sizeof(nova_block) + size);
			n->size = b->size - size - sizeof(nova_block);
			n->next = b->next;
			n->free = 1;
			b->size = size;
			b->next = n;
		}
		b->free = 0;
		return (unsigned char *)b + sizeof(nova_block);
	}
	return NULL;
}

void free(void *ptr)
{
	if (ptr == NULL)
		return;
	nova_block *b = (nova_block *)((unsigned char *)ptr - sizeof(nova_block));
	b->free = 1;
	for (b = nova_head; b != NULL; b = b->next) {
		if (b->free && b->next != NULL && b->next->free) {
			b->size += sizeof(nova_block) + b->next->size;
			b->next = b->next->next;
		}
	}
}

void *calloc(size_t nmemb, size_t size)
{
	if (nmemb != 0 && size > (size_t)-1 / nmemb)
		return NULL;
	size_t total = nmemb * size;
	void *p = malloc(total);
	if (p != NULL)
		memset(p, 0, total);
	return p;
}

void *realloc(void *ptr, size_t size)
{
	if (ptr == NULL)
		return malloc(size);
	if (size == 0) {
		free(ptr);
		return NULL;
	}
	nova_block *b = (nova_block *)((unsigned char *)ptr - sizeof(nova_block));
	if (b->size >= size)
		return ptr;
	void *n = malloc(size);
	if (n == NULL)
		return NULL;
	memcpy(n, ptr, b->size);
	free(ptr);
	return n;
}

/* ---------------- strings ---------------- */

void *memcpy(void *dst, const void *src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;
	while (n--)
		*d++ = *s++;
	return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;
	if (d < s) {
		while (n--)
			*d++ = *s++;
	} else {
		d += n;
		s += n;
		while (n--)
			*--d = *--s;
	}
	return dst;
}

void *memset(void *dst, int c, size_t n)
{
	unsigned char *d = dst;
	while (n--)
		*d++ = (unsigned char)c;
	return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const unsigned char *x = a, *y = b;
	while (n--) {
		if (*x != *y)
			return (int)*x - (int)*y;
		x++;
		y++;
	}
	return 0;
}

size_t strlen(const char *s)
{
	size_t n = 0;
	while (s[n] != '\0')
		n++;
	return n;
}

int strcmp(const char *a, const char *b)
{
	while (*a != '\0' && *a == *b) {
		a++;
		b++;
	}
	return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	while (n != 0 && *a != '\0' && *a == *b) {
		a++;
		b++;
		n--;
	}
	if (n == 0)
		return 0;
	return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

char *strcpy(char *dst, const char *src)
{
	char *d = dst;
	while ((*d++ = *src++) != '\0')
		;
	return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
	size_t i = 0;
	while (i < n && src[i] != '\0') {
		dst[i] = src[i];
		i++;
	}
	while (i < n)
		dst[i++] = '\0';
	return dst;
}

char *strcat(char *dst, const char *src)
{
	char *d = dst + strlen(dst);
	strcpy(d, src);
	return dst;
}

char *strchr(const char *s, int c)
{
	for (; *s != '\0'; s++)
		if (*s == (char)c)
			return (char *)s;
	return (c == 0) ? (char *)s : NULL;
}

char *strrchr(const char *s, int c)
{
	const char *last = NULL;
	for (; *s != '\0'; s++)
		if (*s == (char)c)
			last = s;
	return (c == 0) ? (char *)s : (char *)last;
}

char *strstr(const char *hay, const char *needle)
{
	size_t n = strlen(needle);
	if (n == 0)
		return (char *)hay;
	for (; *hay != '\0'; hay++)
		if (strncmp(hay, needle, n) == 0)
			return (char *)hay;
	return NULL;
}

char *strdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *p = malloc(n);
	if (p != NULL)
		memcpy(p, s, n);
	return p;
}

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int strcasecmp(const char *a, const char *b)
{
	while (*a != '\0' && lower((unsigned char)*a) == lower((unsigned char)*b)) {
		a++;
		b++;
	}
	return lower((unsigned char)*a) - lower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n)
{
	while (n != 0 && *a != '\0' &&
	       lower((unsigned char)*a) == lower((unsigned char)*b)) {
		a++;
		b++;
		n--;
	}
	if (n == 0)
		return 0;
	return lower((unsigned char)*a) - lower((unsigned char)*b);
}

/* ---------------- formatted output ---------------- */

struct out {
	char *buf;
	size_t cap;
	size_t len;
};

static void out_ch(struct out *o, char c)
{
	if (o->len + 1 < o->cap && o->buf != NULL)
		o->buf[o->len] = c;
	o->len++;
}

static void out_str(struct out *o, const char *s, int precision)
{
	int n = 0;
	while (s[n] != '\0' && (precision < 0 || n < precision))
		n++;
	for (int i = 0; i < n; i++)
		out_ch(o, s[i]);
}

static void out_pad(struct out *o, char c, int n)
{
	while (n-- > 0)
		out_ch(o, c);
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	struct out o = { buf, size, 0 };
	for (const char *p = fmt; *p != '\0'; p++) {
		if (*p != '%') {
			out_ch(&o, *p);
			continue;
		}
		p++;
		if (*p == '%') {
			out_ch(&o, '%');
			continue;
		}
		int left = 0, zero = 0, plus = 0, space = 0;
		while (*p == '-' || *p == '0' || *p == '+' || *p == ' ') {
			if (*p == '-') left = 1;
			if (*p == '0') zero = 1;
			if (*p == '+') plus = 1;
			if (*p == ' ') space = 1;
			p++;
		}
		int width = 0;
		while (*p >= '0' && *p <= '9') {
			width = width * 10 + (*p - '0');
			p++;
		}
		int precision = -1;
		if (*p == '.') {
			p++;
			precision = 0;
			while (*p >= '0' && *p <= '9') {
				precision = precision * 10 + (*p - '0');
				p++;
			}
		}
		int lng = 0;
		while (*p == 'l' || *p == 'h' || *p == 'z') {
			if (*p == 'l') lng++;
			p++;
		}
		char tmp[32];
		int n = 0;
		if (*p == 's') {
			const char *s = va_arg(ap, const char *);
			if (s == NULL) s = "(null)";
			int sl = 0;
			while (s[sl] != '\0' && (precision < 0 || sl < precision))
				sl++;
			if (!left) out_pad(&o, ' ', width - sl);
			out_str(&o, s, precision);
			if (left) out_pad(&o, ' ', width - sl);
		} else if (*p == 'c') {
			char c = (char)va_arg(ap, int);
			if (!left) out_pad(&o, ' ', width - 1);
			out_ch(&o, c);
			if (left) out_pad(&o, ' ', width - 1);
		} else if (*p == 'd' || *p == 'i' || *p == 'u' || *p == 'x' ||
			   *p == 'X' || *p == 'o' || *p == 'p') {
			unsigned long long uv;
			if (*p == 'd' || *p == 'i') {
				long long sv;
				if (lng >= 2) sv = va_arg(ap, long long);
				else if (lng == 1) sv = va_arg(ap, long);
				else sv = va_arg(ap, int);
				int neg = sv < 0;
				uv = neg ? (unsigned long long)(-sv) : (unsigned long long)sv;
				if (neg) plus = -1;
			} else {
				if (lng >= 2) uv = va_arg(ap, unsigned long long);
				else if (lng == 1) uv = va_arg(ap, unsigned long);
				else if (*p == 'p') uv = (unsigned long)va_arg(ap, void *);
				else uv = va_arg(ap, unsigned int);
			}
			int base = (*p == 'x' || *p == 'X') ? 16 : (*p == 'o' ? 8 : 10);
			do {
				int d = (int)(uv % (unsigned)base);
				tmp[n++] = (char)(d < 10 ? '0' + d : (tolower(*p) == 'x' ? 'a' : 'A') + d - 10);
				uv /= (unsigned)base;
			} while (uv != 0);
			int digits = n;
			if (precision > digits) {
				while (n < precision) tmp[n++] = '0';
			}
			if (plus == -1 || plus == 1 || space) {
				if (n < (int)sizeof(tmp) - 1) {
					tmp[n++] = plus == -1 ? '-' : (plus == 1 ? '+' : ' ');
				}
			}
			if (*p == 'p') {
				if (n < (int)sizeof(tmp) - 2) { tmp[n++] = 'x'; tmp[n++] = '0'; }
			}
			int total = n;
			if (!left) {
				if (zero && precision < 0)
					out_pad(&o, '0', width - total);
				else
					out_pad(&o, ' ', width - total);
			}
			while (n > 0)
				out_ch(&o, tmp[--n]);
			if (left)
				out_pad(&o, ' ', width - total);
		} else if (*p == '\0') {
			break;
		} else {
			out_ch(&o, '%');
			out_ch(&o, *p);
		}
	}
	if (size > 0 && buf != NULL)
		buf[o.len < size ? o.len : size - 1] = '\0';
	return (int)o.len;
}

int snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return n;
}

int sprintf(char *buf, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(buf, (size_t)-1, fmt, ap);
	va_end(ap);
	return n;
}

int printf(const char *fmt, ...) { (void)fmt; return 0; }
int fprintf(FILE *f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
int vfprintf(FILE *f, const char *fmt, va_list ap) { (void)f; (void)fmt; (void)ap; return 0; }
int puts(const char *s) { (void)s; return 0; }
int putchar(int c) { (void)c; return c; }

int sscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int count = 0;
	while (*fmt != '\0') {
		if (isspace((unsigned char)*fmt)) {
			while (isspace((unsigned char)*s)) s++;
			fmt++;
			continue;
		}
		if (*fmt != '%') {
			if (*s != *fmt) break;
			s++; fmt++;
			continue;
		}
		fmt++;
		int width = 0;
		while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
		while (*fmt == 'l' || *fmt == 'h') fmt++;
		if (*fmt == 's') {
			char *dst = va_arg(ap, char *);
			while (isspace((unsigned char)*s)) s++;
			int n = 0;
			while (*s != '\0' && !isspace((unsigned char)*s) &&
			       (width == 0 || n < width))
				dst[n++] = *s++;
			dst[n] = '\0';
			count++;
		} else if (*fmt == 'c') {
			char *dst = va_arg(ap, char *);
			*dst = *s++;
			count++;
		} else if (*fmt == 'd' || *fmt == 'i' || *fmt == 'u' ||
			   *fmt == 'x' || *fmt == 'X' || *fmt == 'o') {
			int base = (*fmt == 'x' || *fmt == 'X') ? 16 : (*fmt == 'o' ? 8 : 10);
			int neg = 0;
			while (isspace((unsigned char)*s)) s++;
			if (*s == '-') { neg = 1; s++; }
			else if (*s == '+') s++;
			unsigned long v = 0;
			int any = 0;
			while (1) {
				int d;
				if (*s >= '0' && *s <= '9') d = *s - '0';
				else if (base == 16 && *s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
				else if (base == 16 && *s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
				else break;
				if (d >= base) break;
				v = v * (unsigned)base + (unsigned)d;
				s++; any = 1;
			}
			if (!any) break;
			int *out = va_arg(ap, int *);
			*out = neg ? -(int)v : (int)v;
			count++;
		} else {
			break;
		}
		fmt++;
	}
	va_end(ap);
	return count;
}

/* ---------------- stdio ---------------- */

struct nova_FILE {
	const unsigned char *data;
	size_t size;
	size_t pos;
	int eof;
};

static struct nova_FILE wad_file;
static FILE sink_file;
FILE *stdin = &sink_file;
FILE *stdout = &sink_file;
FILE *stderr = &sink_file;

extern const unsigned char *nova_wad_data;
extern size_t nova_wad_size;

static int ends_with(const char *s, const char *suffix)
{
	size_t ls = strlen(s), lf = strlen(suffix);
	return ls >= lf && strcmp(s + ls - lf, suffix) == 0;
}

FILE *fopen(const char *path, const char *mode)
{
	(void)mode;
	if (path != NULL && nova_wad_data != NULL &&
	    (strcmp(path, "doom1.wad") == 0 || ends_with(path, "/doom1.wad"))) {
		wad_file.data = nova_wad_data;
		wad_file.size = nova_wad_size;
		wad_file.pos = 0;
		wad_file.eof = 0;
		return &wad_file;
	}
	return NULL;
}

int fclose(FILE *f) { (void)f; return 0; }

size_t fread(void *ptr, size_t size, size_t nmemb, FILE *f)
{
	if (f == NULL || f->data == NULL || size == 0)
		return 0;
	size_t want = size * nmemb;
	size_t left = f->size - f->pos;
	if (want > left)
		want = left;
	memcpy(ptr, f->data + f->pos, want);
	f->pos += want;
	if (f->pos >= f->size)
		f->eof = 1;
	return want / size;
}

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *f)
{
	(void)ptr; (void)size; (void)nmemb; (void)f;
	return 0;
}

int fseek(FILE *f, long offset, int whence)
{
	if (f == NULL)
		return -1;
	long base = whence == SEEK_SET ? 0 : (whence == SEEK_END ? (long)f->size : (long)f->pos);
	long np = base + offset;
	if (np < 0)
		np = 0;
	if ((size_t)np > f->size)
		np = (long)f->size;
	f->pos = (size_t)np;
	f->eof = f->pos >= f->size;
	return 0;
}

long ftell(FILE *f) { return f ? (long)f->pos : -1; }
int feof(FILE *f) { return f ? f->eof : 1; }
int fflush(FILE *f) { (void)f; return 0; }
int ferror(FILE *f) { (void)f; return 0; }

char *fgets(char *s, int size, FILE *f)
{
	if (s == NULL || size <= 0 || f == NULL || f->data == NULL)
		return NULL;
	int n = 0;
	while (n < size - 1 && f->pos < f->size) {
		char c = (char)f->data[f->pos++];
		s[n++] = c;
		if (c == '\n')
			break;
	}
	if (n == 0)
		return NULL;
	s[n] = '\0';
	return s;
}

int fgetc(FILE *f)
{
	if (f == NULL || f->data == NULL || f->pos >= f->size)
		return EOF;
	return f->data[f->pos++];
}

int fputc(int c, FILE *f) { (void)f; return c; }
int remove(const char *path) { (void)path; return -1; }
int rename(const char *a, const char *b) { (void)a; (void)b; return -1; }

/* ---------------- conversions / misc ---------------- */

int atoi(const char *s) { return (int)strtol(s, NULL, 10); }

double strtod(const char *s, char **end)
{
	while (isspace((unsigned char)*s)) s++;
	int neg = 0;
	if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
	double v = 0;
	while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
	if (*s == '.') {
		s++;
		double f = 0.1;
		while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * f; f *= 0.1; }
	}
	if (end != NULL) *end = (char *)s;
	return neg ? -v : v;
}

double atof(const char *s) { return strtod(s, NULL); }
long atol(const char *s) { return strtol(s, NULL, 10); }

long strtol(const char *s, char **end, int base)
{
	unsigned long v = strtoul(s, end, base);
	return (long)v;
}

unsigned long strtoul(const char *s, char **end, int base)
{
	while (isspace((unsigned char)*s)) s++;
	int neg = 0;
	if (*s == '-') { neg = 1; s++; }
	else if (*s == '+') s++;
	if (base == 0) {
		if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
		else if (s[0] == '0') { base = 8; }
		else base = 10;
	}
	unsigned long v = 0;
	int any = 0;
	while (1) {
		int d;
		if (*s >= '0' && *s <= '9') d = *s - '0';
		else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
		else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
		else break;
		if (d >= base) break;
		v = v * (unsigned)base + (unsigned)d;
		s++; any = 1;
	}
	if (end != NULL)
		*end = (char *)(any ? s : s);
	return neg ? (unsigned long)(-(long)v) : v;
}

int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }

void qsort(void *base, size_t n, size_t size,
	   int (*cmp)(const void *, const void *))
{
	unsigned char *a = base;
	unsigned char tmp[64];
	if (size > sizeof(tmp))
		return;
	for (size_t i = 1; i < n; i++) {
		memcpy(tmp, a + i * size, size);
		size_t j = i;
		while (j > 0 && cmp(a + (j - 1) * size, tmp) > 0) {
			memcpy(a + j * size, a + (j - 1) * size, size);
			j--;
		}
		memcpy(a + j * size, tmp, size);
	}
}

char *getenv(const char *name) { (void)name; return NULL; }
int putenv(char *s) { (void)s; return 0; }
int system(const char *cmd) { (void)cmd; return 0; }
time_t time(time_t *out) { if (out) *out = 0; return 0; }

/* Fatal path: never return, but do not hammer the CPU. `wfi` exists only on
 * arm64; x86 has `pause`, and other targets just spin on the empty loop. */
static _Noreturn void halt_forever(void)
{
	for (;;) {
#if defined(__aarch64__)
		__asm__ volatile("wfi");
#elif defined(__x86_64__) || defined(__i386__)
		__asm__ volatile("pause");
#endif
	}
}

void exit(int status)
{
	nova_doom_abort(status);
	/* Do not spin: a fatal Doom state must leave the CPU (and SSH) alive. */
	halt_forever();
}

void abort(void)
{
	nova_doom_abort(-1);
	halt_forever();
}

/* POSIX stubs used only by guard code. */
int open(const char *p, int f, ...) { (void)p; (void)f; return -1; }
int close(int fd) { (void)fd; return -1; }
ssize_t read(int fd, void *b, size_t n) { (void)fd; (void)b; (void)n; return -1; }
ssize_t write(int fd, const void *b, size_t n) { (void)fd; (void)b; (void)n; return -1; }
unsigned int sleep(unsigned int s) { (void)s; return 0; }
int usleep(unsigned int u) { (void)u; return 0; }
int stat(const char *p, struct stat *st) { (void)p; (void)st; return -1; }
int mkdir(const char *p, mode_t mode) { (void)p; (void)mode; return -1; }
sighandler_t signal(int sig, sighandler_t h) { (void)sig; (void)h; return 0; }
int raise(int sig) { (void)sig; return 0; }

/* ---------------- math ---------------- */

double fabs(double x) { return x < 0 ? -x : x; }
float fabsf(float x) { return x < 0 ? -x : x; }

double sqrt(double x)
{
	if (x <= 0)
		return 0;
	double r = x > 1 ? x : 1;
	for (int i = 0; i < 24; i++)
		r = 0.5 * (r + x / r);
	return r;
}

static double norm_angle(double x)
{
	while (x > M_PI) x -= 2 * M_PI;
	while (x < -M_PI) x += 2 * M_PI;
	return x;
}

double sin(double x)
{
	x = norm_angle(x);
	double x2 = x * x;
	double term = x, sum = x;
	for (int i = 1; i < 10; i++) {
		term *= -x2 / ((2 * i) * (2 * i + 1));
		sum += term;
	}
	return sum;
}

double cos(double x) { return sin(x + M_PI / 2); }
double tan(double x) { double c = cos(x); return c == 0 ? 0 : sin(x) / c; }
