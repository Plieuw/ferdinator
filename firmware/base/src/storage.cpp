#include "storage.h"

#include "AudioFerdinator.h"
#include "fd_rom909.h"
#include "Platform.h"
#include "cr_section_macros.h"

#include <stdio.h>
#include <string.h>

namespace storage
{
namespace
{
FileSystem* fsys = nullptr;
constexpr const char* kDir = "/Ferdinator";
constexpr uint32_t kSettingsMagic = 0x46445331u; // 'FDS1'
constexpr uint32_t kChunk = 512;

// Bounce buffer in internal RAM for SD transfers, and a staging pattern so a
// bad file never touches the live one.
uint8_t chunk[kChunk] __attribute__((aligned(4)));
__NOINIT(EXTERNAL_RAM) fd::Pattern staging;

uint32_t checksum(const uint8_t* data, uint32_t len)
{
    uint32_t h = 2166136261u; // FNV-1a
    for (uint32_t i = 0; i < len; i++)
    {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

void slotPath(int slot, char* out, size_t len)
{
    if (slot <= 0)
        snprintf(out, len, "%s/session.fdp", kDir);
    else
        snprintf(out, len, "%s/pattern_%d.fdp", kDir, slot);
}

bool ensureDir()
{
    if (!fsys || !fsys->isSdCardInserted())
        return false;
    if (fsys->exists(kDir))
        return true;
    return fsys->mkdir(0, kDir);
}

bool writeWhole(const char* path, const uint8_t* data, uint32_t len, uint32_t sum)
{
    if (!ensureDir())
        return false;
    char tmp[48];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (fsys->exists(tmp))
        fsys->remove(tmp);
    auto opened = fsys->openFile(tmp, FileSystem::FileOpenMode::kWriteCreateNew);
    if (!std::get<0>(opened))
        return false;
    FileSystem::FileHandle f = std::get<1>(opened);
    bool ok = true;
    for (uint32_t pos = 0; pos < len && ok; pos += kChunk)
    {
        const uint32_t n = (len - pos) < kChunk ? (len - pos) : kChunk;
        memcpy(chunk, data + pos, n);
        ok = fsys->writeFile(chunk, n, f) == (int32_t)n;
    }
    if (ok)
    {
        memcpy(chunk, &sum, 4);
        ok = fsys->writeFile(chunk, 4, f) == 4;
    }
    fsys->closeFile(f);
    if (!ok)
    {
        fsys->remove(tmp);
        return false;
    }
    // Replace the old file only once the new one is complete.
    if (fsys->exists(path))
        fsys->remove(path);
    return fsys->rename(tmp, path);
}

bool readWhole(const char* path, uint8_t* data, uint32_t len)
{
    if (!fsys || !fsys->isSdCardInserted() || !fsys->exists(path))
        return false;
    if (fsys->getFileSize(path) != len + 4)
        return false;
    auto opened = fsys->openFile(path, FileSystem::FileOpenMode::kRead);
    if (!std::get<0>(opened))
        return false;
    FileSystem::FileHandle f = std::get<1>(opened);
    bool ok = true;
    for (uint32_t pos = 0; pos < len && ok; pos += kChunk)
    {
        const uint32_t n = (len - pos) < kChunk ? (len - pos) : kChunk;
        ok = fsys->readFile(chunk, n, f) == (int32_t)n;
        if (ok)
            memcpy(data + pos, chunk, n);
    }
    uint32_t sum = 0;
    if (ok)
    {
        ok = fsys->readFile(chunk, 4, f) == 4;
        memcpy(&sum, chunk, 4);
    }
    fsys->closeFile(f);
    return ok && sum == checksum(data, len);
}
} // namespace

void init(FileSystem* fs)
{
    fsys = fs;
}

bool cardPresent()
{
    return fsys && fsys->isSdCardInserted();
}

bool savePattern(int slot, const fd::Pattern& p)
{
    char path[48];
    slotPath(slot, path, sizeof(path));
    const uint8_t* bytes = (const uint8_t*)&p;
    return writeWhole(path, bytes, sizeof(fd::Pattern), checksum(bytes, sizeof(fd::Pattern)));
}

bool loadPattern(int slot, fd::Pattern& out)
{
    char path[48];
    slotPath(slot, path, sizeof(path));
    if (!readWhole(path, (uint8_t*)&staging, sizeof(fd::Pattern)))
        return false;
    if (!fd::validatePattern(staging))
        return false;
    memcpy(&out, &staging, sizeof(fd::Pattern));
    return true;
}

bool slotExists(int slot)
{
    char path[48];
    slotPath(slot, path, sizeof(path));
    return cardPresent() && fsys->exists(path);
}

bool saveSettings(const Settings& s)
{
    char path[48];
    snprintf(path, sizeof(path), "%s/settings.bin", kDir);
    Settings copy = s;
    copy.magic = kSettingsMagic;
    const uint8_t* bytes = (const uint8_t*)&copy;
    return writeWhole(path, bytes, sizeof(copy), checksum(bytes, sizeof(copy)));
}

bool loadSettings(Settings& s)
{
    char path[48];
    snprintf(path, sizeof(path), "%s/settings.bin", kDir);
    Settings tmp;
    if (!readWhole(path, (uint8_t*)&tmp, sizeof(tmp)) || tmp.magic != kSettingsMagic)
        return false;
    if (tmp.volume > 100 || tmp.slot < 1 || tmp.slot > kSlots)
        return false;
    s = tmp;
    return true;
}

namespace
{
constexpr uint32_t kMaxRomSamples = 4 * 48000;            // 4 s per slot
constexpr uint32_t kMaxWavBytes = kMaxRomSamples * 2 * 3 + 4096; // stereo 24-bit + header
__NOINIT(EXTERNAL_RAM) int16_t romData[fd::kRomCount][kMaxRomSamples];
__NOINIT(EXTERNAL_RAM) uint8_t wavBytes[kMaxWavBytes];

int slotForName(const char* name)
{
    char low[kMaxNameLen];
    size_t n = strlen(name);
    if (n >= sizeof(low))
        n = sizeof(low) - 1;
    for (size_t i = 0; i < n; i++)
        low[i] = (name[i] >= 'A' && name[i] <= 'Z') ? (char)(name[i] + 32) : name[i];
    low[n] = 0;
    if (n < 5 || strcmp(low + n - 4, ".wav") != 0 || low[0] == '.')
        return -1;
    if (strstr(low, "crash"))
        return fd::kRomCrash;
    if (strstr(low, "ride"))
        return fd::kRomRide;
    if (strstr(low, "open") || strstr(low, "_oh") || strstr(low, "oh_") || strstr(low, "oh.") ||
        strstr(low, " oh"))
        return fd::kRomOpenHat;
    if (strstr(low, "closed") || strstr(low, "hh") || strstr(low, "_ch") || strstr(low, "ch.") ||
        strstr(low, "hat"))
        return fd::kRomClosedHat;
    return -1;
}

inline uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline uint16_t le16(const uint8_t* p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

// Parses a RIFF/WAVE in wavBytes into romData[slot]; returns frames, 0 on failure.
uint32_t parseWav(uint32_t size, int slot, uint32_t& rate)
{
    const uint8_t* b = wavBytes;
    if (size < 44 || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0)
        return 0;
    uint16_t fmt = 0, ch = 0, bits = 0;
    rate = 0;
    for (uint32_t p = 12; p + 8 <= size;)
    {
        const uint32_t sz = le32(b + p + 4);
        if (memcmp(b + p, "fmt ", 4) == 0 && sz >= 16)
        {
            fmt = le16(b + p + 8);
            ch = le16(b + p + 10);
            rate = le32(b + p + 12);
            bits = le16(b + p + 22);
        }
        else if (memcmp(b + p, "data", 4) == 0)
        {
            if ((fmt != 1 && fmt != 0xFFFE) || ch == 0 || (bits != 16 && bits != 24) || rate < 8000)
                return 0;
            const uint32_t frameBytes = ch * (bits / 8);
            uint32_t frames = (sz < size - p - 8 ? sz : size - p - 8) / frameBytes;
            if (frames > kMaxRomSamples)
                frames = kMaxRomSamples;
            const uint8_t* d = b + p + 8;
            for (uint32_t i = 0; i < frames; i++)
            {
                const uint8_t* f = d + i * frameBytes;
                romData[slot][i] = bits == 16 ? (int16_t)le16(f) : (int16_t)le16(f + 1); // 24-bit: top 16
            }
            return frames;
        }
        p += 8 + sz + (sz & 1);
    }
    return 0;
}
} // namespace

uint8_t loadKitSamples()
{
    if (!cardPresent() || !fsys->exists("/Ferdinator/909"))
        return 0;
    static char buffer[24 * (kMaxNameLen + 2)];
    static char* list[24];
    int count = 24;
    fsys->listDirContents(
      "/Ferdinator/909", FileSystem::kFiles, [](const char* name) { return slotForName(name) >= 0; }, buffer,
      sizeof(buffer), kMaxNameLen, count, list);

    // Longest file per slot.
    int best[fd::kRomCount] = { -1, -1, -1, -1 };
    uint32_t bestSize[fd::kRomCount] = {};
    char path[64];
    for (int i = 0; i < count; i++)
    {
        const int slot = slotForName(list[i]);
        snprintf(path, sizeof(path), "/Ferdinator/909/%s", list[i]);
        const uint32_t size = fsys->getFileSize(path);
        if (slot >= 0 && size > bestSize[slot] && size <= kMaxWavBytes)
        {
            best[slot] = i;
            bestSize[slot] = size;
        }
    }

    uint8_t mask = 0;
    for (int slot = 0; slot < fd::kRomCount; slot++)
    {
        if (best[slot] < 0)
            continue;
        snprintf(path, sizeof(path), "/Ferdinator/909/%s", list[best[slot]]);
        auto opened = fsys->openFile(path, FileSystem::FileOpenMode::kRead);
        if (!std::get<0>(opened))
            continue;
        FileSystem::FileHandle f = std::get<1>(opened);
        uint32_t got = 0;
        bool ok = true;
        while (ok && got < bestSize[slot])
        {
            const uint32_t n = (bestSize[slot] - got) < kChunk ? (bestSize[slot] - got) : kChunk;
            ok = fsys->readFile(chunk, n, f) == (int32_t)n;
            if (ok)
            {
                memcpy(wavBytes + got, chunk, n);
                got += n;
            }
        }
        fsys->closeFile(f);
        if (!ok)
            continue;
        // Empty the slot while its buffer is rewritten, then publish it.
        ferdEngine.setSample(slot, nullptr, 0, 1.0f);
        uint32_t rate = 44100;
        const uint32_t frames = parseWav(got, slot, rate);
        if (frames > 1)
        {
            ferdEngine.setSample(slot, romData[slot], frames, (float)rate / fd::kSampleRate);
            mask |= (uint8_t)(1u << slot);
        }
        else
        {
            // Unreadable file: back to the built-in 909 sample.
            const fd::Rom909& r = fd::kRom909[slot];
            ferdEngine.setSample(slot, r.data, r.length, (float)r.rate / fd::kSampleRate);
        }
    }
    return mask;
}

int listFirmwares(char names[][kMaxNameLen], int max)
{
    if (!cardPresent() || !fsys->exists("/Firmware"))
        return 0;
    static char buffer[kMaxFirmwares * (kMaxNameLen + 2)];
    static char* list[kMaxFirmwares];
    int count = max < kMaxFirmwares ? max : kMaxFirmwares;
    fsys->listDirContents(
      "/Firmware", FileSystem::kFiles,
      [](const char* name) {
          const size_t len = strlen(name);
          // Same rule as the Tracker's updater: PolyendTrac*.ptf, 15..31 characters.
          return len >= 15 && len <= 31 && strncmp(name, "PolyendTrac", 11) == 0 &&
                 strcmp(name + len - 4, ".ptf") == 0;
      },
      buffer, sizeof(buffer), kMaxNameLen, count, list);
    for (int i = 0; i < count; i++)
    {
        strncpy(names[i], list[i], kMaxNameLen - 1);
        names[i][kMaxNameLen - 1] = 0;
    }
    return count;
}

} // namespace storage
