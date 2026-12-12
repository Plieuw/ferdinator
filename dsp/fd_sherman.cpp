#include "fd_sherman.h"

#include "fd_dsp.h"

#include <math.h>

namespace fd
{

namespace
{
// From sherman.c (same CAL values)
constexpr float VK_IN = 1.5f;
constexpr float OD_OUT = 2.4f;
constexpr float NEG_SAT = 0.85f;
constexpr float POS_SAT = 1.35f;
constexpr float OVER_K0 = 0.6f;
constexpr float OVER_G = 20.0f;
constexpr float OVER_V = 4.0f;
constexpr float RECT_K0 = 0.8f;
constexpr float SC_KNEE = 3.0f;
constexpr float SC_SPAN = 1.2f;
constexpr float Q_MIN_DAMP = 1.4f;
constexpr float Q1_MAX_DAMP = 0.050f;
constexpr float Q2_MAX_DAMP = 0.030f;
constexpr float QE_FCLK = 500000.0f;
constexpr float QE_AMT = 0.25f;
constexpr float RATIO = 50.0f; // clock-to-centre ratio
constexpr float BLEED_V = 0.06f; // clock feedthrough volts at k_bleed = 1 (CAL)
constexpr float BLEED_F0 = 8000.0f, BLEED_F1 = 20000.0f;
constexpr float FC_LOG2_MIN = 1.0f;
const float kHarmDiv[12] = { 1.0f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 16.0f };

// the same rational tanh as padet(), from the shared saturator table
inline float tube(float u)
{
    return u >= 0.0f ? POS_SAT * satLookup(u * (1.0f / POS_SAT)) : NEG_SAT * satLookup(u * (1.0f / NEG_SAT));
}
inline float hardclip(float v)
{
    const float k = 0.25f, lo = OVER_V - k;
    const float a = absf(v);
    if (a <= lo)
        return v;
    float y;
    if (a >= OVER_V + k)
        y = OVER_V;
    else
    {
        const float t = a - lo;
        y = a - t * t * (1.0f / (4.0f * k));
    }
    return v < 0.0f ? -y : y;
}
inline float scLim(float v)
{
    const float a = absf(v);
    if (a <= SC_KNEE)
        return v;
    const float u = (a - SC_KNEE) * (1.0f / SC_SPAN);
    const float r = SC_KNEE + SC_SPAN * u / (1.0f + u);
    return v < 0.0f ? -r : r;
}
float knobDamp(float r, float qmax)
{
    r = clampf(r, 0.0f, 1.0f);
    return Q_MIN_DAMP * powf(qmax / Q_MIN_DAMP, powf(r + 1e-6f, 0.7f));
}
inline float qEnh(float fclk)
{
    const float u = fclk * (1.0f / QE_FCLK);
    return QE_AMT * u * (0.6f + 0.4f * u);
}
float knobTime(float k)
{
    return 0.002f * exp2f(13.87f * clampf(k, 0.0f, 1.0f));
}
float rcCoef(float tau, float dt)
{
    return expf(-dt / tau);
}
// tan(x) for 0 <= x < 1.4 (prewarping): Pade [5/4], error < 0.003 %
inline float tanApprox(float x)
{
    const float x2 = x * x;
    return x * (945.0f - 105.0f * x2 + x2 * x2) / (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}
} // namespace

void ShermanChip::init(float rate)
{
    fs = rate;
    dt = 1.0f / rate;
    f1 = Filter();
    f2 = Filter();
    env = 0.0f;
    envStage = 0;
    gateOn = false;
    inK = -1.0f;
    smInit = false;
    ctlLeft = 0;
    rectDc = 0.0f;
    dcX = dcY = 0.0f;
    aDc = rcCoef(1.0f / (kTwoPi * 5.0f), dt);
    aRdc = rcCoef(1.0f / (kTwoPi * 8.0f), dt);
    aSm = rcCoef(0.012f, dt * (float)kCtl);
    update();
}

void ShermanChip::update()
{
    damp1 = knobDamp(k_r1, Q1_MAX_DAMP);
    damp2 = knobDamp(k_r2, Q2_MAX_DAMP);
    const float attLn = 1.0986123f; // ln(1.5 / 0.5): attack overshoots to 1.5
    // envelope and knob glide run at the control rate (every kCtl samples)
    const float cdt = dt * (float)kCtl;
    aAtt = rcCoef(knobTime(k_a) / attLn, cdt);
    aDec = rcCoef(knobTime(k_d) / 4.6f, cdt);
    aRel = rcCoef(knobTime(k_r) / 4.6f, cdt);
    const float top = 0.42f * fs; // zero-delay filters are stable up to Nyquist; tan() fit to 0.44 fs
    if (fmax > top)
        fmax = top;
    lfTop = log2f(fmax);
    if (harm < 0)
        harm = 0;
    if (harm > 11)
        harm = 11;
}

void ShermanChip::gate(bool on)
{
    if (on)
        envStage = 1; // (re)start the attack from the capacitor's level
    gateOn = on;
}

float ShermanChip::modFc(float knob, float depth) const
{
    const float base = FC_LOG2_MIN + 12.6f * clampf(knob, 0.0f, 1.0f);
    const float d = clampf(depth, -1.0f, 1.0f);
    float span = d >= 0.0f ? lfTop - base : base - FC_LOG2_MIN;
    if (span < 0.0f)
        span = 0.0f;
    return exp2Approx(base + d * span * env);
}

void ShermanChip::coefs(Filter& f, float fc, float damp)
{
    f.fclk = fc * RATIO;
    float k = damp - qEnh(f.fclk);
    if (k < 0.004f)
        k = 0.004f;
    f.k = k;
    f.g = tanApprox(kPi * fc * dt);
    f.a1 = 1.0f / (1.0f + f.g * (k + f.g));
    float fade = f.fclk <= BLEED_F0 ? 1.0f : (BLEED_F1 - f.fclk) * (1.0f / (BLEED_F1 - BLEED_F0));
    f.bleedAmp = k_bleed * BLEED_V * (fade > 0.0f ? fade : 0.0f);
}

// One integrated filterbank pass over a mono buffer (in place): drive,
// then at the control rate (every kCtl samples, like the CV side of the
// chip) the ADSR, knob glide and both filters' coefficients, and per sample
// the two zero-delay SVFs with their sample-and-hold and clock bleed.
void ShermanChip::controlTick()
{
    if (envStage == 1)
    {
        env = 1.5f + aAtt * (env - 1.5f);
        if (env >= 1.0f)
        {
            env = 1.0f;
            envStage = gateOn ? 2 : 3;
        }
    }
    else if (envStage == 2)
    {
        env = k_s + aDec * (env - k_s);
        if (!gateOn)
            envStage = 3;
    }
    else if (envStage == 3)
        env *= aRel;

    if (!smInit)
    {
        smF1 = k_f1;
        smF2 = k_f2;
        smInit = true;
    }
    smF1 = k_f1 + aSm * (smF1 - k_f1);
    smF2 = k_f2 + aSm * (smF2 - k_f2);
    fc1 = clampf(modFc(smF1, k_env1), 0.3f, fmax);
    fc2 = harm > 0 ? fc1 / kHarmDiv[harm] : clampf(modFc(smF2, k_env2), 0.3f, fmax);
    coefs(f1, fc1, damp1);
    coefs(f2, fc2, damp2);
}

struct SvfState
{
    float s1, s2, g, k, a1, fclk, bleedAmp, held, ph, bleed;
};

static inline float svf(SvfState& f, float x, float fs, float dt)
{
    const float g = f.g;
    const float hp = (x - (f.k + g) * f.s1 - f.s2) * f.a1;
    const float bp = g * hp + f.s1;
    const float lp = g * bp + f.s2;
    f.s1 = scLim(g * hp + bp);
    f.s2 = scLim(g * bp + lp);
    if (f.fclk < fs)
    {
        f.ph += f.fclk * dt;
        if (f.ph >= 1.0f)
        {
            f.ph -= (float)(int)f.ph;
            f.held = lp;
        }
        f.bleed = f.ph < 0.5f ? f.bleedAmp : -f.bleedAmp;
        return f.held;
    }
    f.bleed = 0.0f;
    return lp;
}

void ShermanChip::run(float* x, int n)
{
    if (k_in != inK)
    {
        inK = k_in;
        inG = exp2Approx((k_in * 60.0f - 20.0f) * 0.16609640f);
    }
    const float ov = k_in > OVER_K0 ? (k_in - OVER_K0) * (1.0f / (1.0f - OVER_K0)) : 0.0f;
    const float rho = k_in > RECT_K0 ? (k_in - RECT_K0) * (1.0f / (1.0f - RECT_K0)) : 0.0f;
    const float uG = inG * (1.0f / VK_IN), rectK = 1.0f - 2.0f * rho;
    const float ovG = 1.0f + (OVER_G - 1.0f) * ov * ov;
    const float ser = k_ser, par = 1.0f - k_ser;
    float rdc = rho > 0.0f ? rectDc : 0.0f;
    const float ardc = aRdc, adc = aDc;
    float dx = dcX, dy = dcY;
    int s = 0;
    while (s < n)
    {
        if (ctlLeft <= 0)
        {
            controlTick();
            ctlLeft = kCtl;
        }
        int end = s + ctlLeft;
        if (end > n)
            end = n;
        ctlLeft -= end - s;
        SvfState a = { f1.s1, f1.s2, f1.g, f1.k, f1.a1, f1.fclk, f1.bleedAmp, f1.held, f1.ph, f1.bleed };
        SvfState b = { f2.s1, f2.s2, f2.g, f2.k, f2.a1, f2.fclk, f2.bleedAmp, f2.held, f2.ph, f2.bleed };
        for (; s < end; s++)
        {
            float u = x[s] * uG;
            if (rho > 0.0f && u < 0.0f)
                u *= rectK; // half-wave .. full-wave (octave up)
            float d = tube(u) * (VK_IN * OD_OUT);
            if (ov > 0.0f)
                d = hardclip(d * ovG);
            if (rho > 0.0f)
            {
                rdc = d + ardc * (rdc - d);
                d -= rdc;
            }
            const float y1 = svf(a, d, fs, dt);
            const float y2 = svf(b, par * d + ser * y1, fs, dt);
            const float y = par * (y1 + a.bleed) + y2 + b.bleed;
            const float yo = adc * (dy + y - dx);
            dx = y;
            dy = yo;
            x[s] = yo;
        }
        f1.s1 = a.s1; f1.s2 = a.s2; f1.held = a.held; f1.ph = a.ph; f1.bleed = a.bleed;
        f2.s1 = b.s1; f2.s2 = b.s2; f2.held = b.held; f2.ph = b.ph; f2.bleed = b.bleed;
    }
    rectDc = rdc;
    dcX = dx;
    dcY = dy;
}

float ShermanChip::tick(float x)
{
    run(&x, 1);
    return x;
}

} // namespace fd
