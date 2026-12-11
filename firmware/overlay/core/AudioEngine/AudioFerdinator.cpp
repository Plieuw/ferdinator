#include "AudioFerdinator.h"

#include "AudioOutput.h"
#include "cr_section_macros.h"

AudioFerdinator ferdAudio;
fd::Engine ferdEngine; // per-sample state: internal SRAM

// The pattern is touched once per sixteenth: external SDRAM is fine and keeps
// ~9.6 KB out of the scarce internal RAM.
__NOINIT(EXTERNAL_RAM) static fd::Pattern ferdPattern;

namespace
{
AudioConnection* ferdConnections[2] = { nullptr, nullptr };

// Cortex-M4 DWT cycle counter (not enabled by the Teensy core).
volatile uint32_t* const kDemcr = (volatile uint32_t*)0xE000EDFC;
volatile uint32_t* const kDwtCtrl = (volatile uint32_t*)0xE0001000;
volatile uint32_t* const kDwtCyccnt = (volatile uint32_t*)0xE0001004;

// Cycles available per block: F_CPU * block / sample rate.
constexpr float kCyclesPerBlock = 180000000.0f * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE_EXACT;
} // namespace

void ferdinatorAudioInit(AudioStream* finalMixerLeft, AudioStream* finalMixerRight)
{
    *kDemcr |= (1u << 24); // TRCENA
    *kDwtCtrl |= 1u;       // CYCCNTENA

    ferdEngine.init(&ferdPattern);

    if (ferdConnections[0] == nullptr)
    {
        ferdConnections[0] = new AudioConnection(
          &ferdAudio, 0, finalMixerLeft, AudioOutput::FinalMixInputs::kNesEmulatorSound);
        ferdConnections[1] = new AudioConnection(
          &ferdAudio, 1, finalMixerRight, AudioOutput::FinalMixInputs::kNesEmulatorSound);
    }
}

void AudioFerdinator::update()
{
    if (ferdEngine.isIdle())
    {
        lastLoad = 0;
        return; // no blocks: the mixer treats a missing input as silence
    }

    const uint32_t start = *kDwtCyccnt;

    audio_block_t* left = allocate();
    if (left == nullptr)
        return;
    audio_block_t* right = allocate();
    if (right == nullptr)
    {
        release(left);
        return;
    }

    float l[AUDIO_BLOCK_SAMPLES];
    float r[AUDIO_BLOCK_SAMPLES];
    ferdEngine.render(l, r, AUDIO_BLOCK_SAMPLES);

    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
    {
        // render() output is already soft-clipped to [-1, 1].
        left->data[i] = (int16_t)(l[i] * 32767.0f);
        right->data[i] = (int16_t)(r[i] * 32767.0f);
    }

    transmit(left, 0);
    transmit(right, 1);
    release(left);
    release(right);

    const uint32_t cycles = *kDwtCyccnt - start;
    const uint16_t load = (uint16_t)(cycles * (1000.0f / kCyclesPerBlock));
    lastLoad = load;
    if (load > peakLoad)
        peakLoad = load;
}
