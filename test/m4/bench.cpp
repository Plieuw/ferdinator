// Ferdinator DSP on a Cortex-M4F (QEMU mps2-an386, -icount): counts executed
// Thumb-2 instructions per sample with SysTick. Instruction counts, not
// cycles: flash wait states, FPU divide (14 cycles) and branches are not
// modelled, but the code is the real M4F build with the firmware flags.
#include "fd_engine.h"
#include <stdio.h>
using namespace fd;

static volatile uint32_t& SYST_CSR = *(volatile uint32_t*)0xE000E010;
static volatile uint32_t& SYST_RVR = *(volatile uint32_t*)0xE000E014;
static volatile uint32_t& SYST_CVR = *(volatile uint32_t*)0xE000E018;
static uint64_t ticks;

static inline uint32_t now() { return SYST_CVR; }

static Pattern pat;
static Engine eng;
static float L[kBlockSize], R[kBlockSize];

static void reset()
{
    eng.init(&pat);
}

static double cost(int inst, int blocks)
{
    uint64_t t = 0;
    int k = 0;
    for (int b = 0; b < blocks; b++)
    {
        if (inst >= 0 && b % 40 == 0)
            eng.trigger(inst, 1.0f, (k++) & 1);
        const uint32_t a = now();
        eng.render(L, R, kBlockSize);
        const uint32_t z = now();
        t += (a - z) & 0xFFFFFF;
    }
    return (double)t / (blocks * kBlockSize);
}

int main()
{
    SYST_RVR = 0xFFFFFF;
    SYST_CVR = 0;
    SYST_CSR = 5; // processor clock, no interrupt

    // calibration: a loop of known length (4 instructions per iteration)
    uint32_t a = now();
    uint32_t n = 100000;
    __asm volatile("1: subs %0, #1\n nop\n nop\n bne 1b" : "+r"(n));
    uint32_t z = now();
    const double perTick = 400000.0 / ((a - z) & 0xFFFFFF);
    printf("calibration: %.2f instructions per SysTick tick\n", perTick);
#define REPORT(name, v) printf("%-34s %7.0f instr/sample  (%4.1f%% of 180 MHz at 1 instr/cycle)\n", name, (v) * perTick, (v) * perTick * kSampleRate / 1.8e6)

#if __has_include("fd_chips.h")
    {
        // voice chips on their own
        static BD909 bd;
        bd909_init(&bd, kSampleRate);
        bd909_set(&bd, 0.5f, 0.5f, 0.5f, 0.8f);
        uint64_t t = 0;
        for (int b = 0; b < 200; b++)
        {
            if (b % 40 == 0)
                bd909_trigger(&bd, 1.0f);
            const uint32_t a0 = now();
            chip_bd_run(&bd, L, kBlockSize, 1.0f);
            t += (a0 - now()) & 0xFFFFFF;
        }
        REPORT("  chip_bd_run alone", (double)t / (200 * kBlockSize));
    }
#endif
    reset();
    REPORT("idle", cost(-1, 200));
    for (int i = 0; i < kInstrumentCount; i++)
    {
        reset();
        char nm[40];
        snprintf(nm, sizeof nm, "%s", instrumentName(i));
        REPORT(nm, cost(i, 400));
    }
    for (int d = 0; d < kDistTypeCount; d++)
    {
        reset();
        pat.tracks[0].dist[d] = 4;
        char nm[40];
        snprintf(nm, sizeof nm, "kick+%s", distName(d));
        REPORT(nm, cost(0, 400));
    }
    reset();
    pat.sherman[kShOn] = 1;
    REPORT("kick+sherman", cost(0, 400));
    reset();
    eng.play();
    REPORT("default groove", cost(-1, 1200));
    reset();
    for (int i = 0; i < kInstrumentCount; i++)
    {
        pat.tracks[i].euclidOn = 1;
        pat.tracks[i].euclidHits = 32;
        for (int d = 0; d < kDistTypeCount; d++)
            pat.tracks[i].dist[d] = (d == i % 6) ? 4 : 0;
        pat.tracks[i].dist[(i + 3) % 6] = 2;
    }
    {
        // the same groove in parts
        Pattern keep = pat;
        for (int i = 0; i < kInstrumentCount; i++)
            for (int d = 0; d < kDistTypeCount; d++)
                pat.tracks[i].dist[d] = 0;
        eng.play();
        REPORT("  8 voices dense, no dist/Sherman", cost(-1, 600));
        reset();
        pat = keep;
        eng.play();
        REPORT("  + 2 dist stages each", cost(-1, 600));
        reset();
        pat = keep;
    }
    pat.sherman[kShOn] = 1;
    eng.play();
    REPORT("worst case (8 voices+2 dist+Sherman)", cost(-1, 1200));
    return 0;
}
