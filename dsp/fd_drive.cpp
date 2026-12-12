#include "fd_drive.h"

#include "fd_dsp.h"


namespace fd
{

namespace
{
// ------------------------------------------------------------------ SD-1
constexpr float kT = kInvSampleRate;
constexpr float R_LEG = 4.7e3f;    // gain leg resistor
constexpr float C_LEG = 0.047e-6f; // gain leg capacitor
constexpr float R_MIN = 4.7e3f;    // fixed resistance in series with DRIVE (ASSUMED)
constexpr float R_DRIVE = 1.0e6f;  // DRIVE pot, audio taper
constexpr float C_FB = 51e-12f;    // feedback capacitor
constexpr float D_IS = 2.52e-9f;   // 1SS133 / 1N4148 class
constexpr float D_NVT = 1.75f * 0.02585f;
constexpr float V_RAIL = 3.8f;     // op-amp swing around the 4.5 V bias on 9 V

// exp with a guard against overflow (only init-free math from fd_dsp)
inline float expf_(float x)
{
    if (x > 40.0f)
        x = 40.0f;
    if (x < -40.0f)
        x = -40.0f;
    return exp2Approx(x * 1.44269504f);
}

// asymmetric diode network: 2 in series for vd > 0, 1 for vd < 0. Current and slope.
inline void diodes(float vd, float& i, float& g)
{
    if (vd >= 0.0f)
    {
        const float e = expf_(vd / (2.0f * D_NVT));
        i = D_IS * (e - 1.0f);
        g = D_IS * e / (2.0f * D_NVT);
    }
    else
    {
        const float e = expf_(-vd / D_NVT);
        i = -D_IS * (e - 1.0f);
        g = D_IS * e / D_NVT;
    }
}

inline float taperA(float x)
{
    return x * x * (0.25f + 0.75f * x);
}

// SD-1
const float kDrivePos[5] = { 0.0f, 0.3f, 0.45f, 0.75f, 1.0f };
const float kDriveIn[5] = { 0.5f, 0.55f, 0.5f, 0.7f, 1.0f };
// CAL: output level per DRIVE setting so a full-scale hit peaks near 0.85
const float kDriveOut[5] = { 1.0f, 0.8f, 0.77f, 0.64f, 0.53f };
// OD-1 (CAL like the SD-1)
const float kOdPos[5] = { 0.0f, 0.3f, 0.5f, 0.78f, 1.0f };
const float kOdIn[5] = { 0.5f, 0.55f, 0.55f, 0.75f, 1.0f };
const float kOdOut[5] = { 1.0f, 0.8f, 0.75f, 0.62f, 0.52f };
constexpr float OD_LEG_R = 4.7e3f;  // ASSUMED same as SD-1
constexpr float OD_LP_HZ = 3400.0f; // ASSUMED fixed output RC low-pass
constexpr float XOVER_V = 0.012f;   // RC3403A class-B crossover dead zone (CAL)

// Feedback table: vd as a function of y = sign(i) * log2(1 + |i| / I0).
constexpr int kTabN = 512;
constexpr float I0 = 1e-8f;
constexpr float Y_MAX = 18.0f; // |i| up to ~2.6 mA
float tables[2][5][kTabN + 1];
bool tablesReady = false;

float solveVd(float i, float rf)
{
    // vd/rf + Id(vd) = i is monotonic in vd: bisection (start-up only)
    float lo = -4.0f, hi = 4.0f;
    for (int it = 0; it < 40; it++)
    {
        const float m = 0.5f * (lo + hi);
        float id, gd;
        diodes(m, id, gd);
        if (m / rf + id > i)
            hi = m;
        else
            lo = m;
    }
    return 0.5f * (lo + hi);
}

// log2(x) for x >= 1, ~1e-4 accurate (exponent bits + cubic)
inline float log2Fast(float x)
{
    union
    {
        float f;
        int32_t i;
    } u = { x };
    const float e = (float)((u.i >> 23) & 0xFF) - 127.0f;
    u.i = (u.i & 0x007FFFFF) | 0x3F800000; // mantissa in [1, 2)
    const float m = u.f - 1.0f;
    return e + m * (1.4425449f + m * (-0.7181452f + m * 0.2729950f));
}
} // namespace

void BossDrive::buildTables()
{
    if (tablesReady)
        return;
    for (int model = 0; model < 2; model++)
        for (int level = 1; level <= 4; level++)
        {
            const float pos = model == kOD1 ? kOdPos[level] : kDrivePos[level];
            const float rf = R_MIN + R_DRIVE * taperA(pos);
            for (int n = 0; n <= kTabN; n++)
            {
                const float y = -Y_MAX + 2.0f * Y_MAX * (float)n / kTabN;
                const float a = y < 0.0f ? -y : y;
                const float i = (y < 0.0f ? -1.0f : 1.0f) * I0 * (exp2Approx(a) - 1.0f);
                tables[model][level][n] = solveVd(i, rf);
            }
        }
    tablesReady = true;
}

// ================================================================== SD-1
void BossDrive::init(Model m)
{
    model = m;
    gl = il = iF = tone = 0.0f;
    current = -1;
    // SD-1: TONE at its middle, ~2.2 kHz low-pass (ASSUMED). OD-1: fixed filter.
    const float hz = m == kSD1 ? 2200.0f : OD_LP_HZ;
    aTone = 1.0f - exp2Approx(-kTwoPi * hz * kInvSampleRate * 1.44269504f);
    setLevel(1);
}

void BossDrive::setLevel(int level)
{
    if (level < 1)
        level = 1;
    if (level > 4)
        level = 4;
    if (level == current)
        return;
    current = level;
    const bool od = model == kOD1;
    rf = R_MIN + R_DRIVE * taperA(od ? kOdPos[level] : kDrivePos[level]);
    inScale = od ? kOdIn[level] : kDriveIn[level];
    // The diodes hold the output near +-0.6..1.2 V: bring that back to ~+-0.85.
    outScale = od ? kOdOut[level] : kDriveOut[level];
    table = tablesReady ? tables[od ? 1 : 0][level] : nullptr;
    // 51 pF across DRIVE: one pole at 1 / (2 pi Rf Cf) on the loop current
    const float fc = 1.0f / (kTwoPi * rf * C_FB);
    aF = fc > 0.45f * kSampleRate ? 1.0f : 1.0f - exp2Approx(-kTwoPi * fc * kInvSampleRate * 1.44269504f);
}

float BossDrive::process(float x)
{
    const float v = x * inScale; // non-inverting input (after the input buffer)

    // Gain leg R_LEG + C_LEG to ground, trapezoidal: current into it from V- = v.
    const float k = kT / (2.0f * C_LEG);
    const float rLeg = model == kOD1 ? OD_LEG_R : R_LEG;
    const float iLeg = (v - gl - k * il) / (rLeg + k);
    gl += k * (iLeg + il);
    il = iLeg;

    // Feedback network from the table: vd(i) with i the loop current.
    iF += aF * (iLeg - iF);
    float vd = 0.0f;
    if (table)
    {
        const float a = iF < 0.0f ? -iF : iF;
        float y = log2Fast(1.0f + a * (1.0f / I0));
        float pos = (Y_MAX + (iF < 0.0f ? -y : y)) * (kTabN / (2.0f * Y_MAX));
        if (pos < 0.0f)
            pos = 0.0f;
        if (pos > (float)kTabN - 0.001f)
            pos = (float)kTabN - 0.001f;
        const int n = (int)pos;
        vd = table[n] + (table[n + 1] - table[n]) * (pos - (float)n);
    }

    // op-amp output, soft-limited at the rails
    float out = v + vd;
    if (out > V_RAIL || out < -V_RAIL)
        out = (out > 0.0f ? V_RAIL : -V_RAIL);
    if (model == kOD1)
    {
        // RC3403A output stage: a small dead zone around zero (crossover),
        // quadratic inside so the transfer stays smooth.
        const float a = out < 0.0f ? -out : out;
        const float d = a < XOVER_V ? a * a / (2.0f * XOVER_V) : a - 0.5f * XOVER_V;
        out = out < 0.0f ? -d : d;
    }
    // TONE
    tone += aTone * (out - tone);
    return tone * outScale;
}

} // namespace fd
