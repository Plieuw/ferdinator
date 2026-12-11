// Ferdinator — drum machine screen for the original Polyend Tracker.
// Entered with SHIFT + PERFORMANCE from any screen; any module button leaves.
// The drum engine keeps running while other Tracker screens are shown.
#ifndef INTERFACE_FERDINATOR_H_
#define INTERFACE_FERDINATOR_H_

#include "core/modulesBase.h"
#include "ferdinator/fd_engine.h"

#include <stdint.h>

// Fields edited with the encoder (UP/DOWN selects).
enum FerdField : uint8_t
{
    kFieldLevel = 0, // fd::kLevel .. fd::kPan map 1:1 onto the first six fields
    kFieldTune,
    kFieldDecay,
    kFieldTone,
    kFieldSnap,
    kFieldPan,
    kFieldLength,
    kFieldHits,
    kFieldRotate,
    kFieldEuclid,
    kFieldProb,
    kFieldVelocity,
    kFieldAccent,
    kFieldSwing,
    kFieldBars,
    kFieldBpm,
    kFieldMaster,
    kFieldCount
};

// Shared between the module and its two display controls.
struct FerdViewState
{
    uint8_t selected = fd::kKick; // instrument
    uint8_t field = kFieldTune;
    int16_t cursor = 0;           // edit step on the selected track
    bool shift = false;           // SHIFT held: encoder edits the p-lock at the cursor
    bool rec = false;             // live recording of pad hits
    uint16_t load = 0;            // DSP load, permille
    uint16_t peakLoad = 0;
    char message[40] = {};        // short status line
};

class cFerdinator : public ModuleBase
{
  public:
    void update() override;
    void start(uint32_t options) override;
    void stop() override;
    void initDisplayControls() override;
    void destroyDisplayControls() override;

    // Called from the global button hook (SHIFT + PERFORMANCE).
    static bool handleGlobalButton(uint8_t button, uint8_t state);

    FerdViewState view;

    // Input handlers (static trampolines live in fFerdinator.cpp).
    void onPad(uint8_t pad, uint8_t state, int16_t velocity);
    void onEncoder(int16_t delta);
    void onUpDown(int dir);
    void onLeftRight(int dir);
    void onInsert();
    void onDelete();
    void onCopy();
    void onPlay();
    void onRec();
    void onScreenButton(uint8_t index);
    void refreshAll();
    void showMessage(const char* text);

  private:
    void refreshPads();
    void editField(int field, int delta, bool fine);
    void editLock(int param, int delta);
    void selectInstrument(int inst);

    int16_t circle = -1;
    int16_t panel = -1;
    uint32_t lastStepCounter = 0;
    uint8_t lastFlash[fd::kInstrumentCount] = {};
    uint8_t flashTimer[fd::kInstrumentCount] = {};
    uint32_t lastUiTick = 0;
    uint32_t messageUntil = 0;
    bool dirtyCircle = true;
    bool dirtyPanel = true;
    bool dirtyPads = true;
};

extern cFerdinator ferdinator;

// Name, value text and 0..1 bar (or -1) of an edit field for the selected
// instrument; `locked` is set when SHIFT shows a p-lock at the cursor.
void ferdFieldText(int field, char* name, char* value, float* bar, bool* locked);

#endif /* INTERFACE_FERDINATOR_H_ */
