#include "fd_voices.h"

namespace fd
{

namespace
{
const char* const kInstrumentNames[kInstrumentCount] = {
    "KICK", "SNARE", "HIHAT", "CLAP", "RIM", "TOMS", "CYMBAL", "PERC",
};

const char* const kParamNames[kInstrumentCount][kParamCount] = {
    { "LEVEL", "TUNE", "DECAY", "CLICK", "SWEEP", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "SNAPPY", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "NOISE", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "SPREAD", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "CLICK", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "NOISE", "SWEEP", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "NOISE", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "BITE", "PAN" },
};

const float kDefaults[kInstrumentCount][kParamCount] = {
    // level tune  decay tone  snap  pan
    { 0.90f, 0.35f, 0.55f, 0.45f, 0.50f, 0.50f }, // kick
    { 0.80f, 0.45f, 0.40f, 0.55f, 0.55f, 0.48f }, // snare
    { 0.60f, 0.50f, 0.35f, 0.55f, 0.30f, 0.60f }, // hat
    { 0.75f, 0.50f, 0.45f, 0.50f, 0.50f, 0.45f }, // clap
    { 0.65f, 0.50f, 0.35f, 0.50f, 0.50f, 0.40f }, // rim
    { 0.75f, 0.40f, 0.50f, 0.30f, 0.50f, 0.55f }, // toms
    { 0.55f, 0.50f, 0.55f, 0.50f, 0.35f, 0.62f }, // cymbal
    { 0.65f, 0.50f, 0.40f, 0.50f, 0.50f, 0.38f }, // perc
};

// The well-known metallic ratio set (Hz), and a brighter variant for cymbals.
const float kHatFreqs[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
const float kCymFreqs[6] = { 263.0f, 400.0f, 421.0f, 474.0f, 587.0f, 845.0f };

inline float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

// Exponential map of a 0..1 knob onto [lo, hi].
inline float expMap(float t, float lo, float hi)
{
    // lo * (hi/lo)^t, with log2 of the ratio precomputed per call site cheaply enough
    float ratio = hi / lo;
    // log2(ratio) via exponent bits + small polynomial is overkill; triggers are rare.
    float l = 0.0f;
    while (ratio >= 2.0f)
    {
        ratio *= 0.5f;
        l += 1.0f;
    }
    // ratio now in [1,2): log2 approx
    const float m = ratio - 1.0f;
    l += m * (1.4425f - m * (0.7213f - m * 0.2787f));
    return lo * exp2Approx(l * t);
}
} // namespace

const char* instrumentName(int inst)
{
    return (inst >= 0 && inst < kInstrumentCount) ? kInstrumentNames[inst] : "?";
}

const char* paramName(int inst, int param)
{
    if (inst < 0 || inst >= kInstrumentCount || param < 0 || param >= kParamCount)
        return "?";
    return kParamNames[inst][param];
}

void defaultParams(int inst, float* p)
{
    for (int i = 0; i < kParamCount; i++)
        p[i] = kDefaults[(inst >= 0 && inst < kInstrumentCount) ? inst : 0][i];
}

static inline float voiceGain(const TriggerInfo& t)
{
    // Level knob is mixed in by the engine; here only velocity shapes the hit.
    return 0.25f + 0.75f * t.velocity;
}

// ---------------------------------------------------------------- Kick
void KickVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    baseFreq = expMap(p[kTune], 38.0f, 78.0f);
    sweep = 1.0f + p[kSnap] * 5.0f + t.velocity * 0.6f; // pitch starts N times higher
    sweepCoef = decayCoef(0.012f + (1.0f - p[kSnap]) * 0.03f);
    amp = 1.0f;
    ampCoef = decayCoef(expMap(p[kDecay], 0.12f, 1.6f));
    click = 1.0f;
    clickCoef = decayCoef(0.004f);
    clickLevel = p[kTone] * 0.7f;
    clickHp.setCutoff(1800.0f);
    gain = voiceGain(t);
    phase = 0.25f; // start at the sine peak: punchy, like the real thing's discharge
}

float KickVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    const float bend = (sweep - 1.0f);
    freq = baseFreq * (1.0f + bend);
    sweep = 1.0f + bend * sweepCoef;
    phase += freq * kInvSampleRate;
    if (phase >= 1.0f)
        phase -= 1.0f;
    // Slightly squashed sine: rounder, more "analog" body.
    const float body = softClip(sinPhase(phase) * 1.6f) * 1.08f;
    const float c = clickHp.hp(noise.next()) * click * clickLevel;
    const float out = (body * amp + c) * gain;
    amp *= ampCoef;
    click *= clickCoef;
    return out;
}

// ---------------------------------------------------------------- Snare
void SnareVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    f1 = expMap(p[kTune], 150.0f, 280.0f);
    sweep = 0.35f;
    sweepCoef = decayCoef(0.03f);
    body = 1.0f;
    bodyCoef = decayCoef(0.09f + 0.1f * (1.0f - p[kTune]));
    nz = 1.0f;
    nzCoef = decayCoef(expMap(p[kDecay], 0.07f, 0.5f));
    noiseLevel = 0.25f + p[kSnap] * 0.9f;
    nzFilter.set(expMap(p[kTone], 1800.0f, 9500.0f), 0.8f);
    gain = voiceGain(t);
    ph1 = ph2 = 0.0f;
}

float SnareVoice::process()
{
    if (body < 0.00002f && nz < 0.00002f)
        return 0.0f;
    const float bend = 1.0f + sweep;
    sweep *= sweepCoef;
    ph1 += f1 * bend * kInvSampleRate;
    ph2 += f1 * 1.62f * bend * kInvSampleRate;
    if (ph1 >= 1.0f)
        ph1 -= 1.0f;
    if (ph2 >= 1.0f)
        ph2 -= 1.0f;
    const float tone = (sinPhase(ph1) * 0.65f + sinPhase(ph2) * 0.35f) * body;
    float lp, bp, hp;
    nzFilter.process(noise.next(), lp, bp, hp);
    const float n = (hp * 0.7f + bp * 0.6f) * nz * noiseLevel;
    body *= bodyCoef;
    nz *= nzCoef;
    return (tone * 0.8f + n) * gain;
}

// ---------------------------------------------------------------- Metal
void MetalBank::setFreqs(const float* hz, float scale)
{
    for (int i = 0; i < 6; i++)
        inc[i] = hz[i] * scale * kInvSampleRate;
}

// ---------------------------------------------------------------- Hi-hat
void HatVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    metal.setFreqs(kHatFreqs, expMap(p[kTune], 0.75f, 1.5f));
    bp.set(expMap(p[kTone], 6000.0f, 12500.0f), 1.1f);
    hp.setCutoff(6500.0f);
    const float d = p[kDecay];
    ampCoef = decayCoef(t.alt ? expMap(d, 0.18f, 1.1f) : expMap(d, 0.025f, 0.16f));
    amp = 1.0f;
    noiseMix = p[kSnap];
    gain = voiceGain(t) * 9.0f; // the 9 kHz band holds little of the squares' energy
}

float HatVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    const float src = metal.process() * (1.0f - noiseMix) + noise.next() * noiseMix;
    float lp, bpo, hpo;
    bp.process(src, lp, bpo, hpo);
    const float out = hp.hp(bpo) * amp * gain;
    amp *= ampCoef;
    return out;
}

// ---------------------------------------------------------------- Clap
void ClapVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    bp.set(expMap(p[kTune], 800.0f, 1900.0f), 1.6f + p[kTone] * 2.0f);
    burstSpacing = (int)(expMap(p[kSnap], 0.005f, 0.016f) * kSampleRate);
    burstsLeft = 3;
    burstTimer = burstSpacing;
    burst = 1.0f;
    burstCoef = decayCoef(0.022f);
    tail = 0.0f;
    tailCoef = decayCoef(expMap(p[kDecay], 0.12f, 0.7f));
    gain = voiceGain(t) * 1.8f;
}

float ClapVoice::process()
{
    if (burstsLeft == 0 && burst < 0.00002f && tail < 0.00002f)
        return 0.0f;
    if (burstsLeft > 0 && --burstTimer <= 0)
    {
        burstsLeft--;
        burst = 1.0f;
        burstTimer = burstSpacing;
        if (burstsLeft == 0)
            tail = 0.7f; // last burst hands over to the reverberant tail
    }
    float lp, bpo, hp;
    bp.process(noise.next(), lp, bpo, hp);
    const float env = burst > tail ? burst : tail;
    burst *= burstCoef;
    tail *= tailCoef;
    return bpo * env * gain;
}

// ---------------------------------------------------------------- Rim
void RimVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    const float s = expMap(p[kTune], 0.75f, 1.4f);
    res1.set(480.0f * s, 18.0f);
    res2.set(1720.0f * s, 22.0f);
    hp.setCutoff(lerp(200.0f, 1200.0f, p[kTone]));
    amp = 1.0f;
    ampCoef = decayCoef(expMap(p[kDecay], 0.02f, 0.12f));
    kick = 2 + (int)(p[kSnap] * 10.0f);
    gain = voiceGain(t) * 2.2f;
    res1.reset();
    res2.reset();
}

float RimVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    const float x = kick > 0 ? 1.0f : 0.0f;
    if (kick > 0)
        kick--;
    float lp, b1, b2, hpo;
    res1.process(x, lp, b1, hpo);
    res2.process(x, lp, b2, hpo);
    const float out = hp.hp(b1 * 0.6f + b2 * 0.8f) * amp * gain;
    amp *= ampCoef;
    return softClip(out);
}

// ---------------------------------------------------------------- Toms
void TomVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    baseFreq = expMap(p[kTune], 75.0f, 230.0f) * (t.alt ? 1.5f : 1.0f);
    sweep = 0.3f + p[kSnap] * 1.2f;
    sweepCoef = decayCoef(0.06f);
    amp = 1.0f;
    ampCoef = decayCoef(expMap(p[kDecay], 0.15f, 1.0f));
    nz = 1.0f;
    nzCoef = decayCoef(0.03f);
    noiseLevel = p[kTone] * 0.5f;
    nzLp.setCutoff(baseFreq * 8.0f);
    gain = voiceGain(t);
    phase = 0.0f;
}

float TomVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    phase += baseFreq * (1.0f + sweep) * kInvSampleRate;
    sweep *= sweepCoef;
    if (phase >= 1.0f)
        phase -= 1.0f;
    const float out = (sinPhase(phase) * amp + nzLp.lp(noise.next()) * nz * noiseLevel) * gain;
    amp *= ampCoef;
    nz *= nzCoef;
    return out;
}

// ---------------------------------------------------------------- Cymbal
void CymbalVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    metal.setFreqs(kCymFreqs, expMap(p[kTune], 0.8f, 1.35f) * (t.alt ? 1.12f : 1.0f));
    bp.set(expMap(p[kTone], 5000.0f, 11000.0f), t.alt ? 0.7f : 1.3f);
    hp.setCutoff(4200.0f);
    const float d = p[kDecay];
    ampCoef = decayCoef(t.alt ? expMap(d, 0.8f, 3.2f) : expMap(d, 0.5f, 2.2f));
    amp = 1.0f;
    bright = 1.0f;
    brightCoef = decayCoef(0.15f);
    noiseMix = p[kSnap] * (t.alt ? 1.0f : 0.6f);
    gain = voiceGain(t) * 6.0f;
}

float CymbalVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    const float src = metal.process() * (1.0f - noiseMix * 0.7f) + noise.next() * noiseMix;
    float lp, bpo, hpo;
    bp.process(src, lp, bpo, hpo);
    // Bright attack fades towards the band-passed body.
    const float shaped = bpo + hpo * 0.35f * bright;
    const float out = hp.hp(shaped) * amp * gain;
    amp *= ampCoef;
    bright *= brightCoef;
    return out;
}

// ---------------------------------------------------------------- Perc
void PercVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    conga = t.alt;
    const float s = expMap(p[kTune], 0.7f, 1.45f);
    if (conga)
    {
        inc1 = 230.0f * s * kInvSampleRate;
        sweep = 0.25f + p[kSnap] * 0.6f;
        sweepCoef = decayCoef(0.025f);
        ampCoef = decayCoef(expMap(p[kDecay], 0.08f, 0.5f));
        bp.set(800.0f, 0.7f);
    }
    else
    {
        inc1 = 540.0f * s * kInvSampleRate;
        inc2 = 800.0f * s * kInvSampleRate;
        ampCoef = decayCoef(expMap(p[kDecay], 0.12f, 0.8f));
        bp.set(expMap(p[kTone], 1500.0f, 4200.0f), 2.0f + p[kSnap] * 4.0f);
    }
    fast = 1.0f;
    fastCoef = decayCoef(0.02f);
    amp = 1.0f;
    gain = voiceGain(t) * (conga ? 1.0f : 1.6f);
    ph1 = ph2 = 0.0f;
}

float PercVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    float out;
    if (conga)
    {
        ph1 += inc1 * (1.0f + sweep);
        sweep *= sweepCoef;
        if (ph1 >= 1.0f)
            ph1 -= 1.0f;
        out = sinPhase(ph1);
    }
    else
    {
        ph1 += inc1;
        ph2 += inc2;
        if (ph1 >= 1.0f)
            ph1 -= 1.0f;
        if (ph2 >= 1.0f)
            ph2 -= 1.0f;
        const float sq = (ph1 < 0.5f ? 0.5f : -0.5f) + (ph2 < 0.5f ? 0.5f : -0.5f);
        float lp, bpo, hp;
        bp.process(sq, lp, bpo, hp);
        out = bpo;
    }
    // Two-stage envelope: quick drop then longer ring, like the cowbell circuit.
    const float env = amp * (0.45f + 0.55f * fast);
    amp *= ampCoef;
    fast *= fastCoef;
    return out * env * gain;
}

} // namespace fd
