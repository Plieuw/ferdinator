/* Ferdinator — fixed-point table addressing with the Cortex-M4 saturation
 * instruction (C and C++).
 *
 * A table position x in [0, N] (N = 256) becomes a Q16 fixed-point address,
 * clamped by one USAT instead of two float compares (VCMP + VMRS + IT each).
 * Index = q >> 16, fraction = q & 0xFFFF. On a PC the same clamp in C. */
#pragma once
#include <stdint.h>
#if defined(__ARM_FEATURE_SAT) && defined(__arm__)
#include <arm_acle.h>
#endif

/* x * 65536 saturated to [0, 2^24 - 1] (a 256-entry table + 1 guard) */
static inline int32_t fd_q16_256(float x)
{
#if defined(__ARM_FEATURE_SAT) && defined(__arm__)
    /* VCVT.S32.F32 saturates out-of-range values in hardware, USAT does the rest */
    return __usat((int32_t)(x * 65536.0f), 24);
#else
    x = x < 0.0f ? 0.0f : (x > 255.99998f ? 255.99998f : x);
    return (int32_t)(x * 65536.0f);
#endif
}

/* linear interpolation in a 257-entry table at Q16 address q */
static inline float fd_lerp256(const float *t, int32_t q)
{
    const int32_t k = q >> 16;
    const float f = (float)(q & 0xFFFF) * (1.0f / 65536.0f);
    return t[k] + f * (t[k + 1] - t[k]);
}
