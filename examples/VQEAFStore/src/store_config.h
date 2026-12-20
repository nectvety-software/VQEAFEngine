/* VQEAF Store service address configuration.
 *
 * Freestanding (no libc) parser shared by src/main.c and the host unit test.
 * Defaults can be overridden at build time with
 *   -DSTORE_NET_HOST=\"192.168.1.10\" -DSTORE_NET_PORT=8099
 * and at runtime by assets/store.conf or data/store.json (read via read_file).
 *
 * store.conf accepts either one "host:port" address or key=value lines:
 *   host=192.168.1.10
 *   port=8099
 *   addr=192.168.1.10:8099
 * Unknown keys are ignored; invalid values are reported instead of silently
 * falling back to a different endpoint.
 */
#ifndef VQEAF_STORE_CONFIG_H
#define VQEAF_STORE_CONFIG_H

#ifndef STORE_NET_HOST
#define STORE_NET_HOST "127.0.0.1"
#endif
#ifndef STORE_NET_PORT
#define STORE_NET_PORT 8099
#endif

#define STORE_CFG_OK 0
#define STORE_CFG_ERR_EMPTY_HOST (-1)
#define STORE_CFG_ERR_HOST (-2)
#define STORE_CFG_ERR_EMPTY_PORT (-3)
#define STORE_CFG_ERR_PORT (-4)
#define STORE_CFG_ERR_ADDR (-5)

typedef struct {
    char host[64];
    int port;
} store_cfg_t;

static inline int sc_len(const char *text)
{
    int n = 0;
    if(text == 0) return 0;
    while(text[n] != '\0') n++;
    return n;
}

static inline void sc_copy(char *dst, int cap, const char *src)
{
    int i = 0;
    if(cap <= 0) return;
    if(src == 0) src = "";
    while(i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static inline int sc_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static inline int sc_char_eq_ci(char a, char b)
{
    if(a >= 'A' && a <= 'Z') a = (char)(a + 32);
    if(b >= 'A' && b <= 'Z') b = (char)(b + 32);
    return a == b;
}

static inline int sc_key_eq(const char *key, int key_len, const char *word)
{
    int i = 0;
    while(word[i] != '\0') {
        if(i >= key_len || !sc_char_eq_ci(key[i], word[i])) return 0;
        i++;
    }
    return i == key_len;
}

static inline int sc_host_valid(const char *host)
{
    int i = 0;
    int len = sc_len(host);
    if(len <= 0) return 0;
    if(len >= 64) return 0;
    if(host[0] == '.' || host[0] == '-') return 0;
    if(host[len - 1] == '.' || host[len - 1] == '-') return 0;
    for(i = 0; i < len; i++) {
        char c = host[i];
        int ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                 (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_';
        if(!ok) return 0;
    }
    return 1;
}

/* Parses a port in [start, end) after trimming surrounding whitespace.
 * Only decimal digits are accepted (no sign, no trailing text). */
static inline int sc_parse_port_range(const char *text, int start, int end, int *port)
{
    int i = start;
    int j = end;
    int value = 0;
    int digits = 0;
    if(port == 0) return STORE_CFG_ERR_PORT;
    while(i < j && sc_is_space(text[i])) i++;
    while(j > i && sc_is_space(text[j - 1])) j--;
    if(i >= j) return STORE_CFG_ERR_EMPTY_PORT;
    for(; i < j; i++) {
        char c = text[i];
        if(c < '0' || c > '9') return STORE_CFG_ERR_PORT;
        digits++;
        if(digits > 5) return STORE_CFG_ERR_PORT;
        value = value * 10 + (c - '0');
    }
    if(value < 1 || value > 65535) return STORE_CFG_ERR_PORT;
    *port = value;
    return STORE_CFG_OK;
}

/* Parses "host:port" (IPv4 address or hostname; IPv6 is not supported by
 * ABI v9). Returns STORE_CFG_OK and fills cfg on success. */
static inline int sc_parse_addr_range(const char *text, int start, int end,
                               store_cfg_t *cfg)
{
    int i = start;
    int j = end;
    int colon = -1;
    int k;
    if(cfg == 0) return STORE_CFG_ERR_ADDR;
    while(i < j && sc_is_space(text[i])) i++;
    while(j > i && sc_is_space(text[j - 1])) j--;
    if(i >= j) return STORE_CFG_ERR_EMPTY_HOST;
    for(k = i; k < j; k++) {
        if(text[k] == ':') {
            if(colon >= 0) return STORE_CFG_ERR_ADDR; /* IPv6 / extra colon */
            colon = k;
        }
    }
    if(colon < 0) return STORE_CFG_ERR_ADDR;
    int hlen = colon - i;
    int pstart = colon + 1;
    while(hlen > 0 && sc_is_space(text[i + hlen - 1])) hlen--;
    if(hlen <= 0) return STORE_CFG_ERR_EMPTY_HOST;
    if(hlen >= (int)sizeof(cfg->host)) return STORE_CFG_ERR_HOST;
    for(k = 0; k < hlen; k++) cfg->host[k] = text[i + k];
    cfg->host[hlen] = '\0';
    if(!sc_host_valid(cfg->host)) {
        cfg->host[0] = '\0';
        return STORE_CFG_ERR_HOST;
    }
    int port = 0;
    int rc = sc_parse_port_range(text, pstart, j, &port);
    if(rc != STORE_CFG_OK) {
        cfg->host[0] = '\0';
        return rc;
    }
    cfg->port = port;
    return STORE_CFG_OK;
}

static inline int sc_parse_addr(const char *text, store_cfg_t *cfg)
{
    if(text == 0) return STORE_CFG_ERR_EMPTY_HOST;
    return sc_parse_addr_range(text, 0, sc_len(text), cfg);
}

static inline void sc_defaults(store_cfg_t *cfg)
{
    if(cfg == 0) return;
    sc_copy(cfg->host, (int)sizeof(cfg->host), STORE_NET_HOST);
    cfg->port = STORE_NET_PORT;
}

/* Applies one key=value pair (or a bare host:port line) to cfg. */
static inline int sc_apply_value(const char *key, int key_len, const char *value,
                          store_cfg_t *cfg)
{
    if(sc_key_eq(key, key_len, "host")) {
        int i = 0;
        int vlen = sc_len(value);
        while(i < vlen && sc_is_space(value[i])) i++;
        while(vlen > i && sc_is_space(value[vlen - 1])) vlen--;
        if(vlen <= i) return STORE_CFG_ERR_EMPTY_HOST;
        if(vlen - i >= (int)sizeof(cfg->host)) return STORE_CFG_ERR_HOST;
        char host[64];
        int k;
        for(k = 0; k < vlen - i; k++) host[k] = value[i + k];
        host[vlen - i] = '\0';
        if(!sc_host_valid(host)) return STORE_CFG_ERR_HOST;
        sc_copy(cfg->host, (int)sizeof(cfg->host), host);
        return STORE_CFG_OK;
    }
    if(sc_key_eq(key, key_len, "port")) {
        int port = 0;
        int rc = sc_parse_port_range(value, 0, sc_len(value), &port);
        if(rc != STORE_CFG_OK) return rc;
        cfg->port = port;
        return STORE_CFG_OK;
    }
    if(sc_key_eq(key, key_len, "addr") || sc_key_eq(key, key_len, "address")) {
        return sc_parse_addr(value, cfg);
    }
    return STORE_CFG_OK; /* unknown key: ignored */
}

/* Parses a store.conf text. cfg must already contain the defaults. */
static inline int sc_parse_conf(const char *text, int len, store_cfg_t *cfg)
{
    int pos = 0;
    if(text == 0 || cfg == 0) return STORE_CFG_OK;
    if(len < 0) len = sc_len(text);
    while(pos < len) {
        int line_start = pos;
        int line_end = pos;
        int eq = -1;
        int k;
        while(line_end < len && text[line_end] != '\n') line_end++;
        pos = line_end < len ? line_end + 1 : len;
        while(line_start < line_end && sc_is_space(text[line_start]))
            line_start++;
        while(line_end > line_start && sc_is_space(text[line_end - 1]))
            line_end--;
        if(line_start >= line_end) continue;
        if(text[line_start] == '#' || text[line_start] == ';') continue;
        for(k = line_start; k < line_end; k++) {
            if(text[k] == '=') {
                eq = k;
                break;
            }
        }
        if(eq < 0) {
            int rc = sc_parse_addr_range(text, line_start, line_end, cfg);
            if(rc != STORE_CFG_OK) return rc;
            continue;
        }
        int key_start = line_start;
        int key_end = eq;
        int val_start = eq + 1;
        int val_end = line_end;
        while(key_start < key_end && sc_is_space(text[key_start]))
            key_start++;
        while(key_end > key_start && sc_is_space(text[key_end - 1]))
            key_end--;
        while(val_start < val_end && sc_is_space(text[val_start]))
            val_start++;
        while(val_end > val_start && sc_is_space(text[val_end - 1]))
            val_end--;
        if(key_start >= key_end) continue;
        if(val_start >= val_end) {
            /* Validate the key so "host=" and "port=" report a precise error. */
            if(sc_key_eq(text + key_start, key_end - key_start, "host"))
                return STORE_CFG_ERR_EMPTY_HOST;
            if(sc_key_eq(text + key_start, key_end - key_start, "port"))
                return STORE_CFG_ERR_EMPTY_PORT;
            if(sc_key_eq(text + key_start, key_end - key_start, "addr") ||
               sc_key_eq(text + key_start, key_end - key_start, "address"))
                return STORE_CFG_ERR_ADDR;
            continue;
        }
        char key[24];
        char value[256];
        int klen = key_end - key_start;
        int vlen = val_end - val_start;
        if(klen >= (int)sizeof(key)) klen = (int)sizeof(key) - 1;
        if(vlen >= (int)sizeof(value)) vlen = (int)sizeof(value) - 1;
        for(k = 0; k < klen; k++) key[k] = text[key_start + k];
        key[klen] = '\0';
        for(k = 0; k < vlen; k++) value[k] = text[val_start + k];
        value[vlen] = '\0';
        int rc = sc_apply_value(key, klen, value, cfg);
        if(rc != STORE_CFG_OK) return rc;
    }
    return STORE_CFG_OK;
}

/* Minimal scan for a JSON string/number field; enough for data/store.json
 * ({"host":"...","port":8099}) without pulling a JSON parser into .qen. */
static inline int sc_json_find(const char *text, int len, const char *key,
                        int *value_start)
{
    int klen = sc_len(key);
    int i;
    for(i = 0; i + klen + 1 < len; i++) {
        int j;
        if(text[i] != '"') continue;
        for(j = 0; j < klen; j++)
            if(text[i + 1 + j] != key[j]) break;
        if(j != klen) continue;
        if(text[i + 1 + klen] != '"') continue;
        j = i + klen + 2;
        while(j < len && sc_is_space(text[j])) j++;
        if(j >= len || text[j] != ':') continue;
        j++;
        while(j < len && sc_is_space(text[j])) j++;
        if(value_start != 0) *value_start = j;
        return j;
    }
    return -1;
}

static inline int sc_parse_json(const char *text, int len, store_cfg_t *cfg)
{
    int pos;
    int rc;
    if(text == 0 || cfg == 0) return STORE_CFG_OK;
    if(len < 0) len = sc_len(text);
    pos = sc_json_find(text, len, "addr", 0);
    if(pos < 0) pos = sc_json_find(text, len, "address", 0);
    if(pos >= 0) {
        int start;
        int end;
        if(pos >= len || text[pos] != '"') return STORE_CFG_ERR_ADDR;
        start = pos + 1;
        end = start;
        while(end < len && text[end] != '"') {
            if(text[end] == '\\') return STORE_CFG_ERR_ADDR;
            end++;
        }
        if(end >= len) return STORE_CFG_ERR_ADDR;
        rc = sc_parse_addr_range(text, start, end, cfg);
        if(rc != STORE_CFG_OK) return rc;
    }
    pos = sc_json_find(text, len, "host", 0);
    if(pos >= 0) {
        int start;
        int end;
        if(pos >= len || text[pos] != '"') return STORE_CFG_ERR_HOST;
        start = pos + 1;
        end = start;
        while(end < len && text[end] != '"') {
            if(text[end] == '\\') return STORE_CFG_ERR_HOST;
            end++;
        }
        if(end >= len) return STORE_CFG_ERR_HOST;
        char host[64];
        int hlen = end - start;
        int k;
        if(hlen <= 0) return STORE_CFG_ERR_EMPTY_HOST;
        if(hlen >= (int)sizeof(host)) return STORE_CFG_ERR_HOST;
        for(k = 0; k < hlen; k++) host[k] = text[start + k];
        host[hlen] = '\0';
        if(!sc_host_valid(host)) return STORE_CFG_ERR_HOST;
        sc_copy(cfg->host, (int)sizeof(cfg->host), host);
    }
    pos = sc_json_find(text, len, "port", 0);
    if(pos >= 0) {
        int end = pos;
        int port = 0;
        if(pos >= len) return STORE_CFG_ERR_PORT;
        if(text[pos] == '"') {
            int start = pos + 1;
            end = start;
            while(end < len && text[end] != '"') end++;
            if(end >= len) return STORE_CFG_ERR_PORT;
            rc = sc_parse_port_range(text, start, end, &port);
        } else {
            while(end < len && text[end] >= '0' && text[end] <= '9') end++;
            if(end == pos) return STORE_CFG_ERR_PORT;
            rc = sc_parse_port_range(text, pos, end, &port);
        }
        if(rc != STORE_CFG_OK) return rc;
        cfg->port = port;
    }
    return STORE_CFG_OK;
}

static inline const char *sc_error_text(int err)
{
    switch(err) {
    case STORE_CFG_ERR_EMPTY_HOST: return "thiếu host";
    case STORE_CFG_ERR_HOST: return "host không hợp lệ";
    case STORE_CFG_ERR_EMPTY_PORT: return "thiếu port";
    case STORE_CFG_ERR_PORT: return "port phải từ 1 đến 65535";
    case STORE_CFG_ERR_ADDR: return "định dạng phải là host:port";
    default: return "giá trị không hợp lệ";
    }
}

#endif /* VQEAF_STORE_CONFIG_H */
