/* platform.h and the Arduino shim on QEAF: static arena, app storage, log. */
#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include "platform.h"
#include "platform_qeaf.h"

SerialShim Serial;

static unsigned char s_arena[2 * 1024 * 1024] __attribute__((aligned(16)));
static size_t s_used;
static bool s_oom;
static uint32_t s_rng = 0x1977A5C3u;

static void *arena(size_t n) {
  n = (n + 15) & ~(size_t)15;
  if (n > sizeof(s_arena) - s_used) { s_oom = true; return nullptr; }
  void *p = s_arena + s_used;
  s_used += n;
  return p;
}
bool platform_ok() { return !s_oom; }

void *plat_alloc_internal(size_t n) { return arena(n); }
void *plat_alloc_psram(size_t n) { return arena(n); }

void plat_log(const char *fmt, ...) {
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  g_api->log_utf8(buf);
}
void plat_report_memory(const char *) {}
void plat_init() {}
void plat_status(float, float, float) {}
void plat_log_iram(const char *, const void *) {}

/* Reads a whole file of at most cap bytes; returns its size, 0 on failure. */
static size_t load_file(const char *path, void *data, size_t cap) {
  void *buf = nullptr;
  size_t size = 0;
  if (g_api->read_file(path, &buf, &size) != 0) return 0;
  if (size > cap) size = 0;
  if (size) memcpy(data, buf, size);
  g_api->free(buf);
  return size;
}

bool plat_save(const void *data, size_t n) { return g_api->write_file("save.bin", data, n) == (int)n; }
bool plat_load(void *data, size_t n) { return load_file("data/save.bin", data, n) == n; }

/* The microSD /opencity folder becomes the app's private data folder. */
bool plat_readCard(const char *name, void *data, size_t cap, size_t *got) {
  char path[64];
  snprintf(path, sizeof(path), "data/%s", name);
  const size_t n = load_file(path, data, cap);
  if (got) *got = n;
  return n > 0;
}

unsigned long millis() { return g_now_ms; }
unsigned long micros() { return g_now_ms * 1000UL; }
void delay(unsigned long) {}   /* the runtime owns the loop: never block */
void randomSeed(unsigned long seed) { s_rng = seed ? (uint32_t)seed : 1u; }
long random(long howbig) {
  if (howbig <= 0) return 0;
  s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5;
  return (long)(s_rng % (uint32_t)howbig);
}
long random(long lo, long hi) { return lo >= hi ? lo : lo + random(hi - lo); }
