#include "fd_dsp.h"

#include <math.h>

namespace fd
{

extern "C" float fd_sat_lut[kSatN + 2];
float fd_sat_lut[kSatN + 2];

namespace
{

// Compile-time sine (Taylor series after range reduction): the table lands in
// flash instead of taking 4 KB of the original Tracker's scarce internal RAM.
constexpr double ctSin(double x)
{
    const double pi = 3.14159265358979323846;
    while (x > pi)
        x -= 2.0 * pi;
    while (x < -pi)
        x += 2.0 * pi;
    double term = x, sum = x;
    for (int n = 1; n < 14; n++)
    {
        term *= -x * x / ((2.0 * n) * (2.0 * n + 1.0));
        sum += term;
    }
    return sum;
}

struct SinTable
{
    float v[kSinTableSize + 1];
    constexpr SinTable()
      : v()
    {
        for (int i = 0; i <= kSinTableSize; i++)
            v[i] = (float)ctSin(6.283185307179586 * i / kSinTableSize);
    }
};

constexpr SinTable kSinTableRom{};

// Start-up copies into internal RAM (SRAM_U, zero wait state): per-sample
// table reads from flash would go through the MK66's 8 KB code cache and
// push the DSP code out of it.
struct TableInit
{
    TableInit()
    {
        for (int i = 0; i <= kSinTableSize; i++)
            gSin[i] = kSinTableRom.v[i];
        for (int i = 0; i <= kSatN + 1; i++)
        {
            float u = -3.0f + 6.0f * (float)i / kSatN;
            if (u > 3.0f)
                u = 3.0f;
            fd_sat_lut[i] = u * (27.0f + u * u) / (27.0f + 9.0f * u * u);
        }
    }
};
TableInit tableInit;
} // namespace

float gSin[kSinTableSize + 1];

float exp2Approx(float x)
{
    if (x < -24.0f)
        return 0.0f;
    if (x > 24.0f)
        x = 24.0f;
    int ip = (int)x;
    if ((float)ip > x)
        ip--; // floor
    const float f = x - (float)ip;
    // 2^f on [0,1): minimax-ish cubic, max rel. error ~1e-4
    const float p = 1.0f + f * (0.6951786f + f * (0.2261198f + f * 0.0784280f));
    union
    {
        float f;
        int32_t i;
    } u;
    u.i = (ip + 127) << 23;
    return p * u.f;
}

void Svf::set(float cutoff, float q)
{
    cutoff = clampf(cutoff, 10.0f, kSampleRate * 0.45f);
    if (q < 0.5f)
        q = 0.5f;
    g = tanf(kPi * cutoff * kInvSampleRate);
    k = 1.0f / q;
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void OnePole::setCutoff(float hz)
{
    hz = clampf(hz, 1.0f, kSampleRate * 0.45f);
    a = 1.0f - exp2Approx(-kTwoPi * hz * kInvSampleRate * 1.44269504f);
}

} // namespace fd
