/* iqsim.h - receiver API of the upstream ESP-SDR front end, backed by a
 * deterministic 10-bit I/Q snapshot simulator.
 *
 * In dieron/esp-sdr-lilka these functions (sdr_rx.h) call ESPARGOS/esp-sdr on
 * the Lilka's ESP32-S3, which tunes the chip's own Wi-Fi radio and dumps raw
 * ADC samples through an undocumented path.  A VQEAF phone has no such radio
 * path, so this implementation synthesises snapshots in exactly the same wire
 * format (16380 x uint32: bits 0..9 = I, 10..19 = -Q, 20..27 = gain index) and
 * lets the ported front end run its real tuning / gain / FFT / waterfall code.
 */
#ifndef ESP_SDR_IQSIM_H
#define ESP_SDR_IQSIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SDR_MAX_SAMPLES 16380u
#define SDR_RATE_80M 0
#define SDR_RATE_40M 1
#define SDR_RATE_16M 6
#define SDR_TUNE_MIN_MHZ 1840u
#define SDR_TUNE_MAX_MHZ 2790u

typedef enum {
    SDR_OK = 0,
    SDR_ERR_ARGS = -1,
    SDR_ERR_GAIN = -2,
    SDR_ERR_TIMEOUT = -3
} sdr_status_t;

/* Tune the simulated receiver; false outside 1840..2790 MHz. */
bool sdr_tune(unsigned mhz);
unsigned sdr_frequency(void);

/* manual = true: fixed gain code (10..80); false: Wi-Fi-packet-style AGC
 * whose gain index wanders per snapshot like the real receiver. */
bool sdr_gain_set(bool manual, unsigned code);
unsigned sdr_gain_min(void);
unsigned sdr_gain_max(void);
bool sdr_is_manual(void);
unsigned sdr_gain_code(void);

/* Analog filter selector (0 = widest); kept for API parity. */
void sdr_bandwidth(int code);

/* One snapshot of @p n samples at the span selected by @p rate_code. */
sdr_status_t sdr_capture(unsigned n, unsigned rate_code, const uint32_t **samples,
                         uint32_t *elapsed_us);

/* Number of snapshots produced so far (simulation time base). */
unsigned sdr_snapshots(void);

#endif /* ESP_SDR_IQSIM_H */
