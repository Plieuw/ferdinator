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
    // Processes a block in place, stage by stage; amounts glide per block.
    void processBlock(float* x, int n);
    bool isIdle() const; // true when nothing is (or is still fading) on

  private:
    Smooth amt[kDistTypeCount];
    BossDrive sd1;     // column 1: Boss SD-1 clipping amp, component model
    BossDrive od1;     // column 4: Boss OD-1 clipping amp, component model
    uint8_t driveLevel = 1, odLevel = 1;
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
