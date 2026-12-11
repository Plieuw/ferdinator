#include "fd_drive.h"

#include "fd_dsp.h"

#include <math.h>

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

const float kDrivePos[5] = { 0.0f, 0.3f, 0.45f, 0.75f, 1.0f };
const float kDriveIn[5] = { 0.5f, 0.55f, 0.5f, 0.7f, 1.0f };
// CAL: output level per DRIVE setting so a full-scale hit peaks near 0.85
const float kDriveOut[5] = { 1.0f, 0.8f, 0.77f, 0.64f, 0.53f };

// ------------------------------------------------------------------ 12AX7
// The load line is solved in double precision once at init.
constexpr double B_PLUS = 250.0;
constexpr double R_A = 100e3;
constexpr double R_K = 1.5e3;
constexpr double MU = 100.0, EX = 1.4, KG1 = 1060.0, KP = 600.0, KVB = 300.0;
constexpr int kTubeN = 256;
constexpr float kVgMin = -6.0f, kVgMax = 1.0f;
constexpr double kVgMinD = -6.0, kVgMaxD = 1.0;
float tubeTable[kTubeN + 1]; // plate voltage for Vg (grid to ground), cathode fixed
float tubeVk = 1.0f;
float tubeVq = 150.0f; // quiescent plate voltage
float tubeGain = 60.0f;
bool tubeReady = false;

double koren(double vgk, double vpk)
{
    if (vpk <= 0.0)
        return 0.0;
    const double e1 = vpk / KP * log1p(exp(KP * (1.0 / MU + vgk / sqrt(KVB + vpk * vpk))));
    return e1 > 0.0 ? pow(e1, EX) / KG1 : 0.0;
}

// plate voltage on the load line for a grid-cathode voltage (Newton, init only)
double solvePlate(double vgk, double vk)
{
    double vp = 150.0;
    for (int it = 0; it < 60; it++)
    {
        const double f = vp - B_PLUS + R_A * koren(vgk, vp - vk);
        const double h = 1e-3;
        const double df = 1.0 + R_A * (koren(vgk, vp - vk + h) - koren(vgk, vp - vk - h)) / (2 * h);
        double step = f / df;
        if (step > 50.0)
            step = 50.0;
        if (step < -50.0)
            step = -50.0;
        vp -= step;
        if (vp < 0.0)
            vp = 0.0;
        if (fabs(step) < 1e-6)
            break;
    }
    return vp;
}

void buildTube()
{
    // DC bias: Vk = Rk * Ip(-Vk, Vp - Vk), the cathode capacitor holds it for audio.
    double vk = 1.0;
    for (int it = 0; it < 100; it++)
    {
        const double vp = solvePlate(-vk, vk);
        const double ip = koren(-vk, vp - vk);
        const double next = R_K * ip;
        vk += 0.5 * (next - vk);
        if (fabs(next - vk) < 1e-5)
            break;
    }
    tubeVk = (float)vk;
    for (int i = 0; i <= kTubeN; i++)
    {
        const double vg = kVgMinD + (kVgMaxD - kVgMinD) * i / kTubeN;
        tubeTable[i] = (float)solvePlate(vg - vk, vk);
    }
    tubeVq = (float)solvePlate(-vk, vk);
    const double d = 0.01;
    tubeGain = (float)((solvePlate(-vk - d, vk) - solvePlate(-vk + d, vk)) / (2 * d));
    tubeReady = true;
}

// Grid conduction: above ~0 V grid-cathode the grid draws current through the
// grid stopper and the input flattens (SIMPLIFIED soft clamp).
inline float gridClamp(float vgk)
{
    if (vgk <= 0.0f)
        return vgk;
    return vgk / (1.0f + vgk * 2.5f);
}

const float kTubeIn[5] = { 1.0f, 0.6f, 1.6f, 4.0f, 10.0f }; // grid volts per full scale
} // namespace

// ================================================================== SD-1
void BossSD1::init()
{
    gl = il = vd = ic = tone = 0.0f;
    current = -1;
    // TONE at its middle: ~2.2 kHz low-pass (ASSUMED value)
    aTone = 1.0f - exp2Approx(-kTwoPi * 2200.0f * kInvSampleRate * 1.44269504f);
    setLevel(1);
}

void BossSD1::setLevel(int level)
{
    if (level < 1)
        level = 1;
    if (level > 4)
        level = 4;
    if (level == current)
        return;
    current = level;
    rf = R_MIN + R_DRIVE * taperA(kDrivePos[level]);
    inScale = kDriveIn[level];
    // The diodes hold the output near +-0.6..1.2 V: bring that back to ~+-0.85.
    outScale = kDriveOut[level];
}

float BossSD1::process(float x)
{
    const float v = x * inScale; // non-inverting input (after the input buffer)

    // Gain leg R_LEG + C_LEG to ground, trapezoidal: current into it from V- = v.
    const float k = kT / (2.0f * C_LEG);
    const float iLeg = (v - gl - k * il) / (R_LEG + k);
    gl += k * (iLeg + il);
    il = iLeg;

    // Feedback: iLeg = vd/Rf + C_FB dvd/dt + Id(vd). C_FB trapezoidal companion.
    const float gC = 2.0f * C_FB / kT;
    const float jC = gC * vd + ic; // history source
    float y = vd;
    for (int it = 0; it < 4; it++)
    {
        float id, gd;
        diodes(y, id, gd);
        const float f = y / rf + (gC * y - jC) + id - iLeg;
        const float df = 1.0f / rf + gC + gd;
        float step = f / df;
        if (step > 0.5f)
            step = 0.5f;
        if (step < -0.5f)
            step = -0.5f;
        y -= step;
    }
    ic = gC * y - jC;
    vd = y;

    // op-amp output, soft-limited at the rails
    float out = v + vd;
    if (out > V_RAIL || out < -V_RAIL)
        out = (out > 0.0f ? V_RAIL : -V_RAIL);
    // TONE
    tone += aTone * (out - tone);
    return tone * outScale;
}

// ================================================================== 12AX7
void driveInitTables()
{
    if (!tubeReady)
        buildTube();
}

void Tube12AX7::init()
{
    dc = dcx = 0.0f;
    current = -1;
    setLevel(1);
}

void Tube12AX7::setLevel(int level)
{
    if (level < 1)
        level = 1;
    if (level > 4)
        level = 4;
    if (level == current)
        return;
    current = level;
    gin = kTubeIn[level];
    // Small signals come out at the dry level; a clipped stage at ~+-0.9.
    norm = 1.0f / (gin * tubeGain);
    const float clipped = 0.9f / 100.0f;
    if (norm < clipped)
        norm = clipped;
}

float Tube12AX7::process(float x)
{
    const float vgk = gridClamp(x * gin - tubeVk);
    float pos = (vgk + tubeVk - kVgMin) * (kTubeN / (kVgMax - kVgMin));
    if (pos < 0.0f)
        pos = 0.0f;
    if (pos > (float)kTubeN - 0.001f)
        pos = (float)kTubeN - 0.001f;
    const int i = (int)pos;
    const float vp = tubeTable[i] + (tubeTable[i + 1] - tubeTable[i]) * (pos - (float)i);
    // inverting stage; the output capacitor removes the shift of the operating point
    const float y = (tubeVq - vp) * norm;
    dc += 0.0005f * (y - dc);
    return y - dc;
}

} // namespace fd
