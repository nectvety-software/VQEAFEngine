/* iqsim.c - deterministic 10-bit I/Q snapshot simulator.
 *
 * The ported front end asks for a snapshot of 16380 samples at the current
 * tuning and span, exactly as it did on the Lilka. Here the snapshot is
 * synthesised from a fixed table of emitters (Wi-Fi channels 1..13, BLE
 * advertising channels 37/38/39, Zigbee 15/20/25, satellite/ham pockets,
 * DECT, LTE/5G towers and uplink bursts, a microwave oven) plus complex
 * Gaussian-ish noise. Every emitter produces one or more complex tones at its
 * RF frequency; the tone's RF offset maps to a digital frequency across the
 * selected span, is rounded to 10 bits per component and packed in the
 * upstream bit layout (I[0:9], -Q[10:19], gain index[20:27]). The DSP in
 * main.c then does the rest (DC removal, Hann, Welch FFT-1024, dBFS).
 *
 * Signal levels are calibrated so that at gain 60 the noise floor sits near
 * -62 dBFS per bin and a strong 2.4 GHz Wi-Fi channel peaks near -22 dBFS,
 * about 40 dB above the floor. Gain codes 10..80 act before the 10-bit ADC
 * at 0.5 dB per code (-25..+10 dB around the gain-60 reference) so even the
 * lowest step stays above the quantisation floor; AGC wanders its gain index
 * between 49 and 79 every snapshot, reproducing the streaky waterfall the
 * upstream README warns about.
 */
#include "iqsim.h"
#include "mathx.h"

typedef struct {
    uint16_t mhz;     /* centre frequency */
    uint8_t width;    /* MHz across */
    uint8_t tones;    /* subcarriers spread across width */
    int8_t level_db;  /* per-tone level at gain 60, dBFS */
    uint8_t period;   /* 0 = continuous, else burst period in snapshots */
    uint8_t on;       /* active snapshots per period */
    uint8_t chance;   /* continuous: 0..255 chance of a boost per snapshot */
    int8_t boost_db;  /* dB added while boosted */
} emitter_t;

static const emitter_t EMITTERS[] = {
    /* 2.4 GHz Wi-Fi, 20 MHz channels; 1/6/11 carry the strongest traffic. */
    {2412, 20, 4, -31, 0, 0, 56, 8},
    {2417, 20, 4, -42, 0, 0, 20, 5},
    {2422, 20, 4, -41, 0, 0, 24, 5},
    {2427, 20, 4, -42, 0, 0, 20, 5},
    {2432, 20, 4, -41, 0, 0, 24, 5},
    {2437, 20, 4, -30, 0, 0, 60, 8},
    {2442, 20, 4, -42, 0, 0, 20, 5},
    {2447, 20, 4, -42, 0, 0, 20, 5},
    {2452, 20, 4, -41, 0, 0, 24, 5},
    {2457, 20, 4, -42, 0, 0, 20, 5},
    {2462, 20, 4, -31, 0, 0, 56, 8},
    {2467, 20, 4, -43, 0, 0, 18, 5},
    {2472, 20, 4, -44, 0, 0, 16, 5},
    /* BLE advertising channels 37/38/39: short blinks (about every 0.65 s). */
    {2402, 2, 1, -45, 18, 2, 0, 0},
    {2426, 2, 1, -45, 20, 2, 0, 0},
    {2480, 2, 1, -45, 22, 2, 0, 0},
    /* Zigbee channels 15/20/25. */
    {2425, 5, 3, -50, 0, 0, 96, 8},
    {2450, 5, 3, -50, 0, 0, 96, 8},
    {2475, 5, 3, -50, 0, 0, 96, 8},
    /* A microwave oven on the ISM band: wide, on for 60 % of a 1.6 s cycle. */
    {2450, 28, 9, -55, 45, 27, 0, 0},
    /* Satellite and ham pockets. */
    {2332, 12, 5, -43, 0, 0, 10, 3}, /* SiriusXM */
    {2492, 2, 1, -46, 40, 4, 0, 0},  /* Globalstar downlink */
    {2405, 3, 1, -54, 0, 0, 40, 4},  /* QO-100 uplink, weak */
    /* Cordless telephony. */
    {1890, 18, 5, -47, 0, 0, 64, 8}, /* DECT EU */
    {1925, 10, 4, -48, 0, 0, 80, 9}, /* DECT 6.0 US */
    /* Cellular: tower downlinks are always on. */
    {1843, 20, 6, -33, 0, 0, 24, 3}, /* LTE B3 DL */
    {1960, 20, 6, -33, 0, 0, 24, 3}, /* PCS 1900 DL */
    {2140, 20, 6, -32, 0, 0, 24, 3}, /* LTE B1 DL */
    {2160, 20, 6, -34, 0, 0, 24, 3}, /* AWS B4/B66 DL */
    {2350, 20, 6, -35, 0, 0, 26, 4}, /* LTE B40 TDD */
    {2600, 20, 6, -32, 0, 0, 24, 3}, /* 5G n41 TDD */
    {2655, 20, 6, -32, 0, 0, 24, 3}, /* LTE B7 DL */
    /* Cellular: phone uplinks, bursty and strongest while a phone transmits. */
    {1880, 16, 5, -57, 0, 0, 28, 14}, /* PCS 1900 UL */
    {1950, 18, 5, -59, 0, 0, 26, 14}, /* LTE B1 UL */
    {2535, 20, 6, -57, 0, 0, 26, 14}, /* LTE B7 UL */
};
#define EMITTER_COUNT ((int)(sizeof(EMITTERS) / sizeof(EMITTERS[0])))

#define MAX_TONES 160
#define NOISE_SIGMA 8.0f /* LSB per component at gain 60 -> ~-62 dBFS floor */
#define GAIN_DB_PER_CODE 0.5f /* 10..80 maps to -25..+10 dB around gain 60 */

typedef struct {
    float a, c, s, cw, sw;
} tone_t;

static unsigned g_tuned_mhz = 2442u;
static bool g_manual = true;
static unsigned g_gain_code = 60u;
static unsigned g_tick = 0u;
static uint32_t g_samples[SDR_MAX_SAMPLES];
static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint32_t rng_next(void)
{
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return (uint32_t)((g_rng * 2685821657736338717ull) >> 32);
}

static float rng_unit(void)
{
    return (float)(rng_next() >> 8) * (1.0f / 16777216.0f);
}

static float rng_sym(void)
{
    return rng_unit() * 2.0f - 1.0f;
}

static int span_for_rate(unsigned rate_code)
{
    switch(rate_code) {
    case SDR_RATE_80M: return 80;
    case SDR_RATE_40M: return 40;
    case SDR_RATE_16M: return 16;
    default: return 0;
    }
}

bool sdr_tune(unsigned mhz)
{
    if(mhz < SDR_TUNE_MIN_MHZ || mhz > SDR_TUNE_MAX_MHZ) return false;
    g_tuned_mhz = mhz;
    return true;
}

unsigned sdr_frequency(void)
{
    return g_tuned_mhz;
}

bool sdr_gain_set(bool manual, unsigned code)
{
    if(manual && (code < 10u || code > 80u)) return false;
    g_manual = manual;
    if(manual) g_gain_code = code;
    return true;
}

unsigned sdr_gain_min(void)
{
    return 10u;
}

unsigned sdr_gain_max(void)
{
    return 80u;
}

bool sdr_is_manual(void)
{
    return g_manual;
}

unsigned sdr_gain_code(void)
{
    return g_gain_code;
}

void sdr_bandwidth(int code)
{
    (void)code; /* the simulated receiver has a single, wide filter */
}

unsigned sdr_snapshots(void)
{
    return g_tick;
}

sdr_status_t sdr_capture(unsigned n, unsigned rate_code, const uint32_t **samples,
                         uint32_t *elapsed_us)
{
    tone_t tones[MAX_TONES];
    int ntones = 0;
    int span;
    unsigned gain_idx;
    float gain_db;
    float tuned;
    float half;
    float amp_k;
    float noise_sigma;
    float gain_scale;

    if(samples == NULL || n == 0u || n > SDR_MAX_SAMPLES) return SDR_ERR_ARGS;
    span = span_for_rate(rate_code);
    if(span <= 0) return SDR_ERR_ARGS;
    if(g_manual && (g_gain_code < sdr_gain_min() || g_gain_code > sdr_gain_max()))
        return SDR_ERR_GAIN;
    if(n < 1024u) return SDR_ERR_ARGS;

    if(g_manual) {
        gain_idx = g_gain_code;
        gain_db = ((float)g_gain_code - 60.0f) * GAIN_DB_PER_CODE;
    } else {
        gain_idx = 49u + (rng_next() % 31u);
        gain_db = ((float)gain_idx - 60.0f) * GAIN_DB_PER_CODE;
    }
    gain_scale = mx_pow10f(gain_db * 0.05f);
    noise_sigma = NOISE_SIGMA * gain_scale;
    /* The Welch sum over segs windows is divided by segs too, so one complex
     * tone of amplitude a lands at a^2 / 512^2: a = 512 * 10^(dB/20). */
    amp_k = 512.0f;

    tuned = (float)g_tuned_mhz;
    half = (float)span * 0.5f;
    for(int ei = 0; ei < EMITTER_COUNT; ei++) {
        const emitter_t *e = &EMITTERS[ei];
        float lo = (float)e->mhz - (float)e->width * 0.5f;
        float hi = (float)e->mhz + (float)e->width * 0.5f;
        int boost = 0;
        float fade;
        if(hi < tuned - half || lo > tuned + half) continue;
        if(e->period != 0u) {
            if(((g_tick + (unsigned)ei * 13u) % (unsigned)e->period) >= (unsigned)e->on)
                continue;
        } else if(e->chance != 0u) {
            if((rng_next() & 255u) < (unsigned)e->chance) boost = (int)e->boost_db;
        }
        fade = rng_sym() * 1.2f;
        for(int t = 0; t < (int)e->tones; t++) {
            float offset = 0.0f;
            float f, db, a, phase;
            double w;
            float sw, cw;
            tone_t *tn;
            if(e->tones > 1) {
                offset = -(float)e->width * 0.5f +
                         ((float)e->width / (float)e->tones) * ((float)t + 0.5f);
            }
            f = (float)e->mhz + offset;
            if(f < tuned - half || f > tuned + half) continue;
            if(ntones >= MAX_TONES) break;
            db = (float)e->level_db + (float)boost + fade + rng_sym() * 0.8f + gain_db;
            a = amp_k * mx_pow10f(db * 0.05f);
            phase = rng_unit() * 6.2831853071795864769f;
            w = 6.2831853071795864769 * ((double)f - (double)tuned) / (double)span;
            mx_sincos(w, &sw, &cw);
            tn = &tones[ntones++];
            tn->a = a;
            mx_sincos((double)phase, &tn->s, &tn->c);
            tn->cw = cw;
            tn->sw = sw;
        }
    }

    for(unsigned k = 0; k < n; k++) {
        float sr = 0.0f, si = 0.0f;
        float ni, nq;
        int iv, qv;
        uint32_t sI, sQ;
        for(int t = 0; t < ntones; t++) {
            tone_t *tn = &tones[t];
            float nc, ns;
            sr += tn->a * tn->c;
            si += tn->a * tn->s;
            nc = tn->c * tn->cw - tn->s * tn->sw;
            ns = tn->s * tn->cw + tn->c * tn->sw;
            tn->c = nc;
            tn->s = ns;
        }
        /* Sum of two uniform variables: triangular, unit std after 1.2247. */
        ni = (rng_sym() + rng_sym()) * noise_sigma * 1.2247449f;
        nq = (rng_sym() + rng_sym()) * noise_sigma * 1.2247449f;
        iv = mx_roundf(sr + ni);
        qv = mx_roundf(si + nq);
        if(iv > 511) iv = 511;
        else if(iv < -512) iv = -512;
        if(qv > 511) qv = 511;
        else if(qv < -512) qv = -512;
        sI = (uint32_t)iv & 0x3ffu;
        sQ = (uint32_t)(-qv) & 0x3ffu; /* the dump stores -Q */
        g_samples[k] = sI | (sQ << 10) | ((gain_idx & 0x7fu) << 20);
    }

    *samples = g_samples;
    if(elapsed_us != NULL) *elapsed_us = 1900u + (rng_next() % 700u);
    g_tick++;
    return SDR_OK;
}
