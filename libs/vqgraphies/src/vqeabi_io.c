/**
 * @file vqeabi_io.c
 * @brief Host-safe runtime hooks: in-memory file table and tick clock.
 *
 * These two pieces are the only "runtime" state vqeabi.c and vqeabi_app.c
 * depend on besides VQGraphies itself:
 *
 *   - the file table that maps a basename to embedded bytes (fonts mounted by
 *     vqeabi_mount_font_bytes() / vqeabi_mount_font_package()), served to
 *     engine/vqe_font.c's fopen()/fread() by the freestanding stdio bridge in
 *     vqeabi_rt.c;
 *   - the clock that VQGraphies timers and frame statistics read, fed from
 *     on_tick()'s now_ms on ABI v7+.
 *
 * Kept out of vqeabi_rt.c so the host archive (libvqeabi.a) does not define
 * libc symbols: host unit tests can link the bridge + lifecycle + this file
 * against the system libc, while freestanding .qen builds add vqeabi_rt.c.
 */

#include "vqeabi/vqeabi_rt.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/*============================================================================
 * FILE TABLE
 *===========================================================================*/

typedef struct {
    char                 name[VQEABI_RT_FILE_NAME_MAX];
    const unsigned char *data;
    size_t               len;
} io_file_t;

static io_file_t s_files[VQEABI_RT_MAX_FILES];
static int       s_file_count;

static const char *io_basename(const char *path)
{
    const char *base = path;
    for(const char *p = path; *p; p++) {
        if(*p == '/' || *p == '\\') base = p + 1;
    }
    return base;
}

int vqeabi_rt_add_file(const char *name, const void *data, size_t size)
{
    if(!name || !data || size == 0) return -1;
    const char *base = io_basename(name);
    size_t len = strlen(base);
    if(len == 0 || len >= VQEABI_RT_FILE_NAME_MAX) return -1;

    for(int i = 0; i < s_file_count; i++) {
        if(strcmp(s_files[i].name, base) == 0) {
            s_files[i].data = (const unsigned char *)data;
            s_files[i].len = size;
            return 0;
        }
    }
    if(s_file_count >= VQEABI_RT_MAX_FILES) return -1;
    io_file_t *slot = &s_files[s_file_count++];
    memcpy(slot->name, base, len + 1u);
    slot->data = (const unsigned char *)data;
    slot->len = size;
    return 0;
}

int vqeabi_rt_file_count(void)
{
    return s_file_count;
}

int vqeabi_rt_file_find(const char *path)
{
    if(!path) return -1;
    const char *base = io_basename(path);
    for(int i = 0; i < s_file_count; i++) {
        if(strcmp(s_files[i].name, base) == 0) return i;
    }
    return -1;
}

const unsigned char *vqeabi_rt_file_data(int index, size_t *size)
{
    if(index < 0 || index >= s_file_count) {
        if(size) *size = 0;
        return NULL;
    }
    if(size) *size = s_files[index].len;
    return s_files[index].data;
}

/*============================================================================
 * CLOCK
 *===========================================================================*/

static uint64_t s_clock_ms;

void vqeabi_rt_set_clock_ms(uint64_t now_ms)
{
    s_clock_ms = now_ms;
}

uint64_t vqeabi_rt_clock_ms(void)
{
    return s_clock_ms;
}

/*============================================================================
 * RESET (used by vqeabi_rt_reset() in the freestanding build and by tests)
 *===========================================================================*/

void vqeabi_rt_io_reset(void)
{
    memset(s_files, 0, sizeof(s_files));
    s_file_count = 0;
    s_clock_ms = 0;
}
