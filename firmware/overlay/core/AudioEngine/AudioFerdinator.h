// Ferdinator audio node for the Tracker's (Teensy-style) audio graph.
// No inputs, two outputs (L/R). Feeds the final mixer slot that the removed
// NES emulator used, so the Tracker's own signal path is untouched.
#ifndef AUDIOENGINE_AUDIOFERDINATOR_H_
#define AUDIOENGINE_AUDIOFERDINATOR_H_

#include "Audio.h"
#include "ferdinator/fd_engine.h"

class AudioFerdinator : public AudioStream
{
  public:
    AudioFerdinator()
      : AudioStream(0, nullptr)
    {
    }

    // DSP load of the last rendered block, in tenths of a percent of the CPU.
    uint16_t loadPermille() const { return lastLoad; }
    uint16_t peakLoadPermille() const { return peakLoad; }
    void resetPeakLoad() { peakLoad = 0; }

  private:
    void update() override;
    volatile uint16_t lastLoad = 0;
    volatile uint16_t peakLoad = 0;
};

extern AudioFerdinator ferdAudio;
extern fd::Engine ferdEngine;

// Called once from audioEngine::init(), after AudioMemory(): initialises the
// engine and connects ferdAudio to the final mixers.
void ferdinatorAudioInit(AudioStream* finalMixerLeft, AudioStream* finalMixerRight);

#endif /* AUDIOENGINE_AUDIOFERDINATOR_H_ */
