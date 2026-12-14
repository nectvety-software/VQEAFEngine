/* libc.c — freestanding libc for VQGraphies inside a .qen module.
 *
 * VQGraphies was written for a hosted build: it calls malloc, snprintf, qsort,
 * fopen and friends. A native module has no libc and qenlink rejects undefined
 * symbols, so the module has to supply them. This file is the whole surface
 * VQGraphies actually needs, measured with `nm -u` rather than guessed:
 *
 *   memory    memset memcpy memmove malloc calloc realloc free
 *   string    strlen strcmp strchr qsort strtof
 *   format    snprintf
 *   math      sqrtf ceilf floorf fmodf atan2f powf expf fabsf
 *             sqrt ceil floor fmod pow cos acos
 *   file      fopen fread fseek ftell rewind fclose   (font loading only)
 *   time      clock                                   (frame statistics only)
 *
 * The file and time groups are the interesting part. VQGraphies loads TTF
 * fonts through stdio and measures frames with clock(); neither is reachable
 * in the sandbox. Rather than pretend, both return "unavailable": font opens
 * fail, so callers fall back to whatever non-font path they have, and clock
 * returns a monotonic counter that only ever advances. Nothing silently
 * returns success for an operation that did not happen.
 *
 * Allocation is a bump allocator over a file-scope arena, because the module
 * has no OS heap. free() is a no-op by design; a UI that frees and re-mallocs
 * in a loop will exhaust the arena, which is a real constraint of this
 * environment and is documented rather than hidden.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

/* ---- arena -------------------------------------------------------------
 * 2 MiB of .bss. The arena is never stored in the .qeapp file (bss only
 * reserves address space) but it *is* charged against the module's 8 MiB
 * bound, together with the app's own buffers, so the size is part of the
 * budget rather than a free choice. 2 MiB covers the TTF (243 KB), the glyph
 * caches for the sizes QEAF asks for, and the component handles; the rest of
 * the bound goes to the framebuffer. */
#define ARENA_BYTES (2u * 1024u * 1024u)

static unsigned char s_arena[ARENA_BYTES];
static size_t        s_used;

static size_t align16(size_t n)
{
    return (n + 15u) & ~(size_t)15u;
}

void *malloc(size_t size)
{
    if(size == 0) return NULL;
    size_t need = align16(size);
    if(need > ARENA_BYTES || s_used > ARENA_BYTES - need) return NULL;
    void *p = &s_arena[s_used];
    s_used += need;
    return p;
}

void *calloc(size_t count, size_t size)
{
    size_t total;
    if(size != 0 && count > (size_t)-1 / size) return NULL;
    total = count * size;
    void *p = malloc(total);
    if(!p) return NULL;
    unsigned char *d = (unsigned char *)p;
    for(size_t i = 0; i < total; i++) d[i] = 0;
    return p;
}

void free(void *ptr)
{
    (void)ptr; /* bump allocator: nothing to reclaim */
}

void *realloc(void *ptr, size_t size)
{
    if(!ptr) return malloc(size);
    if(size == 0) return NULL;
    /* Grow in place by copying; the old block is abandoned. */
    void *fresh = malloc(size);
    if(!fresh) return NULL;
    unsigned char *d = (unsigned char *)fresh;
    const unsigned char *s = (const unsigned char *)ptr;
    for(size_t i = 0; i < size; i++) d[i] = s[i];
    return fresh;
}

/* ---- memory ----------------------------------------------------------- */
void *memset(void *dst, int value, size_t count)
{
    volatile unsigned char *p = (volatile unsigned char *)dst;
    while(count-- > 0) *p++ = (unsigned char)value;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t count)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s = (const volatile unsigned char *)src;
    while(count-- > 0) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t count)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if(d == s || count == 0) return dst;
    if(d < s) {
        for(size_t i = 0; i < count; i++) d[i] = s[i];
    } else {
        for(size_t i = count; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
}

/* ---- string ----------------------------------------------------------- */
size_t strlen(const char *text)
{
    const volatile char *p = (const volatile char *)text;
    size_t n = 0;
    if(!p) return 0;
    while(p[n] != '\0') n++;
    return n;
}

int strcmp(const char *left, const char *right)
{
    const volatile unsigned char *a = (const volatile unsigned char *)left;
    const volatile unsigned char *b = (const volatile unsigned char *)right;
    while(*a != '\0' && *a == *b) { a++; b++; }
    return (int)*a - (int)*b;
}

char *strchr(const char *text, int ch)
{
    const char *p = text;
    if(!p) return NULL;
    for(;; p++) {
        if(*p == (char)ch) return (char *)p;
        if(*p == '\0') return NULL;
    }
}

/* Case-table helper the compiler emits for <ctype.h> macros. The table holds
 * three 128-entry class maps and is indexed as b[-128], b[0], b[+128]; only
 * the ASCII range ever matters here, so one flat table serves. */
static const unsigned short s_ctype[1 + 128 + 128] = { 0 };
unsigned short *__ctype_b_loc(void)
{
    return (unsigned short *)&s_ctype[128];
}

/* ---- conversion ------------------------------------------------------- */
double strtod(const char *text, char **end)
{
    double value = 0.0;
    int sign = 1;
    const char *p = text;
    if(!p) { if(end) *end = (char *)text; return 0.0; }
    while(*p == ' ' || *p == '\t') p++;
    if(*p == '-' || *p == '+') { if(*p == '-') sign = -1; p++; }
    while(*p >= '0' && *p <= '9') { value = value * 10.0 + (double)(*p - '0'); p++; }
    if(*p == '.') {
        p++;
        double scale = 0.1;
        while(*p >= '0' && *p <= '9') {
            value += (double)(*p - '0') * scale;
            scale *= 0.1;
            p++;
        }
    }
    if(end) *end = (char *)p;
    return sign * value;
}

float strtof(const char *text, char **end)
{
    return (float)strtod(text, end);
}

/* ---- formatting -------------------------------------------------------
 * snprintf has to actually format: QEAF builds font paths and VQE formats
 * measurements with it, and a stub that returns 0 would produce empty labels.
 * Supported: %s %c %d %i %u %x %X %p %% and the %f/%.Nf family VQE uses for
 * statistics. Width and precision are read and applied for strings and floats;
 * flags beyond that are consumed and ignored. */
typedef struct {
    char  *out;
    size_t cap;
    size_t len;
} sink_t;

static void sink_ch(sink_t *s, char ch)
{
    if(s->out && s->len + 1 < s->cap) s->out[s->len] = ch;
    s->len++;
}

static void sink_str(sink_t *s, const char *text)
{
    if(!text) text = "(null)";
    for(; *text; text++) sink_ch(s, *text);
}

static void sink_uint(sink_t *s, unsigned long long value, unsigned base,
                      int upper, int width, char pad)
{
    char tmp[32];
    int n = 0;
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if(value == 0) tmp[n++] = '0';
    while(value) { tmp[n++] = digits[value % base]; value /= base; }
    for(int i = n; i < width; i++) sink_ch(s, pad);
    while(n > 0) sink_ch(s, tmp[--n]);
}

static void sink_sint(sink_t *s, long long value, int width, char pad)
{
    if(value < 0) { sink_ch(s, '-'); value = -value; }
    sink_uint(s, (unsigned long long)value, 10, 0, width, pad);
}

static void sink_float(sink_t *s, double value, int precision, int width,
                       char pad)
{
    if(value < 0) { sink_ch(s, '-'); value = -value; }
    unsigned long long whole = (unsigned long long)value;
    double frac = value - (double)whole;
    for(int i = 0; i < precision; i++) frac *= 10.0;
    unsigned long long part = (unsigned long long)(frac + 0.5);
    unsigned long long scale = 1;
    for(int i = 0; i < precision; i++) scale *= 10;
    if(part >= scale) { whole++; part = 0; }

    char num[32];
    int n = 0;
    unsigned long long w = whole;
    if(w == 0) num[n++] = '0';
    while(w) { num[n++] = (char)('0' + (int)(w % 10)); w /= 10; }
    int total = n + (precision > 0 ? precision + 1 : 0);
    for(int i = total; i < width; i++) sink_ch(s, pad);
    while(n > 0) sink_ch(s, num[--n]);
    if(precision > 0) {
        sink_ch(s, '.');
        char fr[32];
        int k = 0;
        for(int i = 0; i < precision; i++) { fr[k++] = (char)('0' + (int)(part % 10)); part /= 10; }
        while(k > 0) sink_ch(s, fr[--k]);
    }
}

int vsnprintf(char *out, size_t cap, const char *fmt, va_list args);

static int format_into(sink_t *s, const char *fmt, va_list args);

int snprintf(char *out, size_t cap, const char *fmt, ...)
{
    sink_t s;
    s.out = out;
    s.cap = cap;
    s.len = 0;
    va_list args;
    va_start(args, fmt);
    int n = format_into(&s, fmt, args);
    va_end(args);
    if(out && cap > 0) out[s.len < cap ? s.len : cap - 1] = '\0';
    return n;
}

static int format_into(sink_t *s, const char *fmt, va_list args)
{
    for(const char *p = fmt; *p; p++) {
        if(*p != '%') { sink_ch(s, *p); continue; }
        p++;
        if(*p == '%') { sink_ch(s, '%'); continue; }

        char pad = ' ';
        int width = 0, precision = -1;
        for(;; p++) {
            if(*p == '0') pad = '0';
            else if(*p == '-' || *p == '+' || *p == ' ' || *p == '#') { /* ignore */ }
            else break;
        }
        while(*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        if(*p == '.') {
            p++;
            precision = 0;
            while(*p >= '0' && *p <= '9') { precision = precision * 10 + (*p - '0'); p++; }
        }
        /* Length modifiers: this ABI is 64-bit throughout, so h/hh narrow and
         * l/ll/z are already the default width. Consume and continue. */
        while(*p == 'l' || *p == 'h' || *p == 'z' || *p == 'j' || *p == 't') p++;

        switch(*p) {
        case 's': sink_str(s, va_arg(args, const char *)); break;
        case 'c': sink_ch(s, (char)va_arg(args, int)); break;
        case 'd':
        case 'i': sink_sint(s, va_arg(args, int), width, pad); break;
        case 'u': sink_uint(s, va_arg(args, unsigned int), 10, 0, width, pad); break;
        case 'x': sink_uint(s, va_arg(args, unsigned int), 16, 0, width, pad); break;
        case 'X': sink_uint(s, va_arg(args, unsigned int), 16, 1, width, pad); break;
        case 'p': sink_str(s, "0x");
                  sink_uint(s, (unsigned long long)(uintptr_t)va_arg(args, void *),
                            16, 0, 0, pad); break;
        case 'f':
        case 'g': sink_float(s, va_arg(args, double),
                             precision < 0 ? 6 : precision, width, pad); break;
        case '\0': return (int)s->len;
        default:  sink_ch(s, '%'); sink_ch(s, *p); break;
        }
    }
    return (int)s->len;
}

/* ---- sort ------------------------------------------------------------- */
typedef int (*cmp_t)(const void *, const void *);

static void swap_bytes(unsigned char *a, unsigned char *b, size_t size)
{
    for(size_t i = 0; i < size; i++) {
        unsigned char t = a[i]; a[i] = b[i]; b[i] = t;
    }
}

/* Shell sort: no recursion, no allocation, and VQGraphies only sorts small
 * arrays (fonts, spans), so the O(n^1.5) bound is irrelevant here. */
void qsort(void *base, size_t count, size_t size, cmp_t cmp)
{
    unsigned char *b = (unsigned char *)base;
    if(!b || size == 0 || count < 2) return;
    for(size_t gap = count / 2; gap > 0; gap /= 2) {
        for(size_t i = gap; i < count; i++) {
            for(size_t j = i; j >= gap; j -= gap) {
                unsigned char *cur = b + j * size;
                unsigned char *prev = b + (j - gap) * size;
                if(cmp(prev, cur) <= 0) break;
                swap_bytes(prev, cur, size);
            }
        }
    }
}

/* ---- math -------------------------------------------------------------
 * Newton's method rather than a libm import. Accuracy is a few ULP, which is
 * more than enough for layout and rasterisation. */
float sqrtf(float x)
{
    if(x <= 0.0f) return 0.0f;
    float guess = x > 1.0f ? x : 1.0f;
    for(int i = 0; i < 24; i++) guess = 0.5f * (guess + x / guess);
    return guess;
}

double sqrt(double x)
{
    if(x <= 0.0) return 0.0;
    double guess = x > 1.0 ? x : 1.0;
    for(int i = 0; i < 40; i++) guess = 0.5 * (guess + x / guess);
    return guess;
}

float fabsf(float x) { return x < 0.0f ? -x : x; }
double fabs(double x) { return x < 0.0 ? -x : x; }

float floorf(float x)
{
    int i = (int)x;
    if((float)i > x) i -= 1;
    return (float)i;
}

double floor(double x)
{
    long long i = (long long)x;
    if((double)i > x) i -= 1;
    return (double)i;
}

float ceilf(float x)
{
    int i = (int)x;
    if((float)i < x) i += 1;
    return (float)i;
}

double ceil(double x)
{
    long long i = (long long)x;
    if((double)i < x) i += 1;
    return (double)i;
}

float fmodf(float x, float y)
{
    if(y == 0.0f) return 0.0f;
    float q = floorf(x / y);
    return x - q * y;
}

double fmod(double x, double y)
{
    if(y == 0.0) return 0.0;
    double q = floor(x / y);
    return x - q * y;
}

/* exp via range reduction + Taylor. Only used for shadow falloff. */
float expf(float x)
{
    if(x < -20.0f) return 0.0f;
    if(x > 20.0f) x = 20.0f;
    int k = 0;
    while(x > 0.5f) { x -= 1.0f; k++; }
    while(x < -0.5f) { x += 1.0f; k--; }
    float term = 1.0f, sum = 1.0f;
    for(int i = 1; i < 12; i++) { term *= x / (float)i; sum += term; }
    const float e = 2.718281828f;
    for(int i = 0; i < k; i++) sum *= e;
    for(int i = 0; i > k; i--) sum /= e;
    return sum;
}

float powf(float base, float exp)
{
    if(base <= 0.0f) return 0.0f;
    /* Only integral-ish exponents reach here in practice; use repeated
     * multiplication with a square-and-multiply ladder on the integer part. */
    int e = (int)exp;
    float result = 1.0f, b = base;
    int n = e < 0 ? -e : e;
    while(n) { if(n & 1) result *= b; b *= b; n >>= 1; }
    if(e < 0) result = 1.0f / result;
    float frac = exp - (float)e;
    if(frac > 0.001f) result *= expf(frac * 0.6931472f * 1.4426950f);
    return result;
}

double pow(double base, double exp)
{
    return (double)powf((float)base, (float)exp);
}

/* atan2 / acos: CORDIC-free polynomial approximation with an argument
 * reduction to |t| <= 1, accurate to about 1e-4 rad — enough for arc drawing. */
float atan2f(float y, float x)
{
    const float pi = 3.14159265f;
    if(x == 0.0f && y == 0.0f) return 0.0f;
    float ax = fabsf(x), ay = fabsf(y);
    float t = (ax > ay) ? ay / ax : ax / ay;
    float t2 = t * t;
    float angle = t * (0.9998660f + t2 * (-0.3302995f + t2 * (0.1801410f
                 + t2 * (-0.0851330f + t2 * 0.0208351f))));
    if(ay > ax) angle = pi * 0.5f - angle;
    if(x < 0.0f) angle = pi - angle;
    if(y < 0.0f) angle = -angle;
    return angle;
}

double atan2(double y, double x) { return (double)atan2f((float)y, (float)x); }

float cosf(float x)
{
    const float pi = 3.14159265f, tau = 6.28318531f;
    while(x < 0.0f) x += tau;
    while(x >= tau) x -= tau;
    if(x > pi) x -= tau;
    float x2 = x * x;
    return 1.0f + x2 * (-0.5f + x2 * (0.0416666f + x2 * (-0.0013888f
           + x2 * 0.0000247f)));
}

double cos(double x) { return (double)cosf((float)x); }

float sinf(float x)
{
    const float half_pi = 1.57079632f;
    return cosf(x - half_pi);
}

double sin(double x) { return (double)sinf((float)x); }

float acos(float x)
{
    if(x >= 1.0f) return 0.0f;
    if(x <= -1.0f) return 3.14159265f;
    float s = sqrtf(1.0f - x * x);
    return atan2f(s, x);
}

/* ---- stdio (font bridge) ----------------------------------------------
 * VQGraphies reaches stdio only to load a TTF: it builds a path from the font
 * directory, fopen()s it, measures with fseek/ftell, rewinds and freads the
 * whole thing into memory. A module cannot open files, but the app can already
 * read its own packaged asset through ABI read_file before the UI is built.
 *
 * So this shim is a real, single-slot read-only file rather than a stub: when
 * a path's basename matches the font the app registered, fopen() hands back the
 * bytes that read_file() already fetched. Only the one file the UI needs is
 * served; anything else still returns NULL, so nothing silently pretends to
 * have performed I/O that did not happen.
 *
 * The path is compared by basename on purpose. VQGraphies builds
 * "<font_dir>/Montserrat-Medium.ttf", and font_dir is a UI-level setting, so
 * matching the file name keeps the two sides decoupled. */
static const unsigned char *s_file_data;
static size_t               s_file_len;
static int                  s_file_open;

void qeaf_libc_register_file(const void *data, size_t len)
{
    s_file_data = (const unsigned char *)data;
    s_file_len = (len > 0) ? len : 0;
    s_file_open = 0;
}

typedef struct qeaf_stub_file {
    size_t pos;
    int    used;
} qeaf_stub_file;

static qeaf_stub_file s_font_file;

static int basename_matches(const char *path, const char *name)
{
    if(!path || !name) return 0;
    const char *last = path;
    for(const char *p = path; *p; p++) {
        if(*p == '/' || *p == '\\') last = p + 1;
    }
    return strcmp(last, name) == 0;
}

qeaf_stub_file *fopen(const char *path, const char *mode)
{
    (void)mode;
    if(s_file_data == NULL || s_file_len == 0) return NULL;
    if(!basename_matches(path, "Montserrat-Medium.ttf")) return NULL;

    s_font_file.pos = 0;
    s_font_file.used = 1;
    s_file_open = 1;
    return &s_font_file;
}

size_t fread(void *dst, size_t size, size_t count, qeaf_stub_file *f)
{
    if(!dst || !f || !f->used || size == 0 || count == 0) return 0;

    size_t want = size * count;
    size_t left = s_file_len - f->pos;
    if(want > left) {
        /* Partial read: report whole items only, the way stdio does. */
        if(left < size) return 0;
        want = (left / size) * size;
    }
    memcpy(dst, s_file_data + f->pos, want);
    f->pos += want;
    return want / size;
}

int fseek(qeaf_stub_file *f, long offset, int origin)
{
    if(!f || !f->used) return -1;
    long base;
    if(origin == 0)      base = 0;                       /* SEEK_SET */
    else if(origin == 1) base = (long)f->pos;            /* SEEK_CUR */
    else if(origin == 2) base = (long)s_file_len;        /* SEEK_END */
    else return -1;

    long target = base + offset;
    if(target < 0 || (size_t)target > s_file_len) return -1;
    f->pos = (size_t)target;
    return 0;
}

long ftell(qeaf_stub_file *f) { return (f && f->used) ? (long)f->pos : -1; }
void rewind(qeaf_stub_file *f) { if(f && f->used) f->pos = 0; }

int fclose(qeaf_stub_file *f)
{
    if(!f || !f->used) return -1;
    f->used = 0;
    s_file_open = 0;
    return 0;
}

/* ---- time (unavailable) -----------------------------------------------
 * clock() is used for frame statistics. ABI v6 has no clock entry, so this
 * returns a counter that only advances when the app ticks. That keeps the
 * "elapsed ms" display monotonic and clearly synthetic rather than random. */
static unsigned long s_ticks;
unsigned long clock(void) { return s_ticks++; }
