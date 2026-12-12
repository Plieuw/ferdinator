// Ferdinator — drum machine engine: sequencer + voices + distortion + mixer.
//
// Threading model (matches the Tracker firmware):
//   * render() runs in the audio interrupt, once per 128-sample block.
//   * Everything else is called from the UI main loop.
//   * UI -> audio communication is through single-byte/float stores into the
//     pattern (atomic on Cortex-M4) and a lock-free single-producer queue for
//     live pad hits and transport commands. No locks, no allocation.
#pragma once

#include "fd_dist.h"
#include "fd_pattern.h"
#include "fd_voices.h"

#include "fd_sherman.h"

namespace fd
{

struct EngineStatus
{
    volatile bool playing;
    volatile int16_t trackPos[kInstrumentCount]; // current step per track, -1 when stopped
    volatile uint8_t flash[kInstrumentCount];    // incremented on every hit (UI animation)
    volatile uint32_t stepCounter;               // global sixteenths since play
    volatile float peak;                         // output peak, decays (meter)
};

class Engine
{
  public:
    // `storage` holds the pattern (on the Tracker it lives in external SDRAM:
    // it is only touched once per step, the per-sample state stays internal).
    void init(Pattern* storage);

    // Audio thread. Renders n samples (n <= kBlockSize) of stereo output.
    void render(float* left, float* right, int n);
    // Audio thread: true when render() would produce silence (lets the
    // firmware skip the whole engine and transmit nothing).
    bool isIdle() const;

    // UI thread -------------------------------------------------------------
    Pattern& pattern() { return *pat; }
    const EngineStatus& status() const { return stat; }

    void play();
    void stop();
    void setBpm(float bpm);
    float bpm() const { return pat->bpmTenths * 0.1f; }

    // Live hit from a pad (velocity 0..1). Thread-safe w.r.t. render().
    void trigger(int inst, float velocity, bool alt);

    // Load a sample into a ROM slot (UI thread, any time). `data` must stay
    // valid; rate = file sample rate / engine rate. length 0 empties the slot.
    void setSample(int slot, const int16_t* data, uint32_t length, float rate);
    bool hasSample(int slot) const { return slot >= 0 && slot < kRomCount && kit.rom[slot].length > 0; }

    void setMasterLevel(float v) { masterLevel = clampf(v, 0.0f, 1.0f); }
    float masterLevelValue() const { return masterLevel; }

  private:
    enum CommandType : uint8_t
    {
        kCmdTrigger,
        kCmdPlay,
        kCmdStop,
    };
    struct Command
    {
        uint8_t type;
        uint8_t inst;
        uint8_t velocity; // 0..127
        uint8_t alt;
    };
    static constexpr int kQueueSize = 32; // power of two
    Command queue[kQueueSize];
    volatile uint32_t qHead = 0; // written by UI
    volatile uint32_t qTail = 0; // written by audio
    void push(const Command& c);
    void drainQueue();

    // Hits of the current block, applied sample-accurately in the voice loops.
    struct Hit
    {
        int16_t offset;
        uint8_t inst;
        TriggerInfo info;
    };
    static constexpr int kMaxHits = 48;
    Hit hits[kMaxHits];
    int hitCount = 0;
    int blockN = kBlockSize;
    void addHit(int offset, int inst, const float* params, float velocity, bool alt);
    void applyHit(int inst, const TriggerInfo& t);
    void onStep(int offset);

    Pattern* pat = nullptr;
    EngineStatus stat;

    Kit kit;

    // Sherman Filterbank 2 on the master (chip form of the nanohardcore model).
    ShermanChip sherman;
    uint8_t shCache[16];
    float shMix = 0.0f;      // 0 = dry .. 1 = Sherman (glides, no clicks on/off)
    int32_t shGateLeft = 0;  // samples until the ADSR gate closes
    void updateSherman();
    void shermanGate(int inst);
    float busDcL = 0.0f, busDcR = 0.0f, busDcA = 0.0f; // distortion bus DC blocker (18 Hz)
    uint16_t quiet[kInstrumentCount]; // consecutive near-silent samples (voice retirement)
    DistChain dist[kInstrumentCount];

    float panL[kInstrumentCount];
    float panR[kInstrumentCount];
    float level[kInstrumentCount];
    bool active[kInstrumentCount];

    // Swing: a hit can be delayed into the next part of the step.
    int32_t pending[kInstrumentCount];       // samples after this block's start, -1 = none
    TriggerInfo pendingInfo[kInstrumentCount];

    float samplesPerStep = 0.0f;
    float stepClock = 0.0f; // samples until the next sixteenth
    int16_t pos[kInstrumentCount];
    Noise rng;
    float masterLevel = 0.8f;
    float peak = 0.0f;
};

} // namespace fd
