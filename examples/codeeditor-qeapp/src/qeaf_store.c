/* qeaf_store.c - project container, RAM backend and v7 disk backend. */
#include "qeaf_store.h"

#include <string.h>

#include "qeaf_code_util.h"

/* ---- small scanners -----------------------------------------------------
 * A hand-written parser rather than sscanf: the module is freestanding and
 * has no libc. Every helper takes the cursor by pointer and refuses to read
 * past `len`, so a truncated file fails at the first missing byte instead of
 * running into whatever follows it in memory. */

static int at_word(const char *b, int len, int *i, char *out, int cap)
{
    int n = 0;
    while(*i < len && b[*i] != ' ' && b[*i] != '\n') {
        if(n < cap - 1) out[n++] = b[*i];
        (*i)++;
    }
    out[n] = '\0';
    return n;
}

static int at_int(const char *b, int len, int *i, int *out)
{
    int value = 0, digits = 0;
    while(*i < len && b[*i] >= '0' && b[*i] <= '9') {
        value = value * 10 + (b[*i] - '0');
        if(value > 1000000) return -1;
        (*i)++;
        digits++;
    }
    if(digits == 0) return -1;
    *out = value;
    return 0;
}

static int at_char(const char *b, int len, int *i, char want)
{
    if(*i >= len || b[*i] != want) return -1;
    (*i)++;
    return 0;
}

static int same(const char *a, const char *b)
{
    int i = 0;
    while(a[i] != '\0' && b[i] != '\0') {
        if(a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

/* Appends `s`; fails when the buffer was too small, which `qeaf_append_str`
 * cannot report on its own because it truncates silently. */
static int app(char *out, int cap, int *p, const char *s)
{
    int before = *p;
    *p = qeaf_append_str(out, cap, *p, s);
    return (*p - before) == qeaf_strlen(s) ? 0 : -1;
}

static int app_int(char *out, int cap, int *p, int value)
{
    char num[12];
    qeaf_int_str(value, num);
    return app(out, cap, p, num);
}

/* ---- container ---------------------------------------------------------- */

int qep_encode(const qeaf_editor_t *ed, char *out, int cap)
{
    int i, k, p = 0;

    if(ed == NULL || out == NULL || cap <= 0) return -1;
    if(ed->count <= 0 || ed->count > ED_FILES) return -1;

    if(app(out, cap, &p, "QEP1 ") != 0) return -1;
    if(app_int(out, cap, &p, ed->count) != 0) return -1;
    if(app(out, cap, &p, "\n") != 0) return -1;

    for(i = 0; i < ed->count; i++) {
        const qeaf_ed_file_t *f = &ed->files[i];
        int len = qeaf_strlen(f->text);

        if(app(out, cap, &p, "F ") != 0) return -1;
        if(app_int(out, cap, &p, f->lang) != 0) return -1;
        if(app(out, cap, &p, " ") != 0) return -1;
        if(app(out, cap, &p, f->ext) != 0) return -1;
        if(app(out, cap, &p, " ") != 0) return -1;
        if(app(out, cap, &p, f->name) != 0) return -1;
        if(app(out, cap, &p, " ") != 0) return -1;
        if(app_int(out, cap, &p, len) != 0) return -1;
        if(app(out, cap, &p, "\n") != 0) return -1;

        /* The payload is copied raw, so it must fit with its trailing
         * separator and the final NUL. */
        if(p + len + 2 > cap) return -1;
        for(k = 0; k < len; k++) out[p++] = f->text[k];
        out[p++] = '\n';
        out[p] = '\0';
    }
    return p;
}

/* Reads one F record's header. `i` is left on the first payload byte. */
static int read_record_header(const char *b, int len, int *i, int *lang,
                              char *ext, int ext_cap, char *name,
                              int name_cap, int *flen)
{
    if(at_char(b, len, i, 'F') != 0) return -1;
    if(at_char(b, len, i, ' ') != 0) return -1;
    if(at_int(b, len, i, lang) != 0) return -1;
    if(at_char(b, len, i, ' ') != 0) return -1;
    if(at_word(b, len, i, ext, ext_cap) <= 0) return -1;
    if(at_char(b, len, i, ' ') != 0) return -1;
    if(at_word(b, len, i, name, name_cap) <= 0) return -1;
    if(at_char(b, len, i, ' ') != 0) return -1;
    if(at_int(b, len, i, flen) != 0) return -1;
    if(at_char(b, len, i, '\n') != 0) return -1;
    return 0;
}

int qep_decode(const char *buf, int len, qeaf_editor_t *ed)
{
    int i = 0, count = 0, k, n;
    char word[8];

    if(buf == NULL || ed == NULL || len <= 0) return -1;
    if(at_word(buf, len, &i, word, (int)sizeof(word)) != 4) return -1;
    if(!same(word, "QEP1")) return -1;
    if(at_char(buf, len, &i, ' ') != 0) return -1;
    if(at_int(buf, len, &i, &count) != 0) return -1;
    if(count <= 0 || count > ED_FILES) return -1;
    if(at_char(buf, len, &i, '\n') != 0) return -1;

    for(k = 0; k < count; k++) {
        int lang = 0, flen = 0;
        if(read_record_header(buf, len, &i, &lang, ed->files[k].ext,
                              (int)sizeof(ed->files[k].ext),
                              ed->files[k].name,
                              (int)sizeof(ed->files[k].name), &flen) != 0)
            return -1;
        if(flen < 0 || flen >= QEAF_CODE_LEN) return -1;
        if(i + flen > len) return -1;
        for(n = 0; n < flen; n++) ed->files[k].text[n] = buf[i + n];
        ed->files[k].text[flen] = '\0';
        ed->files[k].lang = lang;
        i += flen;
        if(at_char(buf, len, &i, '\n') != 0) return -1;
    }
    ed->count = count;
    return 0;
}

int qep_meta(const char *buf, int len, store_entry_t *out)
{
    int i = 0, count = 0, k;
    char word[8], ext[8], name[STORE_NAME_MAX];

    if(buf == NULL || out == NULL || len <= 0) return -1;
    if(at_word(buf, len, &i, word, (int)sizeof(word)) != 4) return -1;
    if(!same(word, "QEP1")) return -1;
    if(at_char(buf, len, &i, ' ') != 0) return -1;
    if(at_int(buf, len, &i, &count) != 0) return -1;
    if(count <= 0 || count > ED_FILES) return -1;
    if(at_char(buf, len, &i, '\n') != 0) return -1;

    out->files = count;
    out->bytes = len;
    out->langs = 0;
    for(k = 0; k < count; k++) {
        int lang = 0, flen = 0;
        if(read_record_header(buf, len, &i, &lang, ext, (int)sizeof(ext), name,
                              (int)sizeof(name), &flen) != 0)
            return -1;
        if(flen < 0 || i + flen > len) return -1;
        if(lang >= 0 && lang < 32) out->langs |= 1u << (unsigned)lang;
        i += flen;
        if(at_char(buf, len, &i, '\n') != 0) return -1;
    }
    return 0;
}

/* ---- RAM backend -------------------------------------------------------- */

static struct {
    char name[STORE_NAME_MAX];
    int len;
    char data[STORE_BLOB_MAX];
} g_ram[STORE_SLOTS];
static int g_ram_count;

static int ram_find(const char *name)
{
    int i;
    for(i = 0; i < g_ram_count; i++)
        if(same(g_ram[i].name, name)) return i;
    return -1;
}

/* ---- disk backend ------------------------------------------------------- */

static void disk_path(char *out, int cap, const char *name)
{
    int p = 0;
    p = qeaf_append_str(out, cap, p, STORE_DIR "/");
    p = qeaf_append_str(out, cap, p, name);
    (void)qeaf_append_str(out, cap, p, ".qep");
}

/* read_file keeps package-root semantics; only the reserved "data/" prefix
 * resolves to the app-private directory that write_file/list_dir/remove_file
 * already use. */
static void disk_read_path(char *out, int cap, const char *name)
{
    int p = 0;
    p = qeaf_append_str(out, cap, p, "data/" STORE_DIR "/");
    p = qeaf_append_str(out, cap, p, name);
    (void)qeaf_append_str(out, cap, p, ".qep");
}

/* ---- shared helpers ----------------------------------------------------- */

int store_name_valid(const char *name)
{
    int i = 0;

    if(name == NULL) return 0;
    if(name[0] == '\0' || name[0] == ' ') return 0;
    while(name[i] != '\0') {
        char c = name[i];
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ';
        if(!ok) return 0;
        i++;
        if(i > 12) return 0;
    }
    return 1;
}

void store_next_name(const store_t *s, char *out)
{
    int n = 1, i, taken;
    char candidate[STORE_NAME_MAX];

    for(;;) {
        int p = 0;
        p = qeaf_append_str(candidate, STORE_NAME_MAX, p, "project-");
        (void)qeaf_append_int(candidate, STORE_NAME_MAX, p, n);
        taken = 0;
        for(i = 0; i < s->count; i++)
            if(same(s->entries[i].name, candidate)) taken = 1;
        if(!taken) break;
        n++;
        if(n > 999) break;
    }
    qeaf_copy_trunc(out, candidate, STORE_NAME_MAX);
}

const char *store_mode(const store_t *s)
{
    return (s != NULL && s->disk) ? "DISK" : "RAM";
}

/* ---- interface ---------------------------------------------------------- */

int store_init(store_t *s, const qeaf_app_api_v6 *api)
{
    const qeaf_app_api_v7 *v7 = qeaf_api_v7(api);

    if(s == NULL) return -1;
    memset(s, 0, sizeof(*s));
    s->disk = (v7 != NULL && v7->write_file != NULL && v7->list_dir != NULL &&
               v7->remove_file != NULL) ? 1 : 0;
    s->api = s->disk ? v7 : NULL;
    return store_refresh(s);
}

int store_refresh(store_t *s)
{
    s->count = 0;
    if(s == NULL) return -1;

    if(!s->disk) {
        int i;
        for(i = 0; i < g_ram_count && s->count < STORE_SLOTS; i++) {
            store_entry_t *e = &s->entries[s->count];
            qeaf_copy_trunc(e->name, g_ram[i].name, STORE_NAME_MAX);
            if(qep_meta(g_ram[i].data, g_ram[i].len, e) != 0) {
                e->files = 0;
                e->bytes = g_ram[i].len;
                e->langs = 0;
            }
            s->count++;
        }
        return 0;
    }

    {
        char listing[256];
        int n = s->api->list_dir(STORE_DIR, listing, (uint32_t)sizeof(listing));
        int i = 0;

        if(n < 0) return -1;
        while(i < n && s->count < STORE_SLOTS) {
            char name[STORE_NAME_MAX];
            int len = 0;

            while(i < n && (listing[i] == '\n' || listing[i] == '\r')) i++;
            while(i < n && listing[i] != '\n' && listing[i] != '\r' &&
                  len < STORE_NAME_MAX - 1) {
                name[len++] = listing[i++];
            }
            while(i < n && listing[i] != '\n' && listing[i] != '\r') i++;
            name[len] = '\0';

            /* Only our own container files; a directory entry arrives with a
             * trailing '/' and is skipped by the extension test. */
            if(len > 4 && same(name + len - 4, ".qep")) {
                void *blob = NULL;
                size_t size = 0;
                char path[64];
                store_entry_t *e = &s->entries[s->count];

                name[len - 4] = '\0';
                qeaf_copy_trunc(e->name, name, STORE_NAME_MAX);
                e->files = 0;
                e->bytes = 0;
                e->langs = 0;
                disk_read_path(path, (int)sizeof(path), e->name);
                if(s->api->read_file(path, &blob, &size) == 0 && blob != NULL) {
                    if((int)size > 0) {
                        (void)qep_meta((const char *)blob, (int)size, e);
                    }
                    s->api->free(blob);
                }
                s->count++;
            }
        }
    }
    return 0;
}

int store_load(store_t *s, const char *name, qeaf_editor_t *ed)
{
    int rc;

    if(s == NULL || name == NULL || ed == NULL) return -1;

    if(!s->disk) {
        int slot = ram_find(name);
        if(slot < 0) return -1;
        return qep_decode(g_ram[slot].data, g_ram[slot].len, ed);
    }

    {
        void *blob = NULL;
        size_t size = 0;
        char path[64];

        disk_read_path(path, (int)sizeof(path), name);
        if(s->api->read_file(path, &blob, &size) != 0 || blob == NULL) return -1;
        rc = qep_decode((const char *)blob, (int)size, ed);
        s->api->free(blob);
    }
    return rc;
}

int store_save(store_t *s, const char *name, const qeaf_editor_t *ed)
{
    static char blob[STORE_BLOB_MAX];
    int len;

    if(s == NULL || ed == NULL || !store_name_valid(name)) return -1;

    len = qep_encode(ed, blob, (int)sizeof(blob));
    if(len <= 0) return -1;

    if(!s->disk) {
        int slot = ram_find(name);
        if(slot < 0) {
            if(g_ram_count >= STORE_SLOTS) return -1;
            slot = g_ram_count++;
        }
        if(len > STORE_BLOB_MAX) return -1;
        qeaf_copy_trunc(g_ram[slot].name, name, STORE_NAME_MAX);
        memcpy(g_ram[slot].data, blob, (size_t)len);
        g_ram[slot].len = len;
        return store_refresh(s);
    }

    {
        char path[64];
        disk_path(path, (int)sizeof(path), name);
        if(s->api->write_file(path, blob, (size_t)len) != len) return -1;
    }
    return store_refresh(s);
}

int store_remove(store_t *s, const char *name)
{
    if(s == NULL || name == NULL) return -1;

    if(!s->disk) {
        int slot = ram_find(name);
        int i;
        if(slot < 0) return -1;
        for(i = slot; i < g_ram_count - 1; i++) g_ram[i] = g_ram[i + 1];
        g_ram_count--;
        return store_refresh(s);
    }

    {
        char path[64];
        disk_path(path, (int)sizeof(path), name);
        if(s->api->remove_file(path) != 0) return -1;
    }
    return store_refresh(s);
}
