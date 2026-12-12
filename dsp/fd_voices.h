// Ferdinator — the eight drum voices (TR-909 models, see Kit below).
// trigger() runs in the audio thread at a step or a pad hit, run() renders a
// run of mono samples (process() one sample, for tests). No allocation, no virtuals.
#pragma once

#include "fd_dsp.h"

#include "fd_chips.h"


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

// The kit: TR-909 models from Plieuw/nanohardcore (dsp/nh). The bass drum is
// component-level (TR-909 service notes, voicing board: ENV3/ENV1/ENV2 on C9/C8/C12
// with diode charge paths, IC13 integrator VCO + Schmitt, D10/D11 shaper, Q12 VCA,
// Q9 Sallen-Key attack); the snare is a simplified component model (two VCOs,
// diode shapers, transistor VCAs, noise paths); hats, clap, rim, toms, cymbals and
// cowbell are 909-style voicings of a shared metal/noise core.
// Conga (alternate sound of PERC): a pitched sine with a short sweep.
struct CongaVoice
{
    float ph = 0, inc = 0, sweep = 0, sweepCoef = 0, amp = 0, ampCoef = 0, gain = 0;
    void trigger(const TriggerInfo& t);
    float process();
    void run(float* out, int n);
};

// TR-909 hats and cymbals are samples: 6-bit ROMs clocked by an oscillator
// (TUNE on the cymbals changes that clock) and shaped by an analog VCA with
// its own decay, closed hat choking the open one. The firmware loads real
// 909 samples from the SD card into these slots; empty slots fall back to
// the synthesized voices.
enum SampleSlot : uint8_t
{
    kRomClosedHat = 0,
    kRomOpenHat,
    kRomRide,
    kRomCrash,
    kRomCount
};

struct SampleRom
{
    const int16_t* volatile data = nullptr;
    volatile uint32_t length = 0; // 0 = empty slot
    float rate = 1.0f;            // file rate / engine rate
};

struct SampleVoice
{
    // Playback like the 909's ROM counter: integer address + 16-bit fraction
    // (no float position, one int -> float conversion per sample).
    const SampleRom* rom = nullptr;
    uint32_t idx = 0, frac = 0, incI = 0, incF = 0;
    float amp = 0.0f, coef = 1.0f, lp = 0.0f, aLp = 1.0f;
    // tune: clock ratio; decay: VCA time to -60 dB; tone 0..1 (1 = open)
    void start(const SampleRom* r, float tune, float decaySeconds, float tone);
    float process();
    void run(float* out, int n, float gain);
};

struct Kit
{
    void init();
    void trigger(int inst, const TriggerInfo& t);
    float process(int inst); // one sample of one instrument
    void run(int inst, float* out, int n); // a run of samples (the engine's path)

    BD909 bd;
    SD909 sd;
    MetalBank metalHat, metalCym, metalBell; // own banks: hat/cymbal/bell tune independently
    HH909 hh;
    CLAP909 clap;
    RS909 rim;
    TOM909 tom;
    CYM909 cym;
    CB909 bell;
    CongaVoice conga;
    bool congaOn = false;
    float gain[kInstrumentCount] = {};

    SampleRom rom[kRomCount];
    SampleVoice hatRom, cymRom;
    bool hatFromRom = false, cymFromRom = false;
};

} // namespace fd
