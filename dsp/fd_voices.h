// Ferdinator — the eight drum voices (TR-909 models, see Kit below).
// trigger() runs in the audio thread at a step or a pad hit, process() gives
// one mono sample. No allocation, no virtuals.
#pragma once

#include "fd_dsp.h"

extern "C"
{
#include "nh/bd909.h"
#include "nh/cb909.h"
#include "nh/clap909.h"
#include "nh/cym909.h"
#include "nh/hh909.h"
#include "nh/metal909.h"
#include "nh/rs909.h"
#include "nh/sd909.h"
#include "nh/tom909.h"
}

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
};

struct Kit
{
    void init();
    void trigger(int inst, const TriggerInfo& t);
    float process(int inst); // one sample of one instrument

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
};

} // namespace fd
