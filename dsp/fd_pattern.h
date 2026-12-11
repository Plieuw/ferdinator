// Ferdinator — pattern data model.
// One pattern = 1..8 bars of sixteenths (max 128 steps) for eight tracks.
// Each track combines a Euclidean generator with manual steps:
//   step plays = (euclid hit && !kStepOff) || kStepOn
// so generated and hand-programmed rhythms live in the same pattern.
// Plain POD: safe to memcpy to and from storage.
#pragma once

#include "fd_dist.h"
#include "fd_voices.h"

namespace fd
{

constexpr int kStepsPerBar = 16;
constexpr int kMaxBars = 8;
constexpr int kMaxSteps = kStepsPerBar * kMaxBars; // 128
constexpr uint8_t kNoLock = 0xFF;                   // p-lock slot unused
constexpr uint8_t kUseTrack = 0xFF;                 // step velocity/probability: inherit

enum StepFlags : uint8_t
{
    kStepOn = 0x01,     // manual hit
    kStepOff = 0x02,    // manual mute of a Euclidean hit
    kStepAccent = 0x04,
    kStepAlt = 0x08,    // open hat, high tom, crash, conga
};

struct Step
{
    uint8_t flags;
    uint8_t velocity;    // 1..127 or kUseTrack
    uint8_t probability; // 0..100 or kUseTrack
    uint8_t lock[kParamCount]; // 0..127 or kNoLock
};

struct Track
{
    uint8_t length;       // 1..128 steps (polymeter allowed)
    uint8_t euclidHits;   // 0..length
    uint8_t euclidRotate; // 0..length-1
    uint8_t euclidOn;     // 0/1
    uint8_t probability;  // 0..100
    uint8_t velocity;     // 1..127
    uint8_t accent;       // 0..100: extra gain on accented steps
    uint8_t swing;        // 0..100: delay of odd sixteenths (100 = half a step, "75%" swing)
    uint8_t mute;
    uint8_t reserved[3];
    float params[kParamCount]; // 0..1 base sound
    uint8_t dist[kDistTypeCount]; // 0..4 per stage
    uint8_t reserved2[2];
    Step steps[kMaxSteps];
};

constexpr uint32_t kPatternMagic = 0x46455244u; // 'FERD'
constexpr uint16_t kPatternVersion = 2; // 2: Sherman settings added

// Sherman Filterbank 2 on the master (one instance, mono). 0..127 unless noted.
enum ShermanParam : uint8_t
{
    kShOn = 0,   // 0/1
    kShInput,    // input level / overdrive (unity at ~42)
    kShFreq1,
    kShReso1,
    kShFreq2,
    kShReso2,
    kShEnv1,     // ADSR -> filter 1, bipolar: 64 = none
    kShHarm,     // 0 = free, 1..11 = HARMONICS ratios 1,1.5,2,3,4,5,6,7,8,9,16
    kShEnv2,     // ADSR -> filter 2, bipolar
    kShSerial,   // 0 parallel .. 127 serial
    kShDecay,    // ADSR decay
    kShGate,     // 0..7 = instrument that gates the ADSR, 8 = every hit
    kShParamCount
};

struct Pattern
{
    uint32_t magic;
    uint16_t version;
    uint8_t bars;       // 1..8
    uint8_t reserved;
    uint16_t bpmTenths; // 600..2400 = 60.0..240.0 BPM
    uint16_t reserved2;
    Track tracks[kInstrumentCount];
    uint8_t sherman[16]; // ShermanParam values
};

void initPattern(Pattern& p);          // a playable 909-ish starting groove
void clearTrackSteps(Track& t);
bool isEuclidHit(const Track& t, int pos);
bool stepPlays(const Track& t, int pos); // euclid + manual combined, ignores probability
bool validatePattern(const Pattern& p); // bounds check before using loaded data
void setBars(Pattern& p, int bars);    // also stretches tracks that followed the old length

} // namespace fd
