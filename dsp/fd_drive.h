// Ferdinator — component models for two stages of the distortion matrix.
//
// BossSD1: the clipping stage of a Boss SD-1 Super OverDrive.
//   IC1a non-inverting amp: gain leg 4.7k + 0.047uF to ground (bass stays at
//   unity, ~720 Hz corner: the mid hump), feedback DRIVE 1M(A) || 51 pF ||
//   asymmetric clipping diodes in the loop (two 1SS133 in series one way, one
//   the other way: the SD-1's even harmonics). Ideal op-amp, trapezoidal
//   capacitor companions; "chip" form: the diode/DRIVE feedback is solved once
//   at start-up into a table over the log of the loop current (the 51 pF becomes
//   a one-pole on that current), so a sample costs a table look-up instead of a
//   Newton solve. Soft swing limit at the 9 V rails. TONE is a one-pole low-pass at a fixed
//   middle position (values ASSUMED, not from a schematic).
//
// BossOD1: the Boss OD-1 OverDrive, the SD-1's predecessor with the same
//   clipping amp (asymmetric diodes in the loop of a non-inverting op-amp), but
//   on an RC3403A quad op-amp: its class-B output stage adds a little crossover
//   distortion around zero, it has no TONE control, only a fixed low-pass after
//   the clipper. Component values of the OD-1 that differ from the SD-1 are
//   ASSUMED (gain leg, output filter); treat it as an informed approximation.
#pragma once

#include <stdint.h>

namespace fd
{

struct BossDrive
{
    enum Model : uint8_t
    {
        kSD1,
        kOD1
    };
    static void buildTables(); // once, outside the audio interrupt (Engine::init)
    void init(Model m);
    void setLevel(int level); // 1..4: DRIVE pot from low to fully up
    float process(float x);   // x: +-1 full scale = +-1 V into the pedal
    // Block form (the engine's path): x[] in place, wet/dry mix m0 + s*dm
    // (clamped to 1), state in registers for the whole run.
    void run(float* x, int n, float m0, float dm);

  private:
    Model model = kSD1;
    float rf = 100e3f;  // DRIVE pot + fixed part
    float gl = 0.0f;    // gain-leg capacitor history
    float il = 0.0f;
    float iF = 0.0f;    // loop current after the 51 pF pole
    float aF = 1.0f;
    float legInv = 0.0f; // 1 / (R_leg + T/2C): the gain-leg solve without a division
    const float* table = nullptr;
    float tone = 0.0f;  // output low-pass state
    float aTone = 0.5f;
    float inScale = 0.5f;
    float outScale = 1.0f;
    int current = -1;
};

} // namespace fd
