// Ferdinator — the eight synthesized drum voices.
// 909-inspired, not a circuit emulation. Each voice is a plain struct with
// trigger() (called from the audio thread at a step or a pad hit) and
// process() (one output sample, mono). No allocation, no virtuals.
#pragma once

#include "fd_dsp.h"

namespace fd
{

enum Instrument : uint8_t
{
    kKick = 0,
    kSnare,
    kHat,     // alt = open
    kClap,
    kRim,
    kTom,     // alt = high tom
    kCymbal,  // alt = crash (default ride)
    kPerc,    // alt = conga (default cowbell)
    kInstrumentCount
};

// Every voice exposes the same six 0..1 parameters, so the UI, p-locks and
// MIDI can treat them uniformly. Meaning per voice is in paramName().
enum Param : uint8_t
{
    kLevel = 0,
    kTune,
    kDecay,
    kTone,
    kSnap, // "character": pitch sweep, snappy, metal/noise balance ...
    kPan,
    kParamCount
};

const char* instrumentName(int inst);      // "KICK", "SNARE", ...
const char* paramName(int inst, int param); // "TUNE", "SNAPPY", ...
void defaultParams(int inst, float* p);    // fills kParamCount values

struct TriggerInfo
{
    float params[kParamCount];
    float velocity; // 0..1, accent already folded in
    bool alt;       // open hat / high tom / crash / conga
};

struct KickVoice
{
    float phase = 0, freq = 0, baseFreq = 50, sweep = 0, sweepCoef = 0, amp = 0, ampCoef = 0;
    float click = 0, clickCoef = 0, clickLevel = 0, gain = 0;
    OnePole clickHp;
    Noise noise;
    void trigger(const TriggerInfo& t);
    float process();
};

struct SnareVoice
{
    float ph1 = 0, ph2 = 0, f1 = 180, sweep = 0, sweepCoef = 0;
    float body = 0, bodyCoef = 0, nz = 0, nzCoef = 0, noiseLevel = 0, gain = 0;
    Svf nzFilter;
    Noise noise;
    void trigger(const TriggerInfo& t);
    float process();
};

// Bank of six detuned square oscillators: the classic metallic source.
struct MetalBank
{
    float phase[6] = {};
    float inc[6] = {};
    void setFreqs(const float* hz, float scale);
    inline float process()
    {
        float s = 0.0f;
        for (int i = 0; i < 6; i++)
        {
            phase[i] += inc[i];
            if (phase[i] >= 1.0f)
                phase[i] -= 1.0f;
            s += phase[i] < 0.5f ? 1.0f : -1.0f;
        }
        return s * (1.0f / 6.0f);
    }
};

struct HatVoice
{
    MetalBank metal;
    Svf bp;
    OnePole hp;
    Noise noise;
    float amp = 0, ampCoef = 0, noiseMix = 0, gain = 0;
    void trigger(const TriggerInfo& t);
    float process();
};

struct ClapVoice
{
    Svf bp;
    Noise noise;
    float burst = 0, burstCoef = 0, tail = 0, tailCoef = 0, gain = 0;
    int burstsLeft = 0, burstTimer = 0, burstSpacing = 0;
    void trigger(const TriggerInfo& t);
    float process();
};

struct RimVoice
{
    Svf res1, res2;
    OnePole hp;
    float amp = 0, ampCoef = 0, gain = 0;
    int kick = 0; // samples of excitation left
    void trigger(const TriggerInfo& t);
    float process();
};

struct TomVoice
{
    float phase = 0, baseFreq = 120, sweep = 0, sweepCoef = 0, amp = 0, ampCoef = 0;
    float nz = 0, nzCoef = 0, noiseLevel = 0, gain = 0;
    OnePole nzLp;
    Noise noise;
    void trigger(const TriggerInfo& t);
    float process();
};

struct CymbalVoice
{
    MetalBank metal;
    Svf bp;
    OnePole hp;
    Noise noise;
    float amp = 0, ampCoef = 0, bright = 0, brightCoef = 0, noiseMix = 0, gain = 0;
    void trigger(const TriggerInfo& t);
    float process();
};

struct PercVoice
{
    bool conga = false;
    float ph1 = 0, ph2 = 0, inc1 = 0, inc2 = 0, sweep = 0, sweepCoef = 0;
    float amp = 0, ampCoef = 0, fast = 0, fastCoef = 0, gain = 0;
    Svf bp;
    void trigger(const TriggerInfo& t);
    float process();
};

} // namespace fd
