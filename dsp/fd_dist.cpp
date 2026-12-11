#include "fd_dist.h"

namespace fd
{

namespace
{
const char* const kDistNames[kDistTypeCount] = { "SD-1", "MACKIE", "FOLD", "TUBE", "FM", "CRUSH" };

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

float DistChain::process(float x)
{
    if (!configured)
    {
        envFollow.setCutoff(120.0f);
        dcBlock.setCutoff(18.0f);
        mackie.init();
        sd1.init();
        tube.init();
        configured = true;
    }

    bool any = false;
    float a[kDistTypeCount];
    for (int i = 0; i < kDistTypeCount; i++)
    {
        uint8_t l = level[i];
        if (l > kDistLevels)
            l = kDistLevels;
        amt[i].target = (float)l * (1.0f / kDistLevels);
        a[i] = amt[i].next();
        if (a[i] > 0.0005f)
            any = true;
        else
            a[i] = 0.0f;
    }
    if (!any)
        return x;

    // 1. Overdrive: Boss SD-1 clipping stage, component model.
    if (a[kOverdrive] > 0.0f)
    {
        if (level[kOverdrive])
            driveLevel = level[kOverdrive] > kDistLevels ? kDistLevels : level[kOverdrive];
        sd1.setLevel(driveLevel);
        const float wet = sd1.process(x);
        float mix = a[kOverdrive] * kDistLevels / driveLevel;
        if (mix > 1.0f)
            mix = 1.0f;
        x += (wet - x) * mix;
    }

    // 2. Gain distortion: a driven Mackie 1202 channel (TRIM + GAIN), component model.
    if (a[kGain] > 0.0f)
    {
        if (level[kGain])
            gainLevel = level[kGain] > kDistLevels ? kDistLevels : level[kGain];
        mackie.setLevel(gainLevel);
        const float wet = mackie.process(x);
        // a[] glides 0 -> level/4 when switched on: use it as a short crossfade.
        float mix = a[kGain] * kDistLevels / gainLevel;
        if (mix > 1.0f)
            mix = 1.0f;
        x += (wet - x) * mix;
    }

    // 3. Wavefolder: triangle fold, identity for |x| <= 1 at zero gain.
    if (a[kFold] > 0.0f)
    {
        const float g = 1.0f + a[kFold] * 6.0f;
        const float v = x * g * 0.25f + 0.25f;
        const float f = v - floorf_(v);
        x = 1.0f - 4.0f * absf(f - 0.5f);
    }

    // 4. Tube: 12AX7 common-cathode stage, component model (load line table).
    if (a[kShape] > 0.0f)
    {
        if (level[kShape])
            tubeLevel = level[kShape] > kDistLevels ? kDistLevels : level[kShape];
        tube.setLevel(tubeLevel);
        const float wet = tube.process(x);
        float mix = a[kShape] * kDistLevels / tubeLevel;
        if (mix > 1.0f)
            mix = 1.0f;
        x += (wet - x) * mix;
    }

    // 5. FM distortion: the drum phase-modulates an internal sine carrier,
    //    gated by the drum's own envelope so silence stays silent.
    if (a[kFm] > 0.0f)
    {
        const float fc = 160.0f + a[kFm] * 1500.0f;
        fmPhase += fc * kInvSampleRate;
        if (fmPhase >= 1.0f)
            fmPhase -= 1.0f;
        const float env = envFollow.lp(absf(x));
        const float index = a[kFm] * 1.8f;
        const float fm = sinPhase(fmPhase + index * x) * env * 2.0f;
        const float wet = a[kFm] * 0.85f;
        x = x * (1.0f - wet) + fm * wet;
    }
    else
    {
        envFollow.lp(absf(x)); // keep the follower warm for smooth engagement
    }

    // 6. Bitcrusher: bit depth and sample-rate reduction.
    if (a[kCrush] > 0.0f)
    {
        const int hold = 1 + (int)(a[kCrush] * a[kCrush] * 15.0f);
        if (--holdCount <= 0)
        {
            holdCount = hold;
            const float steps = exp2Approx(14.0f - a[kCrush] * 11.5f); // ~16k .. ~6 levels
            const float q = x * steps;
            held = (float)(int)(q + (q >= 0.0f ? 0.5f : -0.5f)) / steps;
        }
        x = held;
    }

    // Asymmetric stages create DC; remove it, then keep the result in range.
    x = dcBlock.hp(x);
    return clampf(x, -1.5f, 1.5f);
}

} // namespace fd
