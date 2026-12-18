/* mathx.c - freestanding math helpers (see mathx.h). */
#include "mathx.h"

void mx_sincos(double x, float *s_out, float *c_out)
{
    /* Range reduction to r in [-pi/4, pi/4] with a two-part pi/2. */
    const double TWO_OVER_PI = 0.63661977236758134308;
    const double PI_OVER_2_HI = 1.57079632679489655800;
    const double PI_OVER_2_LO = 6.12323399573676603587e-17;
    double kd = x * TWO_OVER_PI;
    long long k = (long long)(kd >= 0.0 ? kd + 0.5 : kd - 0.5);
    double r = (x - (double)k * PI_OVER_2_HI) - (double)k * PI_OVER_2_LO;
    double r2 = r * r;
    double sp = r * (1.0 + r2 * (-1.0 / 6.0 + r2 * (1.0 / 120.0 + r2 * (-1.0 / 5040.0 +
                r2 * (1.0 / 362880.0 + r2 * (-1.0 / 39916800.0))))));
    double cp = 1.0 + r2 * (-0.5 + r2 * (1.0 / 24.0 + r2 * (-1.0 / 720.0 +
                r2 * (1.0 / 40320.0 + r2 * (-1.0 / 3628800.0)))));
    int q = (int)((unsigned long long)k & 3ull);
    float s, c;
    switch(q) {
    case 0: s = (float)sp; c = (float)cp; break;
    case 1: s = (float)cp; c = (float)-sp; break;
    case 2: s = (float)-sp; c = (float)-cp; break;
    default: s = (float)-cp; c = (float)sp; break;
    }
    *s_out = s;
    *c_out = c;
}

float mx_log10f(float x)
{
    union {
        float f;
        unsigned int u;
    } v;
    int e;
    double m, z, z2, ln;
    if(!(x > 0.0f)) return -1.0e9f;
    v.f = x;
    e = (int)((v.u >> 23) & 0xffu) - 127;
    v.u = (v.u & 0x007fffffu) | 0x3f800000u;
    m = (double)v.f; /* [1, 2) */
    z = (m - 1.0) / (m + 1.0);
    z2 = z * z;
    ln = 2.0 * z * (1.0 + z2 * (1.0 / 3.0 + z2 * (1.0 / 5.0 +
         z2 * (1.0 / 7.0 + z2 * (1.0 / 9.0 + z2 * (1.0 / 11.0))))));
    return (float)(ln * 0.43429448190325182765 + (double)e * 0.30102999566398119521);
}

float mx_pow10f(float x)
{
    const double LN2 = 0.69314718055994530942;
    double t = (double)x * 2.30258509299404568402;
    double kd = t / LN2;
    int k = (int)(kd >= 0.0 ? kd + 0.5 : kd - 0.5);
    double r = t - (double)k * LN2;
    double p = 1.0 + r * (1.0 + r * (0.5 + r * (1.0 / 6.0 + r * (1.0 / 24.0 +
               r * (1.0 / 120.0 + r * (1.0 / 720.0 + r * (1.0 / 5040.0)))))));
    union {
        unsigned long long u;
        double d;
    } sc;
    if(k > 1023) k = 1023;
    if(k < -1022) k = -1022;
    sc.u = (unsigned long long)(k + 1023) << 52;
    return (float)(p * sc.d);
}

float mx_sqrtf(float x)
{
    union {
        float f;
        unsigned int u;
    } v;
    float y;
    if(!(x > 0.0f)) return 0.0f;
    v.f = x;
    v.u = (v.u >> 1) + 0x1fc00000u;
    y = v.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}

float mx_ceilf(float x)
{
    int i = (int)x;
    if((float)i < x) i += 1;
    return (float)i;
}

int mx_roundf(float x)
{
    return (int)(x >= 0.0f ? x + 0.5f : x - 0.5f);
}
