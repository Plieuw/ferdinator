#include "fd_dist.h"

namespace fd
{

namespace
{
const char* const kDistNames[kDistTypeCount] = { "SD-1", "MACKIE", "FOLD", "OD-1", "FM", "CRUSH" };

inline float floorf_(float x)
{
    int i = (int)x;
    return (float)(((float)i > x) ? i - 1 : i);
}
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
        dcBlock.setCutoff(18.0f);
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

    // Wet/dry crossfade of the modelled stages while they switch on or off.
    auto mixOf = [&](int k, int lvl, int s) {
        const float a = a0[k] + (a1[k] - a0[k]) * (float)s * inv;
        const float m = a * kDistLevels / (float)lvl;
        return m > 1.0f ? 1.0f : m;
    };

    // 1. Boss SD-1 clipping amp
    if (a0[kOverdrive] > 0.0005f || a1[kOverdrive] > 0.0005f)
    {
        if (level[kOverdrive])
            driveLevel = level[kOverdrive] > kDistLevels ? kDistLevels : level[kOverdrive];
        sd1.setLevel(driveLevel);
        const bool full = a0[kOverdrive] * kDistLevels >= driveLevel && a1[kOverdrive] * kDistLevels >= driveLevel;
        for (int s = 0; s < n; s++)
        {
            const float wet = sd1.process(x[s]);
            x[s] = full ? wet : x[s] + (wet - x[s]) * mixOf(kOverdrive, driveLevel, s);
        }
    }

    // 2. Mackie 1202 TRIM + GAIN
    if (a0[kGain] > 0.0005f || a1[kGain] > 0.0005f)
    {
        if (level[kGain])
            gainLevel = level[kGain] > kDistLevels ? kDistLevels : level[kGain];
        mackie.setLevel(gainLevel);
        const bool full = a0[kGain] * kDistLevels >= gainLevel && a1[kGain] * kDistLevels >= gainLevel;
        for (int s = 0; s < n; s++)
        {
            const float wet = mackie.process(x[s]);
            x[s] = full ? wet : x[s] + (wet - x[s]) * mixOf(kGain, gainLevel, s);
        }
    }

    // 3. Wavefolder: triangle fold, identity for |x| <= 1 at zero gain.
    if (a0[kFold] > 0.0005f || a1[kFold] > 0.0005f)
    {
        for (int s = 0; s < n; s++)
        {
            const float a = a0[kFold] + (a1[kFold] - a0[kFold]) * (float)s * inv;
            const float v = x[s] * (1.0f + a * 6.0f) * 0.25f + 0.25f;
            const float f = v - floorf_(v);
            x[s] = 1.0f - 4.0f * absf(f - 0.5f);
        }
    }

    // 4. Boss OD-1 clipping amp
    if (a0[kShape] > 0.0005f || a1[kShape] > 0.0005f)
    {
        if (level[kShape])
            odLevel = level[kShape] > kDistLevels ? kDistLevels : level[kShape];
        od1.setLevel(odLevel);
        const bool full = a0[kShape] * kDistLevels >= odLevel && a1[kShape] * kDistLevels >= odLevel;
        for (int s = 0; s < n; s++)
        {
            const float wet = od1.process(x[s]);
            x[s] = full ? wet : x[s] + (wet - x[s]) * mixOf(kShape, odLevel, s);
        }
    }

    // 5. FM distortion: the drum phase-modulates an internal sine carrier,
    //    gated by the drum's own envelope so silence stays silent.
    if (a0[kFm] > 0.0005f || a1[kFm] > 0.0005f)
    {
        for (int s = 0; s < n; s++)
        {
            const float a = a0[kFm] + (a1[kFm] - a0[kFm]) * (float)s * inv;
            fmPhase += (160.0f + a * 1500.0f) * kInvSampleRate;
            if (fmPhase >= 1.0f)
                fmPhase -= 1.0f;
            const float env = envFollow.lp(absf(x[s]));
            const float fm = sinPhase(fmPhase + a * 1.8f * x[s]) * env * 2.0f;
            const float wet = a * 0.85f;
            x[s] = x[s] * (1.0f - wet) + fm * wet;
        }
    }

    // 6. Bitcrusher: bit depth and sample-rate reduction.
    if (a0[kCrush] > 0.0005f || a1[kCrush] > 0.0005f)
    {
        const float a = a1[kCrush];
        const int hold = 1 + (int)(a * a * 15.0f);
        const float steps = exp2Approx(14.0f - a * 11.5f); // ~16k .. ~6 levels
        const float inv = 1.0f / steps;
        for (int s = 0; s < n; s++)
        {
            if (--holdCount <= 0)
            {
                holdCount = hold;
                const float q = x[s] * steps;
                held = (float)(int)(q + (q >= 0.0f ? 0.5f : -0.5f)) * inv;
            }
            x[s] = held;
        }
    }

    // Asymmetric stages create DC; remove it, then keep the result in range.
    for (int s = 0; s < n; s++)
        x[s] = clampf(dcBlock.hp(x[s]), -1.5f, 1.5f);
}

} // namespace fd
