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

// Feedback tables: vd(i) on the log-converter axis (fd_dsp.h,
// logTableLookup): no log polynomial per sample, one integer subtract and
// shift. |i| up to ~2.6 mA, one half per current sign.
constexpr float I0 = 1e-8f;
float tables[2][4][kLogTableSize]; // [model][level-1]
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

inline float lookVd(const float* tab, float f)
{
    return logTableLookup(tab, f, 1.0f / I0);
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
            for (int n = 0; n <= kLogN; n++)
            {
                const float i = logTableX(n, I0);
                tables[model][level - 1][n] = solveVd(i, rf);
                tables[model][level - 1][kLogN + 1 + n] = solveVd(-i, rf);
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
    table = tablesReady ? tables[od ? 1 : 0][level - 1] : nullptr;
    legInv = 1.0f / ((od ? OD_LEG_R : R_LEG) + kT / (2.0f * C_LEG));
    // 51 pF across DRIVE: one pole at 1 / (2 pi Rf Cf) on the loop current
    const float fc = 1.0f / (kTwoPi * rf * C_FB);
    aF = fc > 0.45f * kSampleRate ? 1.0f : 1.0f - exp2Approx(-kTwoPi * fc * kInvSampleRate * 1.44269504f);
}

float BossDrive::process(float x)
{
    const float v = x * inScale; // non-inverting input (after the input buffer)

    // Gain leg R_LEG + C_LEG to ground, trapezoidal: current into it from V- = v.
    const float k = kT / (2.0f * C_LEG);
    const float iLeg = (v - gl - k * il) * legInv;
    gl += k * (iLeg + il);
    il = iLeg;

    // Feedback network from the table: vd(i) with i the loop current.
    iF += aF * (iLeg - iF);
    const float vd = table ? lookVd(table, iF) : 0.0f;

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

// The same circuit as process(), written as one integrated stage: the linear
// parts (input buffer, gain leg, 51 pF pole) are a few multiply-adds, the
// diode/DRIVE feedback one table read, then rails, crossover and tone.
// Specialised per model and per "mixing or not", so the loop has no
// per-sample mode branches.
template <bool OD, bool MIX>
static inline void driveLoop(float* x, int n, float m0, float dm, const float* tab, float inS, float outS,
                             float li, float a_f, float a_t, float& g, float& l, float& f, float& t)
{
    const float k = kT / (2.0f * C_LEG);
    for (int s = 0; s < n; s++)
    {
        const float in = x[s];
        const float v = in * inS;
        const float iLeg = (v - g - k * l) * li;
        g += k * (iLeg + l);
        l = iLeg;
        f += a_f * (iLeg - f);
        // the diodes hold vd within ~+-1.2 V and |v| stays under ~2 V here,
        // so the 9 V rails of process() are never reached: no clamp needed
        float o = v + lookVd(tab, f);
        if (OD)
        {
            const float a = o < 0.0f ? -o : o;
            const float d = a < XOVER_V ? a * a * (1.0f / (2.0f * XOVER_V)) : a - 0.5f * XOVER_V;
            o = o < 0.0f ? -d : d;
        }
        t += a_t * (o - t);
        if (MIX)
        {
            float m = m0 + (float)s * dm;
            m = m > 1.0f ? 1.0f : m;
            x[s] = in + (t * outS - in) * m;
        }
        else
            x[s] = t * outS;
    }
}

void BossDrive::run(float* x, int n, float m0, float dm)
{
    if (!table)
        return;
    float g = gl, l = il, f = iF, t = tone;
    const bool mix = m0 < 1.0f || m0 + (float)n * dm < 1.0f;
    if (model == kOD1)
    {
        if (mix)
            driveLoop<true, true>(x, n, m0, dm, table, inScale, outScale, legInv, aF, aTone, g, l, f, t);
        else
            driveLoop<true, false>(x, n, m0, dm, table, inScale, outScale, legInv, aF, aTone, g, l, f, t);
    }
    else
    {
        if (mix)
            driveLoop<false, true>(x, n, m0, dm, table, inScale, outScale, legInv, aF, aTone, g, l, f, t);
        else
            driveLoop<false, false>(x, n, m0, dm, table, inScale, outScale, legInv, aF, aTone, g, l, f, t);
    }
    gl = g;
    il = l;
    iF = f;
    tone = t;
}

} // namespace fd
