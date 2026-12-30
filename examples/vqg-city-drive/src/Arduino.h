/* Minimal Arduino API for the game sources on QEAF (no libc). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#define PROGMEM
#define pgm_read_byte(a) (*(const unsigned char*)(a))
#define pgm_read_word(a) (*(const unsigned short*)(a))
#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
/* std::min/std::max semantics, as in Arduino-ESP32 3.x */
template <class T> constexpr const T& min(const T& a, const T& b) { return b < a ? b : a; }
template <class T> constexpr const T& max(const T& a, const T& b) { return a < b ? b : a; }
unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
void randomSeed(unsigned long seed);
long random(long howbig);
long random(long lo, long hi);
struct SerialShim {
  void begin(long) {}
  void print(const char*) {}
  void println(const char*) {}
  void printf(const char*, ...) {}
};
extern SerialShim Serial;
