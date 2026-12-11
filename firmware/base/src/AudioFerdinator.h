// Audio glue: the platform's I2S interrupt asks for 128 stereo int16 samples
// at a time; the engine renders them directly (no Teensy audio graph).
#ifndef FERD_AUDIOFERDINATOR_H_
#define FERD_AUDIOFERDINATOR_H_

#include "fd_engine.h"

#include <stdint.h>

extern fd::Engine ferdEngine;

void ferdAudioInit();
// Called from the audio interrupt. Writes silence until ferdAudioInit() ran.
void ferdAudioRender(int16_t* left, int16_t* right, int length);

// DSP load of the last block / highest since reset, in permille of the CPU.
uint16_t ferdLoadPermille();
uint16_t ferdPeakLoadPermille();
void ferdResetPeakLoad();

#endif
