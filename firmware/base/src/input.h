// Button numbers as the MK66 platform reports them (same values as CE's
// interfaceDefs.h), and the pad layout.
#ifndef FERD_INPUT_H_
#define FERD_INPUT_H_

#include <stdint.h>

namespace btn
{
// The eight buttons under the screen are 0..7.
constexpr uint8_t kParams = 8;
constexpr uint8_t kPerformance = 9;
constexpr uint8_t kFile = 10;
constexpr uint8_t kConfig = 11;
constexpr uint8_t kMaster = 12;
constexpr uint8_t kSampleLoad = 13;
constexpr uint8_t kSamplePlay = 14;
constexpr uint8_t kSampleEdit = 15;
constexpr uint8_t kSampleRec = 16;
constexpr uint8_t kSong = 17;
constexpr uint8_t kNote = 18;
constexpr uint8_t kInstr = 19;
constexpr uint8_t kVol = 20;
constexpr uint8_t kFx = 21;
constexpr uint8_t kPattern = 22;
constexpr uint8_t kPlay = 23;
constexpr uint8_t kCopy = 24;
constexpr uint8_t kInsert = 25;
constexpr uint8_t kUp = 26;
constexpr uint8_t kDelete = 27;
constexpr uint8_t kRec = 28;
constexpr uint8_t kShift = 29;
constexpr uint8_t kLeft = 30;
constexpr uint8_t kDown = 31;
constexpr uint8_t kRight = 32;
constexpr uint8_t kCount = 44;
} // namespace btn

enum ButtonState : uint8_t
{
    kRelease = 0,
    kPress = 1,
    kHold = 2,
};

constexpr int kPadCols = 12;
constexpr int kPadRows = 4;
constexpr int kPadCount = 48; // pad = row * 12 + column, row 0 at the top

#endif
