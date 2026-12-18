/* libc.c - freestanding memory routines for the libraries showcase module.
 *
 * qenlink rejects undefined symbols, so a native module has no libc. The
 * compiler still emits calls to memset/memcpy for struct copies and array
 * initialisers (the arm64 build does), so the module has to define them
 * itself. Volatile accesses keep the optimiser from rewriting a loop back
 * into a call to the very function being defined.
 */
#include <stddef.h>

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
