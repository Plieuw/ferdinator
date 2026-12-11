#include "fd_mackie.h"

namespace fd
{

namespace
{
constexpr float R641 = 5110.0f;
constexpr float K_DIFF = 5110.0f / 10000.0f; // U11A R188/R204 over R187/R203
constexpr float VSAT = 14.3f;                // NJM2068 swing on +-16 V
constexpr float KNEE = 0.6f;
constexpr float K_LINE = 0.173f; // CAL (nanohardcore): line pad, TRIM down = -15 dB
constexpr float R565 = 30e3f;
constexpr float R605 = 50e3f;
constexpr float R570 = 2e3f;
constexpr float R555 = 36e3f;

inline float absf(float x)
{
    return x < 0.0f ? -x : x;
}

// soft-knee rail clip
inline float clipf(float x)
{
    const float a = absf(x);
    float y;
    if (a <= VSAT - KNEE)
        return x;
    if (a >= VSAT + KNEE)
        y = VSAT;
    else
    {
        const float t = a - (VSAT - KNEE);
        y = a - t * t * (1.0f / (4.0f * KNEE));
    }
    return x < 0.0f ? -y : y;
}

// its antiderivative, for ADAA-1
inline float clipF(float x)
{
    const float a = absf(x);
    const float lo = VSAT - KNEE, hi = VSAT + KNEE;
    if (a <= lo)
        return 0.5f * a * a;
    if (a < hi)
    {
        const float t = a - lo;
        return 0.5f * a * a - t * t * t * (1.0f / (12.0f * KNEE));
    }
    const float t = 2.0f * KNEE;
    return 0.5f * hi * hi - t * t * t * (1.0f / (12.0f * KNEE)) + VSAT * (a - hi);
}

// U40A gain for the GAIN pot wiper at fraction a of R605 (from the top)
float g40Of(float a)
{
    const float rt = R605 * a, rb = R605 * (1.0f - a);
    return rt / (R565 + rt) * (1.0f + R555 / (R570 + rb));
}

// Per matrix level: total small-signal gain from LINE IN to U40A, and the GAIN
// pot position (0.75 = detent, 1 = fully up: U40A clips as well).
//   level 1: peaks of a full-scale hit just reach the U7 rails
//   level 4: TRIM and GAIN both fully up
const float kTotalGain[5] = { 1.0f, 18.0f, 60.0f, 220.0f, 900.0f };
const float kGainPot[5] = { 0.75f, 0.75f, 0.75f, 0.9f, 1.0f };
} // namespace

float MackieGain::adaa(Adaa& s, float x)
{
    const float d = x - s.x1;
    const float F = clipF(x);
    float y;
    if (absf(d) > 1e-5f)
        y = (F - s.F1) / d;
    else
        y = clipf(0.5f * (x + s.x1));
    s.x1 = x;
    s.F1 = F;
    return y;
}

void MackieGain::init()
{
    c7a = Adaa();
    c7b = Adaa();
    hf1 = hf2 = 0.0f;
    current = -1;
    setLevel(1);
}

void MackieGain::setLevel(int level)
{
    if (level < 1)
        level = 1;
    if (level > 4)
        level = 4;
    if (level == current)
        return;
    current = level;

    // GAIN pot: detent sets unity overall in the real desk; here only its
    // position matters (U40A clipping at the top end).
    const float pot = kGainPot[level];
    g40 = g40Of(pot);

    // TRIM: instrumentation gain of the Q5/Q1 + U7 stage so that the chain
    // K_LINE * inst * K_DIFF * g40 gives the wanted total gain.
    float inst = kTotalGain[level] / (K_LINE * K_DIFF * g40);
    if (inst < 1.0001f)
        inst = 1.0001f;
    rg = 2.0f * R641 / (inst - 1.0f); // inst = 1 + 2*R641/Rg

    // U40A output swings to the rails: bring +-VSAT back to about +-0.9.
    out = 0.9f / VSAT;
}

float MackieGain::process(float x)
{
    const float vb1 = x * K_LINE; // unbalanced line: one base moves
    const float i = vb1 / rg;
    const float u7a = adaa(c7a, vb1 + i * R641);
    const float u7b = adaa(c7b, -i * R641);
    float y = clipf(K_DIFF * (u7a - u7b)); // U11A
    {
        // ADAA averages two samples: give the top back ([-a, 1+2a, -a], a = 0.12)
        const float z = (1.0f + 2.0f * 0.12f) * hf1 - 0.12f * (y + hf2);
        hf2 = hf1;
        hf1 = y;
        y = z;
    }
    y = clipf(y * g40); // GAIN -> U40A
    return y * out;
}

} // namespace fd
