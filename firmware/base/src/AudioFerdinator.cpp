#include "AudioFerdinator.h"

#include "cr_section_macros.h"

fd::Engine ferdEngine; // per-sample state: internal SRAM

// Touched once per sixteenth: external SDRAM keeps it out of the small internal RAM.
__NOINIT(EXTERNAL_RAM) static fd::Pattern ferdPattern;

namespace
{
volatile bool ready = false;
volatile uint16_t lastLoad = 0;
volatile uint16_t peakLoad = 0;

volatile uint32_t* const kDemcr = (volatile uint32_t*)0xE000EDFC;
volatile uint32_t* const kDwtCtrl = (volatile uint32_t*)0xE0001000;
volatile uint32_t* const kDwtCyccnt = (volatile uint32_t*)0xE0001004;

constexpr float kCpuHz = 180000000.0f;
} // namespace

void ferdAudioInit()
{
    *kDemcr |= (1u << 24); // TRCENA
    *kDwtCtrl |= 1u;       // CYCCNTENA
    ferdEngine.init(&ferdPattern);
    ready = true;
}

void ferdAudioRender(int16_t* left, int16_t* right, int length)
{
    if (!ready || ferdEngine.isIdle())
    {
        for (int i = 0; i < length; i++)
            left[i] = right[i] = 0;
        lastLoad = 0;
        return;
    }

    const uint32_t start = *kDwtCyccnt;
    float l[fd::kBlockSize];
    float r[fd::kBlockSize];
    int done = 0;
    while (done < length)
    {
        const int n = (length - done) < fd::kBlockSize ? (length - done) : fd::kBlockSize;
        ferdEngine.render(l, r, n);
        for (int i = 0; i < n; i++)
        {
            left[done + i] = (int16_t)(l[i] * 32767.0f);
            right[done + i] = (int16_t)(r[i] * 32767.0f);
        }
        done += n;
    }
    const uint32_t cycles = *kDwtCyccnt - start;
    const float budget = kCpuHz * (float)length / fd::kSampleRate;
    const uint16_t load = (uint16_t)((float)cycles * 1000.0f / budget);
    lastLoad = load;
    if (load > peakLoad)
        peakLoad = load;
}

uint16_t ferdLoadPermille()
{
    return lastLoad;
}
uint16_t ferdPeakLoadPermille()
{
    return peakLoad;
}
void ferdResetPeakLoad()
{
    peakLoad = 0;
}
