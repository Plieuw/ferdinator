#include "fd_dist.h"

namespace fd
{

namespace
{
const char* const kDistNames[kDistTypeCount] = { "SD-1", "MACKIE", "FOLD", "OD-1", "FM", "CRUSH" };

} // namespace

const char* distName(int type)
{
    return (type >= 0 && type < kDistTypeCount) ? kDistNames[type] : "?";
}

void DistChain::reset()
{
    for (int i = 0; i < kDistTypeCount; i++)
    {
        level[i] = 0;
        amt[i].value = amt[i].target = 0.0f;
    }
    fmPhase = 0.0f;
    held = 0.0f;
    holdCount = 0;
}

bool DistChain::isIdle() const
{
    for (int i = 0; i < kDistTypeCount; i++)
        if (level[i] != 0 || amt[i].value > 0.0005f)
            return false;
    return true;
}

void DistChain::processBlock(float* x, int n)
{
    if (!configured)
    {
        envFollow.setCutoff(120.0f);
        mackie.init();
        sd1.init(BossDrive::kSD1);
        od1.init(BossDrive::kOD1);
        configured = true;
    }

    // Amount per stage at the start and end of the block (block-rate glide,
    // the same curve as 128 per-sample steps of the old smoother).
    float a0[kDistTypeCount], a1[kDistTypeCount];
    bool any = false;
    const float glide = 1.0f - exp2Approx((float)n * -0.00288954f); // 1 - 0.998^n
    for (int k = 0; k < kDistTypeCount; k++)
    {
        uint8_t l = level[k];
        if (l > kDistLevels)
            l = kDistLevels;
        const float target = (float)l * (1.0f / kDistLevels);
        a0[k] = amt[k].value;
        float v = a0[k] + (target - a0[k]) * glide;
        if (absf(target - v) < 0.0005f)
            v = target;
        a1[k] = v;
        amt[k].value = v;
        amt[k].target = target;
        if (a0[k] > 0.0005f || a1[k] > 0.0005f)
            any = true;
    }
    if (!any)
        return;
    const float inv = 1.0f / (float)n;


    // 1. Boss SD-1 clipping amp
    if (a0[kOverdrive] > 0.0005f || a1[kOverdrive] > 0.0005f)
    {
        if (level[kOverdrive])
            driveLevel = level[kOverdrive] > kDistLevels ? kDistLevels : level[kOverdrive];
        sd1.setLevel(driveLevel);
        // wet/dry ramp over the block (crossfade while the stage switches)
        const float sc = (float)kDistLevels / (float)driveLevel;
        const float m0 = a0[kOverdrive] * sc, dm = (a1[kOverdrive] - a0[kOverdrive]) * sc * inv;
        sd1.run(x, n, m0, dm);
    }

    // 2. Mackie 1202 TRIM + GAIN
    if (a0[kGain] > 0.0005f || a1[kGain] > 0.0005f)
    {
        if (level[kGain])
            gainLevel = level[kGain] > kDistLevels ? kDistLevels : level[kGain];
        mackie.setLevel(gainLevel);
        // wet/dry ramp over the block (crossfade while the stage switches)
        const float sc = (float)kDistLevels / (float)gainLevel;
        const float m0 = a0[kGain] * sc, dm = (a1[kGain] - a0[kGain]) * sc * inv;
        mackie.run(x, n, m0, dm);
    }

    // 3. Wavefolder: triangle fold, identity for |x| <= 1 at zero gain.
    if (a0[kFold] > 0.0005f || a1[kFold] > 0.0005f)
    {
        float a = a0[kFold];
        const float da = (a1[kFold] - a0[kFold]) * inv;
        for (int s = 0; s < n; s++, a += da)
        {
            // +64 keeps v positive (|x| < 36), so (int) truncation is the floor
            const float v = x[s] * (1.0f + a * 6.0f) * 0.25f + 0.25f + 64.0f;
            const float f = v - (float)(int)v;
            x[s] = 1.0f - 4.0f * absf(f - 0.5f);
        }
    }

    // 4. Boss OD-1 clipping amp
    if (a0[kShape] > 0.0005f || a1[kShape] > 0.0005f)
    {
        if (level[kShape])
            odLevel = level[kShape] > kDistLevels ? kDistLevels : level[kShape];
        od1.setLevel(odLevel);
        // wet/dry ramp over the block (crossfade while the stage switches)
        const float sc = (float)kDistLevels / (float)odLevel;
        const float m0 = a0[kShape] * sc, dm = (a1[kShape] - a0[kShape]) * sc * inv;
        od1.run(x, n, m0, dm);
    }

    // 5. FM distortion: the drum phase-modulates an internal sine carrier,
    //    gated by the drum's own envelope so silence stays silent.
    if (a0[kFm] > 0.0005f || a1[kFm] > 0.0005f)
    {
        float a = a0[kFm], ph = fmPhase, env = envFollow.z;
        const float da = (a1[kFm] - a0[kFm]) * inv, ea = envFollow.a;
        for (int s = 0; s < n; s++, a += da)
        {
            const float in = x[s];
            ph += (160.0f + a * 1500.0f) * kInvSampleRate;
            ph = ph >= 1.0f ? ph - 1.0f : ph;
            env += ea * (absf(in) - env);
            // ph + a*1.8*in + 8 stays in [0, 31) for |in| < 6
            const float fm = sinPos(ph + a * 1.8f * in + 8.0f) * env * 2.0f;
            const float wet = a * 0.85f;
            x[s] = in + (fm - in) * wet;
        }
        fmPhase = ph;
        envFollow.z = env;
    }

    // 6. Bitcrusher: bit depth and sample-rate reduction.
    if (a0[kCrush] > 0.0005f || a1[kCrush] > 0.0005f)
    {
        const float a = a1[kCrush];
        const int hold = 1 + (int)(a * a * 15.0f);
        const float steps = exp2Approx(14.0f - a * 11.5f); // ~16k .. ~6 levels
        const float inv = 1.0f / steps;
        int hc = holdCount;
        float h = held;
        for (int s = 0; s < n; s++)
        {
            if (--hc <= 0)
            {
                hc = hold;
                const float q = x[s] * steps;
                h = (float)(int)(q + (q >= 0.0f ? 0.5f : -0.5f)) * inv;
            }
            x[s] = h;
        }
        holdCount = hc;
        held = h;
    }

    // The DC the asymmetric stages create is removed once on the engine's
    // distortion bus (all chains together), not per chain.
}

} // namespace fd
