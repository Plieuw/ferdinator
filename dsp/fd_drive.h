// Ferdinator — component models for two stages of the distortion matrix.
//
// BossSD1: the clipping stage of a Boss SD-1 Super OverDrive.
//   IC1a non-inverting amp: gain leg 4.7k + 0.047uF to ground (bass stays at
//   unity, ~720 Hz corner: the mid hump), feedback DRIVE 1M(A) || 51 pF ||
//   asymmetric clipping diodes in the loop (two 1SS133 in series one way, one
//   the other way: the SD-1's even harmonics). Ideal op-amp, trapezoidal
//   capacitor companions, Newton on the feedback voltage every sample, soft
//   swing limit at the 9 V rails. TONE is a one-pole low-pass at a fixed
//   middle position (values ASSUMED, not from a schematic).
//
// Tube12AX7: a 12AX7 common-cathode gain stage, B+ 250 V, Ra 100k, Rk 1.5k
//   bypassed by 22 uF (fixed bias), Koren triode model (mu 100, ex 1.4,
//   kg1 1060, kp 600, kvb 300). The load line is solved once at init into a
//   table Vp(Vgk), so per sample it is an interpolation. Grid conduction above
//   0 V through the 68k grid stopper is approximated by a soft clamp
//   (SIMPLIFIED). Miller capacitance is left out.
#pragma once

#include <stdint.h>

namespace fd
{

// Solves the 12AX7 load line into a table. Call once outside the audio interrupt
// (Engine::init does); it takes a moment in double precision.
void driveInitTables();

struct BossSD1
{
    void init();
    void setLevel(int level); // 1..4: DRIVE pot from low to fully up
    float process(float x);   // x: +-1 full scale = +-1 V into the pedal

  private:
    float rf = 100e3f;  // DRIVE pot + fixed part
    float gl = 0.0f;    // gain-leg capacitor history
    float il = 0.0f;
    float vd = 0.0f;    // feedback voltage (out - in-)
    float ic = 0.0f;    // 51 pF current history
    float tone = 0.0f;  // tone low-pass state
    float aTone = 0.5f;
    float inScale = 0.5f;
    float outScale = 1.0f;
    int current = -1;
};

struct Tube12AX7
{
    void init();
    void setLevel(int level); // 1..4: signal at the grid from small to hard
    float process(float x);

  private:
    float gin = 1.0f;   // volts at the grid per full scale
    float norm = 0.01f; // plate swing -> full scale
    float dc = 0.0f;    // output coupling (C 22n into 1M) state
    float dcx = 0.0f;
    int current = -1;
};

} // namespace fd
