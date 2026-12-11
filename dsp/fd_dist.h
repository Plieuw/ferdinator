// Ferdinator — per-instrument distortion chain.
// Six stages in a fixed order. The pad matrix sets each stage's intensity
// (0 = off, 1..4 = the four pad rows, subtle to maximum). Every instrument
// owns one chain, so processing one drum never touches another.
#pragma once

#include "fd_dsp.h"
#include "fd_drive.h"
#include "fd_mackie.h"

namespace fd
{

enum DistType : uint8_t
{
    kOverdrive = 0,
    kGain,
    kFold,
    kShape,
    kFm,
    kCrush,
    kDistTypeCount
};

constexpr int kDistLevels = 4; // pad rows

const char* distName(int type); // "DRIVE", "GAIN", ...

struct DistChain
{
    // Written by the UI thread (single bytes: atomic on Cortex-M).
    volatile uint8_t level[kDistTypeCount] = {};

    void reset();
    float process(float x);
    bool isIdle() const; // true when nothing is (or is still fading) on

  private:
    Smooth amt[kDistTypeCount];
    BossSD1 sd1;       // DRIVE stage: Boss SD-1 clipping amp, component model
    Tube12AX7 tube;    // TUBE stage: 12AX7 gain stage, component model
    uint8_t driveLevel = 1, tubeLevel = 1;
    MackieGain mackie; // GAIN stage: Mackie 1202 preamp + GAIN amp, component model
    uint8_t gainLevel = 1;
    OnePole envFollow;
    OnePole dcBlock;
    float fmPhase = 0.0f;
    float held = 0.0f;
    int holdCount = 0;
    bool configured = false;
};

} // namespace fd
