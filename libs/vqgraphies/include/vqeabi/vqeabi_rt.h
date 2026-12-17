/**
 * @file vqeabi_rt.h
 * @brief Freestanding runtime for VQGraphies inside a QEAF native module.
 *
 * vqeabi_rt.c is the whole libc surface VQGraphies + QEAF + AMBER actually
 * reference (measured with nm -u): arena allocation, memory/string helpers,
 * snprintf, qsort, float math, ctype, clock and a read-only stdio bridge for
 * the TTF loader. A .qen module has no OS and qenlink rejects undefined
 * symbols, so the library supplies them.
 *
 * Only compile this file for the freestanding QEAF target: it defines libc
 * symbols (malloc, fopen, ...) and would collide with the host C runtime.
 */

#ifndef VQEABI_RT_H
#define VQEABI_RT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Arena reserved in .bss. The bridge allocates its ARGB framebuffer here
 * (720x1560x4 = 4.5 MiB); engine/vqe_font.c keeps one TTF copy per pixel size
 * it opens (each QEAF type size asks for 240 KiB), so a typical component page
 * adds ~1.8 MiB, plus glyph caches and the node tree. 7 MiB covers a full
 * 720x1560 page and still fits the 8 MiB module .bss bound. A smaller
 * 360x780 surface fits in 4 MiB; override with -DVQEABI_RT_ARENA_BYTES=... */
#ifndef VQEABI_RT_ARENA_BYTES
#define VQEABI_RT_ARENA_BYTES (7u * 1024u * 1024u)
#endif

/* Files served to fopen() by basename match (fonts, embedded assets). */
#define VQEABI_RT_MAX_FILES 8
#define VQEABI_RT_FILE_NAME_MAX 64

/** Reset arena, file table and clock. Use before any allocation, or in a
 *  host test between cases; never while VQGraphies still holds pointers. */
void   vqeabi_rt_reset(void);
size_t vqeabi_rt_arena_size(void);
size_t vqeabi_rt_arena_used(void);
size_t vqeabi_rt_arena_peak(void);

/**
 * Register @p data (not copied) under the basename of @p name so that
 * fopen("<any dir>/<name>") succeeds. Returns 0, or -1 when the table is full
 * or arguments are invalid. Re-registering the same name replaces the bytes.
 */
int    vqeabi_rt_add_file(const char *name, const void *data, size_t size);
int    vqeabi_rt_file_count(void);

/* Hooks between the table (vqeabi_io.c) and the stdio bridge (vqeabi_rt.c).
 * Both files are small and host-safe except vqeabi_rt.c, whose libc symbols
 * must only be linked into freestanding modules. */
/** Index of the entry whose basename matches @p path, or -1. */
int    vqeabi_rt_file_find(const char *path);
/** Bytes and length of entry @p index, or NULL when out of range. */
const unsigned char *vqeabi_rt_file_data(int index, size_t *size);
/** Clear the file table and the clock (called by vqeabi_rt_reset / tests). */
void   vqeabi_rt_io_reset(void);

/** Clock source for VQGraphies's clock()/frame statistics (v7+ on_tick). */
void     vqeabi_rt_set_clock_ms(uint64_t now_ms);
uint64_t vqeabi_rt_clock_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* VQEABI_RT_H */
