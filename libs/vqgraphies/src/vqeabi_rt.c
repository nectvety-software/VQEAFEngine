/**
 * @file vqeabi_rt.c
 * @brief Freestanding libc + arena + file/clock hooks for VQGraphies in .qen.
 *
 * A native QEAF module has no OS and qenlink rejects undefined symbols, so
 * every libc entry VQGraphies + QEAF + AMBER reference is supplied here:
 *
 *   memory    memset memcpy memmove memcmp malloc calloc realloc free
 *             (first-fit free-list over a static .bss arena, coalescing)
 *   string    strlen strcmp strncmp strcpy strncpy strchr
 *   format    snprintf vsnprintf
 *   sort      qsort
 *   convert   strtod strtof
 *   math      sqrtf sqrt fabsf fabs floorf floor ceilf ceil fmodf fmod
 *             expf powf pow logf atan2f atan2 cosf cos sinf sin tanf acos
 *   ctype     __ctype_b_loc (glibc table; musl inlines its own)
 *   stdio     fopen fread fseek ftell rewind fclose (read-only, in-memory)
 *   time      clock (driven by vqeabi_rt_set_clock_ms)
 *
 * Unlike a bump allocator, free() here really reclaims blocks and merges
 * neighbours, so rebuilding a tree or closing a font does not leak the arena.
 * The stdio bridge serves bytes registered with vqeabi_rt_add_file() by
 * basename, which is how the embedded or read_file() TTF reaches
 * engine/vqe_font.c without touching the library's source.
 */

#include "vqeabi/vqeabi_rt.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/* Declared up front because the allocator below calls them before the
 * definitions further down (freestanding C11 has no implicit declarations). */
void *memset(void *dst, int value, size_t count);
void *memcpy(void *dst, const void *src, size_t count);

/*============================================================================
 * ARENA ALLOCATOR
 *===========================================================================*/

#define RT_ALIGN 16u
#define RT_HDR_MAGIC 0x56514542u /* "VQEB" */
#define RT_MIN_SPLIT 16u

typedef struct rt_block {
    size_t           size;  /* payload bytes, multiple of RT_ALIGN */
    struct rt_block *next;  /* next physical block in the arena */
    uint32_t         free;
    uint32_t         magic;
    uint64_t         pad;
} rt_block_t;

_Alignas(16) static unsigned char s_arena[VQEABI_RT_ARENA_BYTES];
static rt_block_t *s_head;
static size_t      s_used;
static size_t      s_peak;
static int         s_arena_ready;

static size_t rt_align_up(size_t n)
{
    return (n + (RT_ALIGN - 1u)) & ~(size_t)(RT_ALIGN - 1u);
}

static unsigned char *rt_payload(rt_block_t *block)
{
    return (unsigned char *)block + sizeof(rt_block_t);
}

static void rt_arena_init(void)
{
    s_head = (rt_block_t *)(void *)s_arena;
    s_head->size = (VQEABI_RT_ARENA_BYTES - sizeof(rt_block_t)) &
                   ~(size_t)(RT_ALIGN - 1u);
    s_head->next = NULL;
    s_head->free = 1;
    s_head->magic = RT_HDR_MAGIC;
    s_head->pad = 0;
    s_used = 0;
    s_peak = 0;
    s_arena_ready = 1;
}

static void rt_arena_ensure(void)
{
    if(!s_arena_ready) rt_arena_init();
}

void *malloc(size_t size)
{
    rt_arena_ensure();
    if(size == 0) return NULL;
    size_t need = rt_align_up(size);
    if(need < size) return NULL;

    for(rt_block_t *block = s_head; block; block = block->next) {
        if(!block->free || block->size < need) continue;

        size_t remain = block->size - need;
        if(remain >= sizeof(rt_block_t) + RT_MIN_SPLIT) {
            rt_block_t *split = (rt_block_t *)(void *)
                                (rt_payload(block) + need);
            split->size = remain - sizeof(rt_block_t);
            split->next = block->next;
            split->free = 1;
            split->magic = RT_HDR_MAGIC;
            split->pad = 0;
            block->next = split;
            block->size = need;
        }
        block->free = 0;
        s_used += block->size;
        if(s_used > s_peak) s_peak = s_used;
        return rt_payload(block);
    }
    return NULL;
}

void *calloc(size_t count, size_t size)
{
    if(size != 0 && count > (size_t)-1 / size) return NULL;
    size_t total = count * size;
    void *ptr = malloc(total);
    if(!ptr) return NULL;
    memset(ptr, 0, total);
    return ptr;
}

void free(void *ptr)
{
    if(!ptr) return;
    rt_arena_ensure();
    rt_block_t *block = (rt_block_t *)(void *)
                        ((unsigned char *)ptr - sizeof(rt_block_t));
    if(block->magic != RT_HDR_MAGIC || block->free) return;

    block->free = 1;
    if(s_used >= block->size) s_used -= block->size;
    else s_used = 0;

    while(block->next && block->next->free) {
        rt_block_t *next = block->next;
        block->size += sizeof(rt_block_t) + next->size;
        block->next = next->next;
    }
}

void *realloc(void *ptr, size_t size)
{
    if(!ptr) return malloc(size);
    if(size == 0) { free(ptr); return NULL; }
    rt_arena_ensure();

    rt_block_t *block = (rt_block_t *)(void *)
                        ((unsigned char *)ptr - sizeof(rt_block_t));
    if(block->magic != RT_HDR_MAGIC) return NULL;

    size_t old_size = block->size;
    size_t need = rt_align_up(size);
    if(need < size) return NULL;

    if(block->size >= need) {
        size_t remain = block->size - need;
        if(remain >= sizeof(rt_block_t) + RT_MIN_SPLIT) {
            rt_block_t *split = (rt_block_t *)(void *)
                                (rt_payload(block) + need);
            split->size = remain - sizeof(rt_block_t);
            split->next = block->next;
            split->free = 1;
            split->magic = RT_HDR_MAGIC;
            split->pad = 0;
            block->next = split;
            block->size = need;
            if(s_used >= remain) s_used -= remain;
            else s_used = 0;
        }
        return ptr;
    }

    if(block->next && block->next->free &&
       block->size + sizeof(rt_block_t) + block->next->size >= need) {
        rt_block_t *next = block->next;
        size_t delta = sizeof(rt_block_t) + next->size;
        block->size += delta;
        block->next = next->next;
        s_used += delta;
        size_t remain = block->size - need;
        if(remain >= sizeof(rt_block_t) + RT_MIN_SPLIT) {
            rt_block_t *split = (rt_block_t *)(void *)
                                (rt_payload(block) + need);
            split->size = remain - sizeof(rt_block_t);
            split->next = block->next;
            split->free = 1;
            split->magic = RT_HDR_MAGIC;
            split->pad = 0;
            block->next = split;
            block->size = need;
            if(s_used >= remain) s_used -= remain;
            else s_used = 0;
        }
        if(s_used > s_peak) s_peak = s_used;
        return ptr;
    }

    void *fresh = malloc(size);
    if(!fresh) return NULL;
    memcpy(fresh, ptr, old_size < size ? old_size : size);
    free(ptr);
    return fresh;
}

size_t vqeabi_rt_arena_size(void) { return VQEABI_RT_ARENA_BYTES; }
size_t vqeabi_rt_arena_used(void)
{
    rt_arena_ensure();
    return s_used;
}
size_t vqeabi_rt_arena_peak(void)
{
    rt_arena_ensure();
    return s_peak;
}

/*============================================================================
 * MEMORY / STRING
 *===========================================================================*/

void *memset(void *dst, int value, size_t count)
{
    volatile unsigned char *p = (volatile unsigned char *)dst;
    unsigned char v = (unsigned char)value;
    while(count-- > 0) *p++ = v;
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
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s = (const volatile unsigned char *)src;
    if(d == s || count == 0) return dst;
    if(d < s) {
        while(count-- > 0) *d++ = *s++;
    } else {
        d += count;
        s += count;
        while(count-- > 0) *--d = *--s;
    }
    return dst;
}

int memcmp(const void *left, const void *right, size_t count)
{
    const volatile unsigned char *a = (const volatile unsigned char *)left;
    const volatile unsigned char *b = (const volatile unsigned char *)right;
    while(count-- > 0) {
        if(*a != *b) return (int)*a - (int)*b;
        a++;
        b++;
    }
    return 0;
}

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

int strncmp(const char *left, const char *right, size_t count)
{
    const volatile unsigned char *a = (const volatile unsigned char *)left;
    const volatile unsigned char *b = (const volatile unsigned char *)right;
    while(count-- > 0) {
        if(*a != *b || *a == '\0') return (int)*a - (int)*b;
        a++;
        b++;
    }
    return 0;
}

char *strcpy(char *dst, const char *src)
{
    volatile char *d = (volatile char *)dst;
    const volatile char *s = (const volatile char *)src;
    while((*d++ = *s++) != '\0') { }
    return dst;
}

char *strncpy(char *dst, const char *src, size_t count)
{
    volatile char *d = (volatile char *)dst;
    const volatile char *s = (const volatile char *)src;
    while(count > 0 && *s != '\0') {
        *d++ = *s++;
        count--;
    }
    while(count > 0) {
        *d++ = '\0';
        count--;
    }
    return dst;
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

/*============================================================================
 * CTYPE TABLE (glibc __ctype_b_loc layout, little-endian bit order)
 *===========================================================================*/

#define RT_IS_UPPER  0x0100u
#define RT_IS_LOWER  0x0200u
#define RT_IS_ALPHA  0x0400u
#define RT_IS_DIGIT  0x0800u
#define RT_IS_XDIGIT 0x1000u
#define RT_IS_SPACE  0x2000u
#define RT_IS_PRINT  0x4000u
#define RT_IS_GRAPH  0x8000u
#define RT_IS_BLANK  0x0001u
#define RT_IS_CNTRL  0x0002u
#define RT_IS_PUNCT  0x0004u
#define RT_IS_ALNUM  0x0008u

static unsigned short s_ctype[384];
static const unsigned short *s_ctype_ptr;
static int s_ctype_ready;

static unsigned short ctype_bits(unsigned char c)
{
    unsigned short m = 0;
    if(c >= 'A' && c <= 'Z')
        m |= RT_IS_UPPER | RT_IS_ALPHA | RT_IS_ALNUM | RT_IS_GRAPH | RT_IS_PRINT;
    else if(c >= 'a' && c <= 'z')
        m |= RT_IS_LOWER | RT_IS_ALPHA | RT_IS_ALNUM | RT_IS_GRAPH | RT_IS_PRINT;
    else if(c >= '0' && c <= '9')
        m |= RT_IS_DIGIT | RT_IS_XDIGIT | RT_IS_ALNUM | RT_IS_GRAPH | RT_IS_PRINT;
    else if(c == ' ' || c == '\t')
        m |= RT_IS_SPACE | RT_IS_BLANK;
    else if(c == '\n' || c == '\v' || c == '\f' || c == '\r')
        m |= RT_IS_SPACE;
    if(c >= 0x20 && c <= 0x7E) m |= RT_IS_PRINT;
    if(c > 0x20 && c <= 0x7E) {
        if(!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9'))) {
            m |= RT_IS_PUNCT | RT_IS_GRAPH;
        } else {
            m |= RT_IS_GRAPH;
        }
    }
    if(c < 0x20 || c == 0x7F) m |= RT_IS_CNTRL;
    if(c >= 'A' && c <= 'F') m |= RT_IS_XDIGIT;
    if(c >= 'a' && c <= 'f') m |= RT_IS_XDIGIT;
    return m;
}

unsigned short **__ctype_b_loc(void)
{
    if(!s_ctype_ready) {
        for(int i = 0; i < 384; i++) {
            int c = i - 128;
            s_ctype[i] = ctype_bits((unsigned char)c);
        }
        s_ctype_ptr = &s_ctype[128];
        s_ctype_ready = 1;
    }
    return (unsigned short **)(void *)&s_ctype_ptr;
}

/*============================================================================
 * CONVERSION
 *===========================================================================*/

static double parse_double(const char *text, char **end)
{
    const char *p = text;
    double value = 0.0;
    int sign = 1;
    if(!p) { if(end) *end = (char *)text; return 0.0; }
    while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if(*p == '-' || *p == '+') {
        if(*p == '-') sign = -1;
        p++;
    }
    while(*p >= '0' && *p <= '9') {
        value = value * 10.0 + (double)(*p - '0');
        p++;
    }
    if(*p == '.') {
        p++;
        double scale = 0.1;
        while(*p >= '0' && *p <= '9') {
            value += (double)(*p - '0') * scale;
            scale *= 0.1;
            p++;
        }
    }
    if(*p == 'e' || *p == 'E') {
        const char *save = p;
        p++;
        int esign = 1;
        if(*p == '-' || *p == '+') {
            if(*p == '-') esign = -1;
            p++;
        }
        if(*p >= '0' && *p <= '9') {
            int exp10 = 0;
            while(*p >= '0' && *p <= '9') {
                exp10 = exp10 * 10 + (*p - '0');
                if(exp10 > 308) exp10 = 308;
                p++;
            }
            while(exp10-- > 0) value *= (esign > 0) ? 10.0 : 0.1;
        } else {
            p = save;
        }
    }
    if(end) *end = (char *)p;
    return sign * value;
}

double strtod(const char *text, char **end)
{
    return parse_double(text, end);
}

float strtof(const char *text, char **end)
{
    return (float)parse_double(text, end);
}

/*============================================================================
 * FORMATTING
 *===========================================================================*/

typedef struct {
    char  *out;
    size_t cap;
    size_t len;
} rt_sink_t;

static void sink_ch(rt_sink_t *s, char ch)
{
    if(s->out && s->len + 1 < s->cap) s->out[s->len] = ch;
    s->len++;
}

static void sink_pad(rt_sink_t *s, char ch, int count)
{
    while(count-- > 0) sink_ch(s, ch);
}

static void sink_str(rt_sink_t *s, const char *text, int width, int precision,
                     int left)
{
    if(!text) text = "(null)";
    size_t len = 0;
    while(text[len] != '\0' && (precision < 0 || len < (size_t)precision))
        len++;
    int pad = width > (int)len ? width - (int)len : 0;
    if(!left) sink_pad(s, ' ', pad);
    for(size_t i = 0; i < len; i++) sink_ch(s, text[i]);
    if(left) sink_pad(s, ' ', pad);
}

static void sink_digits(rt_sink_t *s, unsigned long long value, unsigned base,
                        int upper, int width, char pad, int left, int sign_prefix)
{
    char tmp[32];
    int n = 0;
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if(value == 0) tmp[n++] = '0';
    while(value) {
        tmp[n++] = digits[value % base];
        value /= base;
    }
    int total = n + (sign_prefix ? 1 : 0);
    int pad_count = width > total ? width - total : 0;
    if(!left && pad != '0') sink_pad(s, ' ', pad_count);
    if(sign_prefix) sink_ch(s, (char)sign_prefix);
    if(!left && pad == '0') sink_pad(s, '0', pad_count);
    while(n > 0) sink_ch(s, tmp[--n]);
    if(left) sink_pad(s, ' ', pad_count);
}

static void sink_float(rt_sink_t *s, double value, int precision, int width,
                       char pad, int left)
{
    if(precision < 0) precision = 6;
    if(precision > 9) precision = 9;

    int sign = 0;
    if(value < 0.0) {
        sign = 1;
        value = -value;
    } else if(value == 0.0 || value != value) {
        value = 0.0;
    }

    unsigned long long scale = 1;
    for(int i = 0; i < precision; i++) scale *= 10u;

    unsigned long long whole = (unsigned long long)value;
    double frac_d = value - (double)whole;
    if(frac_d < 0.0) frac_d = 0.0;
    unsigned long long part = (unsigned long long)(frac_d * (double)scale + 0.5);
    if(part >= scale) {
        whole++;
        part = 0;
    }

    char num[32];
    int n = 0;
    unsigned long long w = whole;
    if(w == 0) num[n++] = '0';
    while(w) { num[n++] = (char)('0' + (int)(w % 10u)); w /= 10u; }

    int total = n + (sign ? 1 : 0) + (precision > 0 ? precision + 1 : 0);
    int pad_count = width > total ? width - total : 0;
    if(!left && pad != '0') sink_pad(s, ' ', pad_count);
    if(sign) sink_ch(s, '-');
    if(!left && pad == '0') sink_pad(s, '0', pad_count);
    while(n > 0) sink_ch(s, num[--n]);
    if(precision > 0) {
        sink_ch(s, '.');
        char fr[16];
        int k = 0;
        for(int i = 0; i < precision; i++) {
            fr[k++] = (char)('0' + (int)(part % 10u));
            part /= 10u;
        }
        while(k > 0) sink_ch(s, fr[--k]);
    }
    if(left) sink_pad(s, ' ', pad_count);
}

static int format_into(rt_sink_t *s, const char *fmt, va_list args)
{
    for(const char *p = fmt; *p; p++) {
        if(*p != '%') { sink_ch(s, *p); continue; }
        p++;
        if(*p == '\0') break;
        if(*p == '%') { sink_ch(s, '%'); continue; }

        int left = 0;
        char pad = ' ';
        for(;; p++) {
            if(*p == '-') left = 1;
            else if(*p == '0') pad = '0';
            else if(*p == '+' || *p == ' ' || *p == '#') { /* ignore */ }
            else break;
        }
        int width = 0;
        if(*p == '*') {
            width = va_arg(args, int);
            if(width < 0) { left = 1; width = -width; }
            p++;
        } else {
            while(*p >= '0' && *p <= '9') {
                width = width * 10 + (*p - '0');
                p++;
            }
        }
        int precision = -1;
        if(*p == '.') {
            p++;
            precision = 0;
            if(*p == '*') {
                precision = va_arg(args, int);
                p++;
            } else {
                while(*p >= '0' && *p <= '9') {
                    precision = precision * 10 + (*p - '0');
                    p++;
                }
            }
        }

        int length = 0; /* 1 = l, 2 = ll, 3 = z/j/t */
        for(;; p++) {
            if(*p == 'l') { length++; if(length > 2) length = 2; }
            else if(*p == 'h') { length = -1; }
            else if(*p == 'z' || *p == 'j' || *p == 't') { length = 3; }
            else break;
        }
        (void)length;

        switch(*p) {
        case 's':
            sink_str(s, va_arg(args, const char *), width, precision, left);
            break;
        case 'c': {
            char ch = (char)va_arg(args, int);
            int pad_count = width > 1 ? width - 1 : 0;
            if(!left) sink_pad(s, ' ', pad_count);
            sink_ch(s, ch);
            if(left) sink_pad(s, ' ', pad_count);
            break;
        }
        case 'd':
        case 'i': {
            long long v;
            if(length >= 1) v = va_arg(args, long long);
            else v = (long long)va_arg(args, int);
            int neg = v < 0;
            unsigned long long mag = neg ? (unsigned long long)(-(v + 1)) + 1u
                                         : (unsigned long long)v;
            sink_digits(s, mag, 10, 0, width, pad, left, neg ? '-' : 0);
            break;
        }
        case 'u':
        case 'x':
        case 'X':
        case 'o': {
            unsigned long long v;
            if(length >= 1) v = va_arg(args, unsigned long long);
            else v = (unsigned long long)va_arg(args, unsigned int);
            unsigned base = 10;
            int upper = 0;
            if(*p == 'x') base = 16;
            else if(*p == 'X') { base = 16; upper = 1; }
            else if(*p == 'o') base = 8;
            sink_digits(s, v, base, upper, width, pad, left, 0);
            break;
        }
        case 'p': {
            void *ptr = va_arg(args, void *);
            unsigned long long v = (unsigned long long)(uintptr_t)ptr;
            sink_ch(s, '0');
            sink_ch(s, 'x');
            sink_digits(s, v, 16, 0, 0, '0', 0, 0);
            break;
        }
        case 'f':
        case 'F':
        case 'g':
        case 'G':
            sink_float(s, va_arg(args, double), precision, width, pad, left);
            break;
        case 'e':
        case 'E':
            /* Not used by VQGraphies; decimal form keeps the call well formed. */
            sink_float(s, va_arg(args, double), precision, width, pad, left);
            break;
        case '\0':
            return (int)s->len;
        default:
            sink_ch(s, '%');
            sink_ch(s, *p);
            break;
        }
    }
    return (int)s->len;
}

int vsnprintf(char *out, size_t cap, const char *fmt, va_list args)
{
    rt_sink_t s;
    s.out = out;
    s.cap = cap;
    s.len = 0;

    va_list copy;
    va_copy(copy, args);
    int n = format_into(&s, fmt, copy);
    va_end(copy);

    if(out && cap > 0) out[s.len < cap ? s.len : cap - 1] = '\0';
    return n;
}

int snprintf(char *out, size_t cap, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(out, cap, fmt, args);
    va_end(args);
    return n;
}

/*============================================================================
 * SORT
 *===========================================================================*/

typedef int (*rt_cmp_t)(const void *, const void *);

static void swap_bytes(unsigned char *a, unsigned char *b, size_t size)
{
    for(size_t i = 0; i < size; i++) {
        unsigned char t = a[i];
        a[i] = b[i];
        b[i] = t;
    }
}

/* Shell sort: no recursion and no allocation; VQGraphies sorts small arrays. */
void qsort(void *base, size_t count, size_t size, rt_cmp_t cmp)
{
    unsigned char *b = (unsigned char *)base;
    if(!b || !cmp || size == 0 || count < 2) return;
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

/*============================================================================
 * MATH
 *===========================================================================*/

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
    for(int i = 0; i < 48; i++) guess = 0.5 * (guess + x / guess);
    return guess;
}

float fabsf(float x) { return x < 0.0f ? -x : x; }
double fabs(double x) { return x < 0.0 ? -x : x; }

float floorf(float x)
{
    if(x >= 8388608.0f || x <= -8388608.0f) return x;
    int i = (int)x;
    if((float)i > x) i -= 1;
    return (float)i;
}

double floor(double x)
{
    if(x >= 4503599627370496.0 || x <= -4503599627370496.0) return x;
    long long i = (long long)x;
    if((double)i > x) i -= 1;
    return (double)i;
}

float ceilf(float x)
{
    if(x >= 8388608.0f || x <= -8388608.0f) return x;
    int i = (int)x;
    if((float)i < x) i += 1;
    return (float)i;
}

double ceil(double x)
{
    if(x >= 4503599627370496.0 || x <= -4503599627370496.0) return x;
    long long i = (long long)x;
    if((double)i < x) i += 1;
    return (double)i;
}

float fmodf(float x, float y)
{
    if(y == 0.0f) return 0.0f;
    float q = x / y;
    if(q > 8388608.0f || q < -8388608.0f) q = floorf(q);
    else q = (float)(int)q;
    return x - q * y;
}

double fmod(double x, double y)
{
    if(y == 0.0) return 0.0;
    double q = x / y;
    if(q > 4503599627370496.0 || q < -4503599627370496.0) q = floor(q);
    else q = (double)(long long)q;
    return x - q * y;
}

float expf(float x)
{
    if(x < -80.0f) return 0.0f;
    if(x > 88.0f) x = 88.0f;
    int k = 0;
    while(x > 0.5f) { x -= 1.0f; k++; }
    while(x < -0.5f) { x += 1.0f; k--; }
    float term = 1.0f, sum = 1.0f;
    for(int i = 1; i < 14; i++) {
        term *= x / (float)i;
        sum += term;
    }
    const float e = 2.718281828f;
    for(int i = 0; i < k; i++) sum *= e;
    for(int i = 0; i > k; i--) sum /= e;
    return sum;
}

static float logf_impl(float x)
{
    if(x <= 0.0f) return 0.0f;
    int k = 0;
    while(x > 1.41421356f) { x *= 0.5f; k++; }
    while(x < 0.70710678f) { x *= 2.0f; k--; }
    float y = (x - 1.0f) / (x + 1.0f);
    float y2 = y * y;
    float term = y;
    float sum = y;
    for(int i = 3; i < 21; i += 2) {
        term *= y2;
        sum += term / (float)i;
    }
    return 2.0f * sum + (float)k * 0.69314718f;
}

float powf(float base, float exponent)
{
    if(exponent == 0.0f) return 1.0f;
    if(base == 1.0f) return 1.0f;
    if(base <= 0.0f) return 0.0f;
    return expf(logf_impl(base) * exponent);
}

double pow(double base, double exponent)
{
    return (double)powf((float)base, (float)exponent);
}

float atan2f(float y, float x)
{
    const float pi = 3.14159265f;
    if(x == 0.0f && y == 0.0f) return 0.0f;
    float ax = fabsf(x), ay = fabsf(y);
    float t = (ax > ay) ? ay / ax : (ay != 0.0f ? ax / ay : 0.0f);
    float t2 = t * t;
    float angle = t * (0.9998660f + t2 * (-0.3302995f + t2 * (0.1801410f
                 + t2 * (-0.0851330f + t2 * 0.0208351f))));
    if(ay > ax) angle = pi * 0.5f - angle;
    if(x < 0.0f) angle = pi - angle;
    if(y < 0.0f) angle = -angle;
    return angle;
}

double atan2(double y, double x)
{
    return (double)atan2f((float)y, (float)x);
}

float cosf(float x)
{
    const float pi = 3.14159265f, tau = 6.28318531f;
    x = fmodf(x, tau);
    if(x < 0.0f) x += tau;
    if(x > pi) x -= tau;
    float x2 = x * x;
    return 1.0f + x2 * (-0.5f + x2 * (0.0416666f + x2 * (-0.0013888f
           + x2 * 0.0000247f)));
}

double cos(double x)
{
    return (double)cosf((float)x);
}

float sinf(float x)
{
    return cosf(x - 1.57079632f);
}

double sin(double x)
{
    return (double)sinf((float)x);
}

float tanf(float x)
{
    float c = cosf(x);
    if(c > -1e-6f && c < 1e-6f) c = (c < 0.0f) ? -1e-6f : 1e-6f;
    return sinf(x) / c;
}

float acos(float x)
{
    if(x >= 1.0f) return 0.0f;
    if(x <= -1.0f) return 3.14159265f;
    float s = sqrtf(1.0f - x * x);
    return atan2f(s, x);
}

/*============================================================================
 * READ-ONLY STDIO BRIDGE
 *
 * The table itself lives in vqeabi_io.c (host-safe); here fopen() matches a
 * basename against it and serves the bytes through one static stream, which is
 * enough for engine/vqe_font.c's open/seek/tell/read/close sequence.
 *===========================================================================*/

typedef struct rt_stream {
    size_t pos;
    int    entry;
    int    used;
} rt_stream_t;

static rt_stream_t s_stream;

typedef struct rt_stream FILE;

FILE *fopen(const char *path, const char *mode)
{
    (void)mode;
    if(!path) return NULL;
    int index = vqeabi_rt_file_find(path);
    if(index < 0) return NULL;
    s_stream.pos = 0;
    s_stream.entry = index;
    s_stream.used = 1;
    return (FILE *)(void *)&s_stream;
}

size_t fread(void *dst, size_t size, size_t count, FILE *stream)
{
    rt_stream_t *f = (rt_stream_t *)(void *)stream;
    if(!dst || !f || !f->used || size == 0 || count == 0) return 0;
    size_t len = 0;
    const unsigned char *data = vqeabi_rt_file_data(f->entry, &len);
    if(!data || f->pos > len) return 0;
    if(size > (size_t)-1 / count) return 0;
    size_t want = size * count;
    size_t left = len - f->pos;
    if(want > left) {
        if(left < size) return 0;
        want = (left / size) * size;
    }
    memcpy(dst, data + f->pos, want);
    f->pos += want;
    return want / size;
}

int fseek(FILE *stream, long offset, int origin)
{
    rt_stream_t *f = (rt_stream_t *)(void *)stream;
    if(!f || !f->used) return -1;
    size_t len = 0;
    if(!vqeabi_rt_file_data(f->entry, &len)) return -1;

    long base;
    if(origin == 0)      base = 0;
    else if(origin == 1) base = (long)f->pos;
    else if(origin == 2) base = (long)len;
    else return -1;
    long target = base + offset;
    if(target < 0 || (unsigned long)target > (unsigned long)len) return -1;
    f->pos = (size_t)target;
    return 0;
}

long ftell(FILE *stream)
{
    rt_stream_t *f = (rt_stream_t *)(void *)stream;
    return (f && f->used) ? (long)f->pos : -1;
}

void rewind(FILE *stream)
{
    rt_stream_t *f = (rt_stream_t *)(void *)stream;
    if(f && f->used) f->pos = 0;
}

int fclose(FILE *stream)
{
    rt_stream_t *f = (rt_stream_t *)(void *)stream;
    if(!f || !f->used) return -1;
    f->used = 0;
    return 0;
}

/*============================================================================
 * CLOCK
 *===========================================================================*/

/* VQE's frame_clock_ms() divides by CLOCKS_PER_SEC (1000000 on both glibc and
 * musl), so clock() returns microseconds derived from the host tick clock. */
long clock(void)
{
    return (long)(vqeabi_rt_clock_ms() * 1000u);
}

/*============================================================================
 * RESET
 *===========================================================================*/

void vqeabi_rt_reset(void)
{
    rt_arena_init();
    vqeabi_rt_io_reset();
    memset(&s_stream, 0, sizeof(s_stream));
    s_stream.entry = -1;
    s_ctype_ready = 0;
}
