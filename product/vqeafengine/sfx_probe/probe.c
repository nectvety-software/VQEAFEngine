/* Host probe for qeaf_sfx.h: oscillators, seeded noise, envelope, presets,
 * filtering, DC blocking, determinism and WAV output. ALL PASS only if
 * CHECKs held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_sfx.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static int16_t pcm[QEAF_SFX_RATE];
static int16_t pcm2[QEAF_SFX_RATE];
static int32_t mix[QEAF_SFX_RATE];
static uint8_t wav[QEAF_SFX_RATE * 2 + 64];

static int32_t peak_of(const int16_t *data, int32_t count)
{
    int32_t peak = 0;
    for(int32_t i = 0; i < count; i++) {
        int32_t value = data[i] < 0 ? -data[i] : data[i];
        if(value > peak) peak = value;
    }
    return peak;
}

static int32_t nonzero_of(const int16_t *data, int32_t count)
{
    int32_t n = 0;
    for(int32_t i = 0; i < count; i++) if(data[i] != 0) n++;
    return n;
}

int main(void)
{
    setbuf(stdout, NULL);
    uint32_t a = 0x12345678u;
    uint32_t b = 0x12345678u;
    int same = 1, diff = 0;
    int32_t first = qeaf_sfx_noise(&a);
    a = 0x12345678u;
    for(int i = 0; i < 8; i++) {
        if(qeaf_sfx_noise(&a) != qeaf_sfx_noise(&b)) same = 0;
    }
    uint32_t c = 0x87654321u;
    for(int i = 0; i < 8; i++) if(qeaf_sfx_noise(&a) != qeaf_sfx_noise(&c)) diff = 1;
    printf("noise same=%d diff=%d first=%d\n", same, diff, (int)first);
    CHECK(same == 1);
    CHECK(diff == 1);

    printf("square %d %d %d %d %d\n", (int)qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 0, &a),
           (int)qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 16384, &a),
           (int)qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 32768, &a),
           (int)qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 49152, &a),
           (int)qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 65535, &a));
    CHECK(qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 0, &a) == 65536);
    CHECK(qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 32768, &a) == -65536);
    printf("sine %d %d %d %d\n", (int)qeaf_sfx_sine(0), (int)qeaf_sfx_sine(16384),
           (int)qeaf_sfx_sine(32768), (int)qeaf_sfx_sine(49152));
    CHECK(qeaf_sfx_sine(0) == 0);
    CHECK(qeaf_sfx_sine(16384) == 65536);
    CHECK(qeaf_sfx_sine(32768) == 0);
    CHECK(qeaf_sfx_sine(49152) == -65536);

    qeaf_sfx_spec_t click = qeaf_sfx_click();
    int32_t count = qeaf_sfx_render(&click, pcm, QEAF_SFX_RATE, mix);
    int32_t peak = peak_of(pcm, count);
    int32_t peak_index = 0;
    for(int32_t i = 0; i < count; i++)
        if ((pcm[i] < 0 ? -pcm[i] : pcm[i]) == peak) { peak_index = i; break; }
    printf("click samples=%d peak=%d at=%d first=%d last=%d\n", (int)count,
           (int)peak, (int)peak_index, (int)pcm[0], (int)pcm[count - 1]);
    CHECK(count == QEAF_SFX_RATE * 30 / 1000);
    CHECK(peak > 10000);
    CHECK(peak_index > 0);
    CHECK((pcm[count - 1] < 0 ? -pcm[count - 1] : pcm[count - 1]) < peak / 2);

    for(int32_t preset = 0; preset < QEAF_SFX_PRESET_COUNT; preset++) {
        qeaf_sfx_spec_t spec = qeaf_sfx_preset(preset);
        int32_t n = qeaf_sfx_render(&spec, pcm, QEAF_SFX_RATE, mix);
        int32_t p = peak_of(pcm, n);
        printf("preset %d %s samples=%d peak=%d nonzero=%d\n", (int)preset,
               qeaf_sfx_preset_name(preset), (int)n, (int)p,
               (int)nonzero_of(pcm, n));
        CHECK(n > 0);
        CHECK(p > 0 && p <= 32767);
        CHECK(nonzero_of(pcm, n) > n / 4);
        if(spec.normalize) {
            int32_t want = spec.peak;
            CHECK(p <= want + 1);
            CHECK(p >= want - want / 20);
        }
    }

    qeaf_sfx_spec_t coin = qeaf_sfx_coin();
    int32_t n1 = qeaf_sfx_render(&coin, pcm, QEAF_SFX_RATE, mix);
    int32_t n2 = qeaf_sfx_render(&coin, pcm2, QEAF_SFX_RATE, mix);
    printf("coin repeat=%d\n", n1 == n2 && memcmp(pcm, pcm2, (size_t)n1 * 2) == 0);
    CHECK(n1 == n2);
    CHECK(memcmp(pcm, pcm2, (size_t)n1 * 2) == 0);

    int64_t sum = 0;
    for(int32_t i = 0; i < n1; i++) sum += pcm[i];
    int32_t mean = (int32_t)(sum / n1);
    printf("coin mean=%d\n", (int)mean);
    CHECK((mean < 0 ? -mean : mean) < 1000);

    qeaf_sfx_spec_t raw = qeaf_sfx_explosion();
    raw.layers[0].filter = QEAF_SFX_FILTER_NONE;
    int32_t raw_n = qeaf_sfx_render(&raw, pcm2, QEAF_SFX_RATE, mix);
    qeaf_sfx_spec_t filtered = qeaf_sfx_explosion();
    int32_t filtered_n = qeaf_sfx_render(&filtered, pcm, QEAF_SFX_RATE, mix);
    int64_t rough_raw = 0, rough_filtered = 0;
    for(int32_t i = 1; i < raw_n && i < filtered_n; i++) {
        int32_t d0 = (int32_t)pcm2[i] - pcm2[i - 1];
        int32_t d1 = (int32_t)pcm[i] - pcm[i - 1];
        rough_raw += d0 < 0 ? -d0 : d0;
        rough_filtered += d1 < 0 ? -d1 : d1;
    }
    printf("rough filtered=%d raw=%d\n", (int)rough_filtered, (int)rough_raw);
    CHECK(rough_filtered < rough_raw);

    int32_t wav_bytes = qeaf_sfx_wav(pcm, filtered_n, wav, (int32_t)sizeof(wav));
    int32_t rate = (int32_t)wav[24] | ((int32_t)wav[25] << 8) |
                   ((int32_t)wav[26] << 16) | ((int32_t)wav[27] << 24);
    int32_t data = (int32_t)wav[40] | ((int32_t)wav[41] << 8) |
                   ((int32_t)wav[42] << 16) | ((int32_t)wav[43] << 24);
    int32_t small = qeaf_sfx_wav(pcm, filtered_n, wav, 16);
    printf("wav bytes=%d riff=%d rate=%d data=%d small=%d\n", (int)wav_bytes,
           memcmp(wav, "RIFF", 4) == 0, (int)rate, (int)data, (int)small);
    CHECK(wav_bytes == 44 + filtered_n * 2);
    CHECK(memcmp(wav, "RIFF", 4) == 0);
    CHECK(memcmp(wav + 8, "WAVE", 4) == 0);
    CHECK(rate == QEAF_SFX_RATE);
    CHECK(data == filtered_n * 2);
    CHECK(small == -1);

    printf("preset names %s/%s/%s\n", qeaf_sfx_preset_name(0),
           qeaf_sfx_preset_name(3), qeaf_sfx_preset_name(7));
    CHECK(strcmp(qeaf_sfx_preset_name(0), "click") == 0);
    CHECK(strcmp(qeaf_sfx_preset_name(7), "chime") == 0);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
