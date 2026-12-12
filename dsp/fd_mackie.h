// Ferdinator — "GAIN" stage of the distortion matrix: the Mackie 1202-VLZ PRO
// line-input preamp and channel GAIN amp, component-level.
//
// From the 1202-VLZ PRO main board schematic (990-217-00 rev B, sheet 1), as
// modelled in Plieuw/nanohardcore dsp/mackie.c:
//   Q5/Q1 pair with TRIM R164 between the emitters, U7A/U7B servo (NJM2068 on
//   +-16 V) -> U11A difference amp (x0.511) -> GAIN R605/R565/R570/R555 on U40A.
//   An unbalanced line drives only one base, so the two legs reach the rails at
//   different levels: the two-step clipping knee of a driven Mackie channel.
//   Every op-amp output has a soft-knee rail clip ("chip" form: no ADAA, no
//   oversampling; the clips are cheap where the signal is linear).
// EQ and LO CUT are left out: this is the drive, not the whole strip.
#pragma once

#include <stdint.h>

namespace fd
{

struct MackieGain
{
    static void buildTables(); // once, outside the audio interrupt (Engine::init)
    void init();
    // level 1..4: TRIM and GAIN settings from "just touching the rails" to
    // "TRIM and GAIN fully up". 0 = bypass (caller skips process()).
    void setLevel(int level);
    // x: signal in "volts at LINE IN" (our +-1 full scale ~ +-1 V).
    // Returns the U40A output normalised so the rails are ~+-0.9.
    float process(float x);
    // Block form: x[] in place, wet/dry mix m0 + s*dm (clamped to 1).
    void run(float* x, int n, float m0, float dm);

  private:
    float rg = 1000.0f;  // TRIM: emitter resistance R151 + R164 part
    float rgInv = 0.001f;
    const float* table = nullptr; // the whole preamp as one transfer curve
    float g40 = 1.0f;    // U40A gain from the GAIN pot
    float out = 1.0f;    // normalisation
    int current = -1;
};

} // namespace fd
