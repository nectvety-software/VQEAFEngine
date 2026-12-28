/* Runtime decryptor stub linked into a sealed `.qen` module (`--protect`).
 *
 * This object is linked LAST, after all application objects, so its code lives
 * past every encrypted byte span and stays executable while the app's code,
 * rodata and .data initializers on disk (and on flash) are ChaCha20 ciphertext.
 * The first lifecycle wrapper call verifies a keyed SipHash-2-4 tag over the
 * ciphertext and metadata, makes code pages RWX with mprotect, decrypts all
 * three spans in place at their original link addresses, wipes stack key
 * material, restores RX on full code pages, and calls the real app hook.
 *
 * Freestanding, no libc, no strings, no jump tables, no writable globals other
 * than `qseal_cfg` (which is patched by qenseal.py after linking).
 */
#include <stdint.h>

#define QSEAL_MAGIC 0x515345414C303031ULL
#define QSEAL_ABSENT 0xFFFFFFFFFFFFFFFFULL
#define QSEAL_STATE_LOCKED 0ULL
#define QSEAL_STATE_OK 1ULL
#define QSEAL_STATE_FAILED 2ULL

typedef struct {
    volatile uint64_t magic;          /*   0 */
    volatile uint64_t state;          /*   8 */
    volatile uint64_t span0_off;      /*  16 code span (image-relative) */
    volatile uint64_t span0_len;      /*  24 */
    volatile uint64_t span1_off;      /*  32 rodata span */
    volatile uint64_t span1_len;      /*  40 */
    volatile uint64_t span2_off;      /*  48 data span (excludes qseal_cfg) */
    volatile uint64_t span2_len;      /*  56 */
    volatile uint64_t self_off;       /*  64 image offset of qseal_wrap_create */
    volatile uint64_t code_rx_size;   /*  72 full code pages to restore RX */
    volatile uint64_t mprotect_len;   /*  80 align_up(code_size, 4096) */
    volatile uint64_t tag;            /*  88 SipHash-2-4 over hdr+ciphertext */
    volatile uint64_t nonce_lo;       /*  96 nonce bytes 0..7 (little-endian) */
    volatile uint64_t nonce_hi;       /* 104 nonce bytes 8..11 (low 32 bits) */
    volatile uint64_t fn_create;      /* 112 */
    volatile uint64_t fn_start;       /* 120 */
    volatile uint64_t fn_pause;       /* 128 */
    volatile uint64_t fn_resume;      /* 136 */
    volatile uint64_t fn_stop;        /* 144 */
    volatile uint64_t fn_destroy;     /* 152 */
    volatile uint64_t fn_on_input;    /* 160 */
    volatile uint64_t fn_on_tick;     /* 168 */
    uint8_t share_a[32];              /* 176 XOR share A of key */
    uint8_t share_b[32];              /* 208 XOR share B of key (size 240) */
} qseal_cfg_t;

_Static_assert(sizeof(qseal_cfg_t) == 240, "qseal_cfg_t must be 240 bytes");
_Static_assert(__builtin_offsetof(qseal_cfg_t, tag) == 88, "tag offset");
_Static_assert(__builtin_offsetof(qseal_cfg_t, fn_create) == 112, "fn_create offset");
_Static_assert(__builtin_offsetof(qseal_cfg_t, share_a) == 176, "share_a offset");
_Static_assert(__builtin_offsetof(qseal_cfg_t, share_b) == 208, "share_b offset");

/* Non-zero initializers keep the whole struct in PROGBITS .data (not .bss). */
__attribute__((visibility("hidden"), aligned(8)))
volatile qseal_cfg_t qseal_cfg = {
    QSEAL_MAGIC, 1ULL,
    1ULL, 1ULL, 1ULL, 1ULL, 1ULL, 1ULL,
    1ULL, 1ULL, 1ULL, 1ULL, 1ULL, 1ULL,
    1ULL, 1ULL, 1ULL, 1ULL, 1ULL, 1ULL, 1ULL, 1ULL,
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
     17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32},
    {33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48,
     49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64}
};

/* Forward declarations with hidden visibility: internal references use direct
 * PC-relative addressing (R_X86_64_PC32 / ADR+ADD) instead of GOT indirection.
 * The .qen export table is emitted by qenseal.py from the original lifecycle
 * names, so wrappers do not need ELF default visibility to be found. */
__attribute__((visibility("hidden"))) void *qseal_wrap_create(const void *api);
__attribute__((visibility("hidden"))) int qseal_wrap_start(void *handle);
__attribute__((visibility("hidden"))) int qseal_wrap_pause(void *handle);
__attribute__((visibility("hidden"))) int qseal_wrap_resume(void *handle);
__attribute__((visibility("hidden"))) int qseal_wrap_stop(void *handle);
__attribute__((visibility("hidden"))) void qseal_wrap_destroy(void *handle);
__attribute__((visibility("hidden"))) void qseal_wrap_on_input(void *handle, const void *event);
__attribute__((visibility("hidden"))) int qseal_wrap_on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms);

static long qseal_mprotect_raw(uintptr_t addr, uint64_t len, uint64_t prot)
{
#if defined(__aarch64__)
    register long r0 __asm__("x0") = (long)addr;
    register long r1 __asm__("x1") = (long)len;
    register long r2 __asm__("x2") = (long)prot;
    register long r8 __asm__("x8") = 226; /* __NR_mprotect */
    __asm__ volatile("svc #0"
                     : "=r"(r0)
                     : "0"(r0), "r"(r1), "r"(r2), "r"(r8)
                     : "memory", "cc");
    return r0;
#elif defined(__x86_64__)
    long ret;
    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(10L), "D"((long)addr), "S"((long)len), "d"((long)prot)
                     : "rcx", "r11", "memory", "cc");
    return ret;
#else
    (void)addr; (void)len; (void)prot;
    return -38;
#endif
}

static int qseal_protect_pages(uintptr_t addr, uint64_t len, uint64_t prot)
{
    if (len == 0) {
        return 1;
    }
    return qseal_mprotect_raw(addr, len, prot) == 0 ? 1 : 0;
}

static void qseal_icache_sync(void)
{
#if defined(__aarch64__)
    /* `ic iallu` is EL1-only (SIGILL at EL0). The second mprotect after
     * decryption performs cache maintenance in kernel context (kernel-qeaf
     * protect_user cleans dcache and runs ic_iallu at EL1; Linux mprotect
     * flushes icache on permission change). EL0 barriers finish the sequence. */
    __asm__ volatile("dsb sy\n\tdsb ish\n\tisb" ::: "memory");
#elif defined(__x86_64__)
    __asm__ volatile("mfence" ::: "memory");
#endif
}

static uint32_t qseal_ld32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t qseal_ld64(const uint8_t *p)
{
    return (uint64_t)qseal_ld32(p) | ((uint64_t)qseal_ld32(p + 4) << 32);
}

static uint32_t qseal_rotl32(uint32_t x, unsigned n)
{
    return (x << n) | (x >> (32u - n));
}

#define QSEAL_QR(a, b, c, d) do {       \
    a += b; d ^= a; d = qseal_rotl32(d, 16); \
    c += d; b ^= c; b = qseal_rotl32(b, 12); \
    a += b; d ^= a; d = qseal_rotl32(d, 8);  \
    c += d; b ^= c; b = qseal_rotl32(b, 7);  \
} while (0)

static void qseal_chacha_block(uint8_t stream[64], const uint8_t key[32],
                               uint32_t counter, const uint32_t nonce[3])
{
    uint32_t init[16];
    uint32_t x[16];
    unsigned i;
    init[0] = 0x61707865u; init[1] = 0x3320646eu;
    init[2] = 0x79622d32u; init[3] = 0x6b206574u;
    for (i = 0; i < 8; i++) {
        init[4 + i] = qseal_ld32(key + i * 4u);
    }
    init[12] = counter;
    init[13] = nonce[0]; init[14] = nonce[1]; init[15] = nonce[2];
    for (i = 0; i < 16; i++) {
        x[i] = init[i];
    }
    for (i = 0; i < 10; i++) {
        QSEAL_QR(x[0], x[4], x[8], x[12]);
        QSEAL_QR(x[1], x[5], x[9], x[13]);
        QSEAL_QR(x[2], x[6], x[10], x[14]);
        QSEAL_QR(x[3], x[7], x[11], x[15]);
        QSEAL_QR(x[0], x[5], x[10], x[15]);
        QSEAL_QR(x[1], x[6], x[11], x[12]);
        QSEAL_QR(x[2], x[7], x[8], x[13]);
        QSEAL_QR(x[3], x[4], x[9], x[14]);
    }
    for (i = 0; i < 16; i++) {
        uint32_t v = x[i] + init[i];
        stream[i * 4u + 0u] = (uint8_t)(v & 0xffu);
        stream[i * 4u + 1u] = (uint8_t)((v >> 8) & 0xffu);
        stream[i * 4u + 2u] = (uint8_t)((v >> 16) & 0xffu);
        stream[i * 4u + 3u] = (uint8_t)((v >> 24) & 0xffu);
    }
    for (i = 0; i < 16; i++) {
        init[i] = 0;
        x[i] = 0;
    }
}

/* Domain-separated span nonce: XOR domain tag into nonce bytes 0..3. */
static void qseal_xor_span(uint8_t *dst, uint64_t len, const uint8_t key[32],
                           uint64_t nonce_lo, uint64_t nonce_hi, uint32_t domain)
{
    uint32_t nonce[3];
    uint32_t counter = 0;
    uint64_t pos = 0;
    uint8_t stream[64];
    nonce[0] = ((uint32_t)(nonce_lo & 0xffffffffULL)) ^ domain;
    nonce[1] = (uint32_t)((nonce_lo >> 32) & 0xffffffffULL);
    nonce[2] = (uint32_t)(nonce_hi & 0xffffffffULL);
    while (pos < len) {
        uint64_t n = (len - pos < 64ULL) ? (len - pos) : 64ULL;
        uint64_t j;
        qseal_chacha_block(stream, key, counter, nonce);
        for (j = 0; j < n; j++) {
            dst[pos + j] ^= stream[j];
        }
        for (j = 0; j < 64u; j++) {
            stream[j] = 0;
        }
        pos += n;
        counter++;
    }
}

typedef struct {
    uint64_t v0, v1, v2, v3;
    uint64_t b;
    uint64_t total;
    uint32_t n;
} qseal_sip_t;

#define QSEAL_SIPROUND(s) do {          \
    (s)->v0 += (s)->v1; (s)->v1 = qseal_rotl64((s)->v1, 13); (s)->v1 ^= (s)->v0; \
    (s)->v0 = qseal_rotl64((s)->v0, 32); \
    (s)->v2 += (s)->v3; (s)->v3 = qseal_rotl64((s)->v3, 16); (s)->v3 ^= (s)->v2; \
    (s)->v0 += (s)->v3; (s)->v3 = qseal_rotl64((s)->v3, 21); (s)->v3 ^= (s)->v0; \
    (s)->v2 += (s)->v1; (s)->v1 = qseal_rotl64((s)->v1, 17); (s)->v1 ^= (s)->v2; \
    (s)->v2 = qseal_rotl64((s)->v2, 32); \
} while (0)

static uint64_t qseal_rotl64(uint64_t x, unsigned n)
{
    return (x << n) | (x >> (64u - n));
}

static void qseal_sip_init(qseal_sip_t *s, const uint8_t key[32])
{
    uint64_t k0 = qseal_ld64(key);
    uint64_t k1 = qseal_ld64(key + 8);
    s->v0 = 0x736f6d6570736575ULL ^ k0;
    s->v1 = 0x646f72616e646f6dULL ^ k1;
    s->v2 = 0x6c7967656e657261ULL ^ k0;
    s->v3 = 0x7465646279746573ULL ^ k1;
    s->b = 0;
    s->total = 0;
    s->n = 0;
}

static void qseal_sip_update(qseal_sip_t *s, const uint8_t *data, uint64_t len)
{
    uint64_t i;
    for (i = 0; i < len; i++) {
        s->b |= (uint64_t)data[i] << (8u * s->n);
        s->n++;
        s->total++;
        if (s->n == 8u) {
            s->v3 ^= s->b;
            QSEAL_SIPROUND(s);
            QSEAL_SIPROUND(s);
            s->v0 ^= s->b;
            s->b = 0;
            s->n = 0;
        }
    }
}

static uint64_t qseal_sip_final(qseal_sip_t *s)
{
    s->b |= (s->total & 0xffULL) << 56;
    s->v3 ^= s->b;
    QSEAL_SIPROUND(s);
    QSEAL_SIPROUND(s);
    s->v0 ^= s->b;
    s->v2 ^= 0xffULL;
    QSEAL_SIPROUND(s);
    QSEAL_SIPROUND(s);
    QSEAL_SIPROUND(s);
    QSEAL_SIPROUND(s);
    return s->v0 ^ s->v1 ^ s->v2 ^ s->v3;
}

static void qseal_wipe(void *ptr, uint64_t n)
{
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    while (n--) {
        *p++ = 0;
    }
}

static int qseal_ensure_unsealed(void)
{
    uint64_t st = qseal_cfg.state;
    if (st == QSEAL_STATE_OK) {
        return 1;
    }
    if (st != QSEAL_STATE_LOCKED || qseal_cfg.magic != QSEAL_MAGIC) {
        return 0;
    }

    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    uint64_t span0_off = qseal_cfg.span0_off;
    uint64_t span0_len = qseal_cfg.span0_len;
    uint64_t span1_off = qseal_cfg.span1_off;
    uint64_t span1_len = qseal_cfg.span1_len;
    uint64_t span2_off = qseal_cfg.span2_off;
    uint64_t span2_len = qseal_cfg.span2_len;
    uint64_t code_rx_size = qseal_cfg.code_rx_size;
    uint64_t mprotect_len = qseal_cfg.mprotect_len;
    uint64_t expected_tag = qseal_cfg.tag;
    uint64_t nonce_lo = qseal_cfg.nonce_lo;
    uint64_t nonce_hi = qseal_cfg.nonce_hi;

    uint64_t vals[16];
    vals[0] = span0_off; vals[1] = span0_len;
    vals[2] = span1_off; vals[3] = span1_len;
    vals[4] = span2_off; vals[5] = span2_len;
    vals[6] = nonce_lo; vals[7] = nonce_hi;
    vals[8] = qseal_cfg.fn_create; vals[9] = qseal_cfg.fn_start;
    vals[10] = qseal_cfg.fn_pause; vals[11] = qseal_cfg.fn_resume;
    vals[12] = qseal_cfg.fn_stop; vals[13] = qseal_cfg.fn_destroy;
    vals[14] = qseal_cfg.fn_on_input; vals[15] = qseal_cfg.fn_on_tick;

    uint8_t hdr[128];
    for (unsigned i = 0; i < 16u; i++) {
        uint64_t v = vals[i];
        for (unsigned b = 0; b < 8u; b++) {
            hdr[i * 8u + b] = (uint8_t)((v >> (8u * b)) & 0xffULL);
        }
    }

    uint8_t key[32];
    for (unsigned i = 0; i < 32u; i++) {
        key[i] = (uint8_t)(qseal_cfg.share_a[i] ^ qseal_cfg.share_b[i]);
    }

    qseal_sip_t sip;
    qseal_sip_init(&sip, key);
    qseal_sip_update(&sip, hdr, 128);
    qseal_sip_update(&sip, (const uint8_t *)(base + span0_off), span0_len);
    qseal_sip_update(&sip, (const uint8_t *)(base + span1_off), span1_len);
    qseal_sip_update(&sip, (const uint8_t *)(base + span2_off), span2_len);
    uint64_t got_tag = qseal_sip_final(&sip);
    qseal_wipe(hdr, sizeof(hdr));
    qseal_wipe(vals, sizeof(vals));

    if (got_tag != expected_tag) {
        qseal_wipe(key, sizeof(key));
        qseal_cfg.state = QSEAL_STATE_FAILED;
        return 0;
    }

    /* RWX over all code pages so ciphertext can be decrypted in place and the
     * plaintext tail code containing this stub stays executable. */
    if (!qseal_protect_pages(base, mprotect_len, 7)) {
        qseal_wipe(key, sizeof(key));
        qseal_cfg.state = QSEAL_STATE_FAILED;
        return 0;
    }

    qseal_xor_span((uint8_t *)(base + span0_off), span0_len, key,
                   nonce_lo, nonce_hi, 1u);
    if (span1_len > 0) {
        qseal_xor_span((uint8_t *)(base + span1_off), span1_len, key,
                       nonce_lo, nonce_hi, 2u);
    }
    if (span2_len > 0) {
        qseal_xor_span((uint8_t *)(base + span2_off), span2_len, key,
                       nonce_lo, nonce_hi, 3u);
    }
    qseal_wipe(key, sizeof(key));

    /* Restore RX on full code pages (also flushes caches on kernel-qeaf);
     * pages past code_rx_size hold stub tail code and stay RWX. */
    if (code_rx_size > 0) {
        (void)qseal_protect_pages(base, code_rx_size, 5);
    }
    qseal_icache_sync();
    qseal_cfg.state = QSEAL_STATE_OK;
    return 1;
}

void *qseal_wrap_create(const void *api)
{
    if (!qseal_ensure_unsealed()) {
        return (void *)0;
    }
    uint64_t off = qseal_cfg.fn_create;
    if (off == QSEAL_ABSENT) {
        return (void *)0;
    }
    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    void *(*fn)(const void *) = (void *(*)(const void *))(base + off);
    return fn(api);
}

static int qseal_wrap_life(void *handle, uint64_t off)
{
    if (!qseal_ensure_unsealed()) {
        return -1;
    }
    if (off == QSEAL_ABSENT) {
        return 0;
    }
    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    int (*fn)(void *) = (int (*)(void *))(base + off);
    return fn(handle);
}

int qseal_wrap_start(void *handle)
{
    return qseal_wrap_life(handle, qseal_cfg.fn_start);
}

int qseal_wrap_pause(void *handle)
{
    return qseal_wrap_life(handle, qseal_cfg.fn_pause);
}

int qseal_wrap_resume(void *handle)
{
    return qseal_wrap_life(handle, qseal_cfg.fn_resume);
}

int qseal_wrap_stop(void *handle)
{
    return qseal_wrap_life(handle, qseal_cfg.fn_stop);
}

void qseal_wrap_destroy(void *handle)
{
    uint64_t off = qseal_cfg.fn_destroy;
    if (off == QSEAL_ABSENT || !qseal_ensure_unsealed()) {
        return;
    }
    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    void (*fn)(void *) = (void (*)(void *))(base + off);
    fn(handle);
}

void qseal_wrap_on_input(void *handle, const void *event)
{
    uint64_t off = qseal_cfg.fn_on_input;
    if (off == QSEAL_ABSENT || !qseal_ensure_unsealed()) {
        return;
    }
    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    void (*fn)(void *, const void *) = (void (*)(void *, const void *))(base + off);
    fn(handle, event);
}

int qseal_wrap_on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    uint64_t off = qseal_cfg.fn_on_tick;
    if (!qseal_ensure_unsealed()) {
        return -1;
    }
    if (off == QSEAL_ABSENT) {
        return 0;
    }
    uintptr_t base = (uintptr_t)&qseal_wrap_create - (uintptr_t)qseal_cfg.self_off;
    int (*fn)(void *, uint64_t, uint32_t) = (int (*)(void *, uint64_t, uint32_t))(base + off);
    return fn(handle, now_ms, dt_ms);
}
