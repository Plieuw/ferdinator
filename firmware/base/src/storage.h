// Pattern and settings files on the SD card, in /Ferdinator/.
// Files are the raw fd::Pattern plus a checksum; anything that fails the
// checksum or fd::validatePattern() is rejected, never loaded half.
#ifndef FERD_STORAGE_H_
#define FERD_STORAGE_H_

#include "fd_pattern.h"

#include <stdint.h>

class FileSystem;

namespace storage
{
constexpr int kSlots = 8;
constexpr int kMaxFirmwares = 16;
constexpr int kMaxNameLen = 32;

struct Settings
{
    uint32_t magic;
    uint8_t volume; // 0..100
    uint8_t slot;   // 1..8
    uint8_t reserved[2];
};

void init(FileSystem* fs);
bool cardPresent();

// slot 1..8, or 0 for the session (saved at power-off, loaded at boot)
bool savePattern(int slot, const fd::Pattern& p);
bool loadPattern(int slot, fd::Pattern& out);
bool slotExists(int slot);

bool saveSettings(const Settings& s);
bool loadSettings(Settings& s);

// 909 hat/cymbal samples from /Ferdinator/909/*.wav, sorted into the ROM
// slots by name: "crash", "ride", "oh"/"open" (open hat), "hh"/"ch"/"closed"/
// "hat" (closed hat); the longest file wins per slot. 16- or 24-bit PCM, any
// rate, first channel. Returns a bit mask of the slots that were loaded.
uint8_t loadKitSamples();

// Lists /Firmware/PolyendTrac*.ptf (what the bootloader accepts).
int listFirmwares(char names[][kMaxNameLen], int max);
} // namespace storage

#endif
