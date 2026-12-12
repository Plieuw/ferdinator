// Ferdinator — small DSP building blocks.
// Freestanding C++: no heap, no exceptions, no libc calls in the audio path
// except sqrtf/expf-free math. Everything here runs per sample on a
// Cortex-M4F (single-precision FPU), so keep it float and branch-light.
#pragma once

#include <stdint.h>

#include "fd_fixed.h"

namespace fd
{

constexpr float kSampleRate = 44117.64706f; // MK66 codec rate (48 MHz / 1088)
constexpr float kInvSampleRate = 1.0f / kSampleRate;
constexpr int kBlockSize = 128;              // AUDIO_BLOCK_SAMPLES
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf(float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

inline float absf(float x)
{
    return x < 0.0f ? -x : x;
}

// Sine of a normalised phase (0..1 = one cycle). 1024-point table in RAM,
// linear interpolation.
constexpr int kSinTableSize = 1024;
extern float gSin[kSinTableSize + 1];
inline float sinPhase(float phase)
{
    phase -= (float)(int)phase;
    if (phase < 0.0f)
        phase += 1.0f;
    const float pos = phase * (float)kSinTableSize;
    int idx = (int)pos;
    if (idx >= kSinTableSize)
        idx = kSinTableSize - 1;
    const float frac = pos - (float)idx;
    return gSin[idx] + (gSin[idx + 1] - gSin[idx]) * frac;
}

// Sine for a phase in [0, 31): DDS-style, the phase as Q26 fixed point, the
// table address is the top bits masked to the table size (wrap for free).
inline float sinPos(float phase)
{
    const uint32_t q = (uint32_t)(int32_t)(phase * 67108864.0f); // 2^26 = 1024 * 65536
    const uint32_t k = (q >> 16) & (kSinTableSize - 1);
    const float f = (float)(q & 0xFFFFu) * (1.0f / 65536.0f);
    return gSin[k] + f * (gSin[k + 1] - gSin[k]);
}

// Shared saturator table ("one saturator ROM" for the whole chip): the
// rational tanh u(27+u^2)/(27+9u^2) over u in [-3, 3]. Used by softClip() and
// the bass drum's IC11a (fd_chips.c). Filled at start-up.
constexpr int kSatN = 256;
extern "C" float fd_sat_lut[kSatN + 2];
inline float satLookup(float u) // u clamped to [-3, 3] -> [-1, 1]
{
    return fd_lerp256(fd_sat_lut, fd_q16_256((u + 3.0f) * (kSatN / 6.0f)));
}

// 2^x for x in roughly [-16, 16]; used to turn musical amounts into rates.
float exp2Approx(float x);

// Per-sample multiplier that makes an exponential decay fall by 60 dB in `seconds`.
inline float decayCoef(float seconds)
{
    // 0.001 = -60 dB. coef = 0.001^(1/(seconds*sr)) = 2^(log2(0.001)/(seconds*sr))
    if (seconds < 0.0005f)
        seconds = 0.0005f;
    return exp2Approx(-9.96578428f / (seconds * kSampleRate));
}

// "Log converter" table addressing for static curves that span a large
// range (diode currents, high-gain clippers): the float bit pattern of
// 1 + |x|/x0 is a piecewise-linear log2 of it (exponent + mantissa bits), so
// the address is one integer subtract and shift, linear near zero and
// logarithmic above x0. 16 steps per octave over 18 octaves; a table holds
// the positive half, then the negative half (kLogN + 1 entries each).
constexpr int kLogStepBits = 4;
constexpr int kLogShift = 23 - kLogStepBits;
constexpr int kLogN = 18 << kLogStepBits; // 288 intervals per half
constexpr int32_t kLogMax = (kLogN << kLogShift) - 1;
constexpr int kLogTableSize = 2 * (kLogN + 1);

inline float logTableLookup(const float* tab, float x, float invX0)
{
    const float* t = x < 0.0f ? tab + (kLogN + 1) : tab;
    union
    {
        float f;
        int32_t i;
    } u = { (x < 0.0f ? -x : x) * invX0 + 1.0f };
    int32_t d = u.i - 0x3F800000;
    d = d > kLogMax ? kLogMax : d;
    const int n = d >> kLogShift;
    const float fr = (float)(d & ((1 << kLogShift) - 1)) * (1.0f / (float)(1 << kLogShift));
    return t[n] + (t[n + 1] - t[n]) * fr;
}

// |x| at table entry n (for building tables)
inline float logTableX(int n, float x0)
{
    union
    {
        int32_t i;
        float f;
    } u = { 0x3F800000 + (n << kLogShift) };
    return (u.f - 1.0f) * x0;
}

// Smooth saturator: x*(27+x^2)/(27+9x^2), ~tanh for |x|<3, clamped beyond.
// (table form: no 14-cycle VDIV per sample)
inline float softClip(float x)
{
    return satLookup(x);
}

// xorshift32 white noise in [-1, 1).
struct Noise
{
    uint32_t state = 0x9E3779B9u;
    inline float next()
    {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return (int32_t)x * (1.0f / 2147483648.0f);
    }
    inline uint32_t nextU32()
    {
        next();
        return state;
    }
};

// Chamberlin-style state-variable filter (Simper/Cytomic trapezoidal form: stable at all cutoffs).
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float g = 0.1f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

    // cutoff in Hz, q >= 0.5
    void set(float cutoff, float q);
    inline void reset() { ic1 = ic2 = 0.0f; }

    inline void process(float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }
};

// One-pole low-pass / high-pass.
struct OnePole
{
    float z = 0.0f, a = 0.5f;
    void setCutoff(float hz);
    inline float lp(float x)
    {
        z += a * (x - z);
        return z;
    }
    inline float hp(float x) { return x - lp(x); }
};

// Linear parameter smoother (avoids zipper noise on matrix changes).
struct Smooth
{
    float value = 0.0f;
    float target = 0.0f;
    inline float next(float rate = 0.002f)
    {
        value += (target - value) * rate;
        return value;
    }
};

} // namespace fd
