// Ferdinator — small DSP building blocks.
// Freestanding C++: no heap, no exceptions, no libc calls in the audio path
// except sqrtf/expf-free math. Everything here runs per sample on a
// Cortex-M4F (single-precision FPU), so keep it float and branch-light.
#pragma once

#include <stdint.h>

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

// Sine of a normalised phase (0..1 = one cycle). 1024-point table, linear interpolation.
float sinPhase(float phase);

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

// Smooth saturator: x*(27+x^2)/(27+9x^2), ~tanh for |x|<3, clamped beyond.
inline float softClip(float x)
{
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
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
