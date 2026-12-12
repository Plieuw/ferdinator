// Ferdinator — Sherman Filterbank 2, "chip" form.
//
// The same signal path as Plieuw/nanohardcore dsp/nh/sherman.c (input level,
// tube-like overdrive with its OVER stage and rectifier at the top of INPUT,
// capacitor ADSR, two LTC1060-class state-variable filters, HARMONICS sync,
// serial/parallel, RESO law with clock-rate Q enhancement), but each block is
// computed once per audio sample instead of at every switched-capacitor clock
// edge: the filters are zero-delay state-variable filters at the audio rate,
// and the sampled-data character of the LTC1060 is kept where it is audible
// (clock below the sample rate, the bottom of the cutoff range) by holding the
// filter output at the clock rate, as the chip's sample-and-hold does.
// Cost: a few dozen operations per sample instead of up to 40 clock events.
#pragma once

#include <stdint.h>

namespace fd
{

struct ShermanChip
{
    // knobs, 0..1 unless noted (same meaning as sherman.c)
    float k_in = 0.333f;              // input -20..+40 dB, unity at 1/3
    float k_f1 = 0.75f, k_f2 = 0.70f; // cutoffs: 2 Hz * 2^(12.6 k)
    float k_r1 = 0.35f, k_r2 = 0.35f; // resonance
    int harm = 0;                     // 0 free, 1..11 = f2 = f1 / {1,1.5,2,3,4,5,6,7,8,9,16}
    float k_ser = 0.0f;               // 0 parallel .. 1 serial
    float k_env1 = 0.5f, k_env2 = 0.0f; // ADSR depth, bipolar, relative to FREQ
    float k_a = 0.0f, k_d = 0.35f, k_s = 0.0f, k_r = 0.3f;
    float fmax = 12000.0f;            // cutoff ceiling
    float k_bleed = 0.15f;            // clock feedthrough (the whine of low clocks)

    void init(float fs);
    void update(); // after knob changes (not per sample)
    void gate(bool on);
    float tick(float x); // x in volts (one sample of run())
    void run(float* x, int n); // in place, the engine's path
    static constexpr int kCtl = 8; // control-rate divider (envelope, glide, coefficients)

  private:
    struct Filter
    {
        float s1 = 0.0f, s2 = 0.0f; // TPT integrator states
        float g = 0.1f, damp = 1.0f;
        float k = 1.0f, a1 = 1.0f, fclk = 0.0f, bleedAmp = 0.0f; // per-update coefficients
        float held = 0.0f, ph = 0.0f; // sample-and-hold at the clock rate
        float bleed = 0.0f;           // clock feedthrough at the output
        float y = 0.0f;
    };
    void controlTick();
    int ctlLeft = 0;
    void coefs(Filter& f, float fc, float damp);
    float modFc(float knob, float depth) const;

    Filter f1, f2;
    float fs = 44117.6f, dt = 1.0f / 44117.6f;
    float inG = 1.0f, inK = -1.0f;
    float lfTop = 13.55f;
    float env = 0.0f;
    int envStage = 0;
    bool gateOn = false;
    float aAtt = 0.0f, aDec = 0.0f, aRel = 0.0f;
    float damp1 = 1.0f, damp2 = 1.0f;
    float fc1 = 1000.0f, fc2 = 1000.0f;
    float smF1 = 0.75f, smF2 = 0.7f, aSm = 0.0f;
    bool smInit = false;
    float rectDc = 0.0f, aRdc = 0.0f;
    float dcX = 0.0f, dcY = 0.0f, aDc = 0.0f;
};

} // namespace fd
