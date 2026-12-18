/* mathx.h - tiny freestanding math helpers for ESP-SDR.
 *
 * A QEAF native module has no libm (qenlink rejects undefined symbols), so
 * the handful of functions the ported DSP and the I/Q simulator need live
 * here: double-precision sin/cos reduced to [-pi/4, pi/4], log10, pow10,
 * sqrt, ceil and round. Accuracy is far beyond what a 65 dB spectrum plot
 * or a 10-bit sample needs.
 */
#ifndef ESP_SDR_MATHX_H
#define ESP_SDR_MATHX_H

float mx_log10f(float x);
float mx_pow10f(float x);
float mx_sqrtf(float x);
float mx_ceilf(float x);
int mx_roundf(float x);
/* sin/cos of x radians computed in double precision and returned as float. */
void mx_sincos(double x, float *s_out, float *c_out);

#endif /* ESP_SDR_MATHX_H */
