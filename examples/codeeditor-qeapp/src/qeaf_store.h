/* qeaf_store.h - project storage.
 *
 * A project is one file on disk (or one slot in RAM) holding every source file
 * of the project. Two backends, one interface:
 *
 *   disk  the ABI v7 write_file/list_dir/remove_file calls, rooted at the
 *         app's own data directory. This is what actually persists.
 *   ram   a fixed table of slots. ABI v6 has no write call, so on a v6 host
 *         there is nowhere to persist to; the app still has to be usable, so
 *         projects live for the session and the UI says so.
 *
 * Which one is active is decided once, in store_init, by asking the table
 * whether it is v7. Nothing else in the app branches on it.
 *
 * The container is text with length-prefixed payloads:
 *
 *   QEP1 <count>\n
 *   F <lang> <ext> <name> <len>\n
 *   <len bytes>\n
 *   ... one F record per file
 *
 * Lengths are explicit because source text contains newlines and every byte
 * that a delimiter would collide with. The format is versioned by its first
 * word, so a short or truncated file is rejected rather than half-loaded.
 */
#ifndef QEAF_STORE_H
#define QEAF_STORE_H

#include "qeaf_api.h"
#include "qeaf_editor.h"

#define STORE_NAME_MAX 16
#define STORE_SLOTS 4
#define STORE_BLOB_MAX 4096
/* Relative to the app's private data directory (ABI v7/v8 rejects absolute
 * paths in write_file/list_dir/remove_file, and QEAF_APP_DATA roots it). */
#define STORE_DIR "apps/codeeditor/projects"

typedef struct {
    char name[STORE_NAME_MAX];
    int files;
    int bytes;
    unsigned int langs; /* 1u << QEAF_LANG_* */
} store_entry_t;

typedef struct {
    const qeaf_app_api_v7 *api; /* NULL on a v6 host: RAM backend */
    int disk;
    int count;
    store_entry_t entries[STORE_SLOTS];
} store_t;

/* Picks the backend and loads the project list. Returns 0 on success. */
int store_init(store_t *s, const qeaf_app_api_v6 *api);

/* Re-reads the list from the backend (after a save, create or delete). */
int store_refresh(store_t *s);

/* Replaces the editor's contents with the stored project. Returns 0 on
 * success; -1 when the project is missing, unreadable or corrupt. */
int store_load(store_t *s, const char *name, qeaf_editor_t *ed);

/* Serialises the editor into the named project, creating or overwriting it.
 * Returns 0 on success, -1 on a write error, an invalid name or a project too
 * large for a RAM slot. */
int store_save(store_t *s, const char *name, const qeaf_editor_t *ed);

int store_remove(store_t *s, const char *name);

/* 1..12 characters of letters, digits, space, '-' or '_'; no leading space. */
int store_name_valid(const char *name);

/* "project-1", "project-2", ... skipping names already taken. */
void store_next_name(const store_t *s, char *out);

/* "DISK" or "RAM" - what the list screen shows, so the user is never in doubt
 * about whether closing the app keeps the work. */
const char *store_mode(const store_t *s);

/* Container format, exposed so the host test can pin it byte for byte. */
int qep_encode(const qeaf_editor_t *ed, char *out, int cap);
int qep_decode(const char *buf, int len, qeaf_editor_t *ed);
int qep_meta(const char *buf, int len, store_entry_t *out);

#endif /* QEAF_STORE_H */
