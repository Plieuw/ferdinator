#include "fd_voices.h"

namespace fd
{

namespace
{
const char* const kInstrumentNames[kInstrumentCount] = {
    "KICK", "SNARE", "HIHAT", "CLAP", "RIM", "TOMS", "CYMBAL", "PERC",
};

const char* const kParamNames[kInstrumentCount][kParamCount] = {
    { "LEVEL", "TUNE", "DECAY", "ATTACK", "DEPTH", "PAN" }, // 909 BD: TUNE DECAY ATTACK + sweep depth
    { "LEVEL", "TUNE", "TONE", "-", "SNAPPY", "PAN" },      // 909 SD: TUNE TONE SNAPPY
    { "LEVEL", "TUNE", "DECAY", "TONE", "-", "PAN" },
    { "LEVEL", "-", "DECAY", "TONE", "DENSITY", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "TONE", "-", "PAN" },
    { "LEVEL", "TUNE", "DECAY", "LOW/MID", "-", "PAN" },    // ALT = high tom
    { "LEVEL", "TUNE", "DECAY", "TONE", "-", "PAN" },       // ride, ALT = crash
    { "LEVEL", "TUNE", "DECAY", "TONE", "SWEEP", "PAN" },   // cowbell, ALT = conga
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

// Model output (volts at the voice output) -> about +-0.7 full scale. CAL,
// measured with test/host_test (defaults, accent 1).
const float kOutGain[kInstrumentCount] = { 0.63f, 0.51f, 0.61f, 1.0f, 0.87f, 1.0f, 1.5f, 0.83f };

// Samples arrive at about full scale.
// Cymbal: a hit above this velocity (1.0 = 127) plays the crash.
constexpr float kCrashVelocity = 1.0f;

constexpr float kRomGain = 2.2f; // CAL: with the 909 samples, hats sit a little under the kick

inline float accentOf(const TriggerInfo& t)
{
    // Velocity drives the 909 accent bus; above ~0.5 it starts to open up.
    return clampf((t.velocity - 0.4f) * 1.1f, 0.0f, 1.0f);
}

inline float levelOf(const TriggerInfo& t)
{
    return 0.45f + 0.55f * clampf(t.velocity, 0.0f, 1.0f);
}

void Kit::init()
{
    const float fs = kSampleRate;
    bd909_init(&bd, fs);
    sd909_init(&sd, nullptr, fs);
    metal_init(&metalHat, fs);
    metal_init(&metalCym, fs);
    metal_init(&metalBell, fs);
    hh909_init(&hh, &metalHat, fs);
    clap909_init(&clap, nullptr, fs);
    rs909_init(&rim, fs);
    tom909_init(&tom, nullptr, fs);
    cym909_init(&cym, &metalCym, fs);
    cb909_init(&bell, &metalBell, fs);
    congaOn = false;
    hatFromRom = cymFromRom = false;
}

void Kit::trigger(int inst, const TriggerInfo& t)
{
    const float* p = t.params;
    const float acc = accentOf(t);
    gain[inst] = kOutGain[inst] * levelOf(t);
    switch (inst)
    {
    case kKick:
        bd.k_depth = (p[kSnap] - 0.5f) * 2.0f; // 0.5 = stock sweep
        bd909_set(&bd, p[kTune], p[kDecay], p[kTone], 1.0f);
        bd909_trigger(&bd, acc);
        break;
    case kSnare:
        sd909_set(&sd, p[kTune], p[kDecay], p[kSnap], 1.0f);
        sd909_trigger(&sd, acc);
        break;
    case kHat:
    {
        const SampleRom& r = rom[t.alt ? kRomOpenHat : kRomClosedHat];
        hatFromRom = r.length > 0;
        if (hatFromRom)
        {
            // 909: one VCA, closed decay short, open decay on the knob; a new hit
            // restarts the voice, so a closed hat chokes a ringing open hat.
            const float decay = t.alt ? expMap(p[kDecay], 0.12f, 2.0f) : expMap(p[kDecay], 0.03f, 0.5f);
            hatRom.start(&r, expMap(p[kTune], 0.8f, 1.25f), decay, p[kTone]);
            gain[inst] = kRomGain * levelOf(t) * (0.75f + 0.25f * acc);
        }
        else
        {
            hh909_set(&hh, p[kTune], p[kDecay], p[kTone], 1.0f);
            if (t.alt)
                hh909_trigger_open(&hh, acc);
            else
                hh909_trigger_closed(&hh, acc);
        }
        break;
    }
    case kClap:
        clap909_set(&clap, p[kTone], p[kDecay], p[kSnap], 1.0f);
        clap909_trigger(&clap, acc);
        break;
    case kRim:
        rs909_set(&rim, p[kTune], p[kTone], p[kDecay], 1.0f);
        rs909_trigger(&rim, acc);
        break;
    case kTom:
    {
        const int which = t.alt ? 2 : (p[kTone] < 0.5f ? 0 : 1);
        tom909_set(&tom, which, p[kTune], p[kDecay], 1.0f);
        tom909_trigger(&tom, which, acc);
        break;
    }
    case kCymbal:
    {
        // Ride by default; the crash on ALT, or when the hit goes above full
        // velocity, which only an accented step at high velocity can reach.
        const bool crash = t.alt || t.velocity > kCrashVelocity;
        const SampleRom& r = rom[crash ? kRomCrash : kRomRide];
        cymFromRom = r.length > 0;
        if (cymFromRom)
        {
            const float decay = crash ? expMap(p[kDecay], 0.4f, 4.0f) : expMap(p[kDecay], 0.3f, 3.0f);
            cymRom.start(&r, expMap(p[kTune], 0.75f, 1.3f), decay, p[kTone]);
            gain[inst] = kRomGain * levelOf(t) * (0.75f + 0.25f * acc);
        }
        else
        {
            cym909_set(&cym, p[kTune], p[kDecay], p[kTone], 1.0f);
            if (crash)
                cym909_trigger_crash(&cym, acc);
            else
                cym909_trigger_ride(&cym, acc);
        }
        break;
    }
    case kPerc:
        congaOn = t.alt;
        if (t.alt)
            conga.trigger(t);
        else
        {
            cb909_set(&bell, p[kTune], p[kDecay], p[kTone], 1.0f);
            cb909_trigger(&bell, acc);
        }
        break;
    }
}

float Kit::process(int inst)
{
    switch (inst)
    {
    case kKick: return bd909_tick(&bd) * gain[inst];
    case kSnare: return sd909_tick(&sd) * gain[inst];
    case kHat:
        if (hatFromRom)
            return hatRom.process() * gain[inst];
        metal_tick(&metalHat);
        return hh909_tick(&hh) * gain[inst];
    case kClap: return clap909_tick(&clap) * gain[inst];
    case kRim: return rs909_tick(&rim) * gain[inst];
    case kTom: return tom909_tick(&tom) * gain[inst];
    case kCymbal:
        if (cymFromRom)
            return cymRom.process() * gain[inst];
        metal_tick(&metalCym);
        return cym909_tick(&cym) * gain[inst];
    case kPerc:
        if (congaOn)
            return conga.process();
        metal_tick(&metalBell);
        return cb909_tick(&bell) * gain[inst];
    }
    return 0.0f;
}

void SampleVoice::start(const SampleRom* r, float tune, float decaySeconds, float tone)
{
    rom = r;
    pos = 0.0f;
    inc = r->rate * tune;
    amp = 1.0f;
    coef = decayCoef(decaySeconds);
    lp = 0.0f;
    // TONE: open from the middle up (the sample as recorded); below the middle
    // a one-pole low-pass closes from 18 kHz down to 3 kHz.
    if (tone >= 0.5f)
        aLp = 1.0f;
    else
    {
        const float hz = expMap(tone * 2.0f, 3000.0f, 18000.0f);
        aLp = 1.0f - exp2Approx(-kTwoPi * hz * kInvSampleRate * 1.44269504f);
    }
}

float SampleVoice::process()
{
    if (rom == nullptr)
        return 0.0f;
    const int16_t* d = rom->data;
    const uint32_t len = rom->length;
    if (d == nullptr || amp < 0.00002f)
        return 0.0f;
    const uint32_t i = (uint32_t)pos;
    if (i + 1 >= len)
    {
        amp = 0.0f;
        return 0.0f;
    }
    const float frac = pos - (float)i;
    const float x = ((float)d[i] + ((float)d[i + 1] - (float)d[i]) * frac) * (1.0f / 32768.0f);
    pos += inc;
    lp += aLp * (x - lp);
    const float y = lp * amp;
    amp *= coef;
    return y;
}

void CongaVoice::trigger(const TriggerInfo& t)
{
    const float* p = t.params;
    inc = 230.0f * expMap(p[kTune], 0.7f, 1.45f) * kInvSampleRate;
    sweep = 0.25f + p[kSnap] * 0.6f;
    sweepCoef = decayCoef(0.025f);
    ampCoef = decayCoef(expMap(p[kDecay], 0.08f, 0.5f));
    amp = 1.0f;
    gain = 0.25f + 0.75f * clampf(t.velocity, 0.0f, 1.5f);
    ph = 0.0f;
}

float CongaVoice::process()
{
    if (amp < 0.00002f)
        return 0.0f;
    ph += inc * (1.0f + sweep);
    sweep *= sweepCoef;
    if (ph >= 1.0f)
        ph -= 1.0f;
    const float out = sinPhase(ph) * amp * gain * 0.7f;
    amp *= ampCoef;
    return out;
}

} // namespace fd
