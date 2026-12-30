/* The libc / libm subset the game needs: a .qen module has no C library. */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

extern "C" {
void *memset(void *d, int v, size_t n) { volatile unsigned char *p = (unsigned char *)d; while (n--) *p++ = (unsigned char)v; return d; }
void *memcpy(void *d, const void *s, size_t n) { volatile unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s; while (n--) *p++ = *q++; return d; }
int memcmp(const void *a, const void *b, size_t n) { const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b; for (; n--; x++, y++) if (*x != *y) return *x - *y; return 0; }
size_t strlen(const char *s) { const volatile char *p = s; size_t n = 0; while (p[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
void free(void *) {}   /* arena memory lives as long as the module */

float fabsf(float x) { return __builtin_fabsf(x); }
float sqrtf(float x) { return __builtin_sqrtf(x); }
float floorf(float x) { if (!(__builtin_fabsf(x) < 8388608.0f)) return x; float t = (float)(int)x; return t > x ? t - 1.0f : t; }
float ceilf(float x) { return -floorf(-x); }
float fmodf(float x, float y) { float q = x / y; q = q < 0 ? -floorf(-q) : floorf(q); return x - q * y; }

float sinf(float x) {
  const float pi = 3.14159265f;
  x -= floorf(x / (2 * pi) + 0.5f) * (2 * pi);
  if (x > pi / 2) x = pi - x;
  if (x < -pi / 2) x = -pi - x;
  const float s = x * x;
  return x * (1 + s * (-1.0f / 6 + s * (1.0f / 120 + s * (-1.0f / 5040 + s * (1.0f / 362880)))));
}
float cosf(float x) { return sinf(x + 1.57079633f); }
float tanf(float x) { return sinf(x) / cosf(x); }
float atanf(float x) {
  const bool inv = __builtin_fabsf(x) > 1.0f;
  const float z = inv ? 1.0f / x : x, s = z * z;
  float r = z * (0.99997726f + s * (-0.33262347f + s * (0.19354346f + s * (-0.11643287f + s * (0.05265332f + s * -0.01172120f)))));
  if (inv) r = (x > 0 ? 1.57079633f : -1.57079633f) - r;
  return r;
}
float atan2f(float y, float x) {
  if (x > 0) return atanf(y / x);
  if (x < 0) return atanf(y / x) + (y >= 0 ? 3.14159265f : -3.14159265f);
  return y > 0 ? 1.57079633f : y < 0 ? -1.57079633f : 0.0f;
}
float expf(float x) {
  if (x < -87.0f) return 0.0f;
  if (x > 88.0f) x = 88.0f;
  const float k = floorf(x * 1.44269504f + 0.5f), r = x - k * 0.69314718f;
  union { uint32_t u; float f; } two = { (uint32_t)((int)k + 127) << 23 };
  return two.f * (1 + r * (1 + r * (0.5f + r * (1.0f / 6 + r * (1.0f / 24 + r * (1.0f / 120))))));
}
static float logf_local(float x) {
  union { float f; uint32_t u; } v = { x };
  const int e = (int)(v.u >> 23) - 127;
  v.u = (v.u & 0x007fffffu) | 0x3f800000u;
  const float z = (v.f - 1) / (v.f + 1), s = z * z;
  return e * 0.69314718f + 2 * z * (1 + s * (1.0f / 3 + s * (0.2f + s * (1.0f / 7 + s / 9))));
}
float powf(float x, float y) { return y == 0 ? 1.0f : x <= 0 ? 0.0f : expf(y * logf_local(x)); }

/* %d %u %x %c %s %f with the 0 flag, width, precision and l/z. */
int vsnprintf(char *out, size_t cap, const char *f, va_list ap) {
  size_t n = 0;
  auto put = [&](char c) { if (n + 1 < cap) out[n] = c; n++; };
  for (; *f; f++) {
    if (*f != '%') { put(*f); continue; }
    f++;
    if (*f == '%') { put('%'); continue; }
    char pad = ' ';
    int width = 0, prec = -1, longs = 0;
    if (*f == '0') pad = '0', f++;
    while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
    if (*f == '.') for (prec = 0, f++; *f >= '0' && *f <= '9'; f++) prec = prec * 10 + *f - '0';
    while (*f == 'l' || *f == 'z') longs++, f++;
    if (!*f) break;
    char t[48];
    int len = 0;
    bool neg = false;
    auto digits = [&](unsigned long long v, unsigned base, int min) {
      do t[len++] = "0123456789abcdef"[v % base], v /= base, min--; while (v || min > 0);
    };
    if (*f == 's') {
      const char *s = va_arg(ap, const char *);
      for (int k = (int)strlen(s); k < width; k++) put(' ');
      while (*s) put(*s++);
      continue;
    } else if (*f == 'c') {
      put((char)va_arg(ap, int));
      continue;
    } else if (*f == 'f') {
      double v = va_arg(ap, double);
      if (v < 0) neg = true, v = -v;
      if (prec < 0) prec = 6;
      unsigned long long scale = 1;
      for (int i = 0; i < prec; i++) scale *= 10;
      const unsigned long long all = (unsigned long long)(v * scale + 0.5);
      if (prec) digits(all % scale, 10, prec), t[len++] = '.';
      digits(all / scale, 10, 1);
    } else if (*f == 'd' || *f == 'i') {
      long long v = longs ? va_arg(ap, long) : va_arg(ap, int);
      if (v < 0) neg = true, v = -v;
      digits((unsigned long long)v, 10, 1);
    } else {
      digits(longs ? va_arg(ap, unsigned long) : va_arg(ap, unsigned), *f == 'x' ? 16 : 10, 1);
    }
    if (neg) t[len++] = '-';
    for (int k = len; k < width; k++) put(pad);
    while (len) put(t[--len]);
  }
  if (cap) out[n < cap ? n : cap - 1] = 0;
  return (int)n;
}
int snprintf(char *out, size_t cap, const char *f, ...) {
  va_list ap;
  va_start(ap, f);
  const int n = vsnprintf(out, cap, f, ap);
  va_end(ap);
  return n;
}
}
