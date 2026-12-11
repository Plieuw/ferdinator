#include "storage.h"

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
