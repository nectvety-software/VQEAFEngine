/* libc.c - freestanding memory routines for the Playlist Player module.
 *
 * qenlink rejects undefined symbols, so a native module has no libc, but the
 * compiler still lowers large struct copies (for example the 212-byte
 * qeaf_plyr_event_t copied by qeaf_plyr_next_event and qeaf_plyr_push) to
 * calls to these routines. Same convention as the other native examples.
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
