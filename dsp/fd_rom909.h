// TR-909 hi-hat and cymbal ROM samples, built into the firmware.
// The arrays are generated at build time from firmware/samples/909 by
// tools/wav2rom.py (fd_rom909.cpp is not in the repository).
#pragma once

#include "fd_voices.h"

#include <stdint.h>

namespace fd
{

struct Rom909
{
    const int16_t* data;
    uint32_t length;
    uint32_t rate; // Hz
};

extern const Rom909 kRom909[kRomCount]; // order: SampleSlot
} // namespace fd
