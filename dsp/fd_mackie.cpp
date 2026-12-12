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

void MackieGain::init()
{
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
    // "Chip" form of the same signal path: both legs, U11A and U40A in three
    // soft-knee clips; most samples take the linear branch of clipf().
    const float vb1 = x * K_LINE; // unbalanced line: one base moves
    const float i = vb1 / rg;
    const float u7a = clipf(vb1 + i * R641);
    const float u7b = clipf(-i * R641);
    const float y = clipf(K_DIFF * (u7a - u7b)); // U11A
    return clipf(y * g40) * out;                // GAIN -> U40A
}

} // namespace fd
