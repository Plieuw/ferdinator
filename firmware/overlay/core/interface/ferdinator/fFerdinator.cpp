// Ferdinator — module logic and hardware mapping.
//
// Pads (12 x 4, pad = row * 12 + col, row 0 at the top):
//   cols 0-3, rows 0-1  instruments 1-8: hit (pad velocity) + select;
//                       SHIFT + pad = alternate sound (open hat, high tom ...)
//   cols 0-3, rows 2-3  pattern length 1-8 bars
//   cols 4-5            selected track: HITS -/+, ROTATE -/+, LENGTH -/+,
//                       MUTE, EUCLID on/off
//   cols 6-11           distortion matrix of the selected instrument:
//                       column = DRIVE GAIN FOLD WARP FM CRUSH,
//                       row = intensity (bottom row subtle .. top row maximum);
//                       pressing the lit level again switches the stage off
// Buttons:
//   PLAY play/stop      REC live record      UP/DOWN field     LEFT/RIGHT step cursor
//   SHIFT+UP/DOWN instrument   SHIFT+LEFT/RIGHT jump a bar
//   INSERT toggle step  SHIFT+INSERT accent  COPY alt sound    DELETE clear step
//   encoder: edit field; with SHIFT held on a sound field: p-lock at the cursor
//   screen buttons 1-8: jump to LEVEL TUNE DECAY TONE (char) PAN HITS BPM
//   module buttons (PATTERN, SONG, ...): back to the Tracker, drums keep running
#include "AudioFerdinator.h"
#include "core/interface.h"
#include "ferdinator/ferdinator.h"
#include "mtConfig.h"
#include "mtPadsBacklight.h"

#include "elapsedMillis.h"

#include <stdio.h>
#include <string.h>

cFerdinator ferdinator;

uint8_t ferdQuickField(uint8_t index);
void ferdRefreshBottomLabels();

namespace
{
constexpr int kPadCols = 12;
elapsedMillis uiTimer;
elapsedMillis messageTimer;
uint8_t padCache[48]; // last brightness written per pad (LED writes are not free)

inline int padRow(uint8_t pad)
{
    return pad / kPadCols;
}
inline int padCol(uint8_t pad)
{
    return pad % kPadCols;
}

int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

fd::Track& selTrack()
{
    return ferdEngine.pattern().tracks[ferdinator.view.selected];
}

// ---- trampolines -----------------------------------------------------------
void functSwitchModule(uint8_t button)
{
    ferdinator.eventFunct(eventSwitchModule, &ferdinator, &button, 0);
}
void functPads(uint8_t pad, uint8_t state, int16_t velo)
{
    ferdinator.onPad(pad, state, velo);
}
void functEncoder(int16_t value)
{
    ferdinator.onEncoder(value);
}
void functShift(uint8_t state)
{
    ferdinator.view.shift = state != 0;
    ferdinator.refreshAll();
}
void functUp()
{
    ferdinator.onUpDown(-1);
}
void functDown()
{
    ferdinator.onUpDown(1);
}
void functLeft()
{
    ferdinator.onLeftRight(-1);
}
void functRight()
{
    ferdinator.onLeftRight(1);
}
void functInsert()
{
    ferdinator.onInsert();
}
void functDelete()
{
    ferdinator.onDelete();
}
void functCopy()
{
    ferdinator.onCopy();
}
void functPlay()
{
    ferdinator.onPlay();
}
void functRec()
{
    ferdinator.onRec();
}
void functScreenButton(uint8_t button)
{
    ferdinator.onScreenButton(button - interfaceButton0);
}
} // namespace

// ---- field text (shared with the panel control) ----------------------------
void ferdFieldText(int field, char* name, char* value, float* bar, bool* locked)
{
    const FerdViewState& v = ferdinator.view;
    const fd::Pattern& pat = ferdEngine.pattern();
    const fd::Track& tr = pat.tracks[v.selected];
    *bar = -1.0f;
    *locked = false;
    value[0] = 0;

    if (field < fd::kParamCount)
    {
        snprintf(name, 16, "%s", fd::paramName(v.selected, field));
        float x = tr.params[field];
        const uint8_t lock = tr.steps[v.cursor].lock[field];
        if (v.shift && lock != fd::kNoLock)
        {
            x = lock * (1.0f / 127.0f);
            *locked = true;
        }
        *bar = x;
        if (field == fd::kPan)
        {
            const int p = (int)(x * 100.0f + 0.5f) - 50;
            if (p == 0)
                snprintf(value, 16, "C");
            else
                snprintf(value, 16, "%c%d", p < 0 ? 'L' : 'R', p < 0 ? -p : p);
        }
        else
            snprintf(value, 16, "%s%d", *locked ? "L " : "", (int)(x * 100.0f + 0.5f));
        return;
    }

    switch (field)
    {
    case kFieldLength: snprintf(name, 16, "LENGTH"); snprintf(value, 16, "%d", tr.length); break;
    case kFieldHits: snprintf(name, 16, "HITS"); snprintf(value, 16, "%d", tr.euclidHits); break;
    case kFieldRotate: snprintf(name, 16, "ROTATE"); snprintf(value, 16, "%d", tr.euclidRotate); break;
    case kFieldEuclid: snprintf(name, 16, "EUCLID"); snprintf(value, 16, tr.euclidOn ? "ON" : "OFF"); break;
    case kFieldProb: snprintf(name, 16, "PROB"); snprintf(value, 16, "%d%%", tr.probability); break;
    case kFieldVelocity: snprintf(name, 16, "VELOCITY"); snprintf(value, 16, "%d", tr.velocity); break;
    case kFieldAccent: snprintf(name, 16, "ACCENT"); snprintf(value, 16, "%d", tr.accent); break;
    case kFieldSwing: snprintf(name, 16, "SWING"); snprintf(value, 16, "%d", tr.swing); break;
    case kFieldBars: snprintf(name, 16, "BARS"); snprintf(value, 16, "%d", pat.bars); break;
    case kFieldBpm:
        snprintf(name, 16, "BPM");
        snprintf(value, 16, "%d.%d", pat.bpmTenths / 10, pat.bpmTenths % 10);
        break;
    case kFieldMaster:
        snprintf(name, 16, "MASTER");
        snprintf(value, 16, "%d", (int)(ferdEngine.masterLevelValue() * 100.0f + 0.5f));
        *bar = ferdEngine.masterLevelValue();
        break;
    default: snprintf(name, 16, "?"); break;
    }
}

// ---- global entry: SHIFT + PERFORMANCE -------------------------------------
bool cFerdinator::handleGlobalButton(uint8_t button, uint8_t state)
{
    if (button != interfaceButtonPerformance || state != buttonPress)
        return false;
    if (!mtInterface.getPlatform()->getButtons()->isButtonPressed(interfaceButtonShift))
        return false;
    hModule current = mtInterface.ferdOnScreenModule();
    if (current == nullptr || current == &ferdinator || !mtInterface.ferdIsRunning())
        return false;
    mtInterface.deactivateModule(current);
    mtInterface.activateModule(&ferdinator, 0);
    return true;
}

// ---- lifecycle -------------------------------------------------------------
void cFerdinator::start(uint32_t options)
{
    (void)options;
    view.shift = buttons->isButtonPressed(interfaceButtonShift);
    view.message[0] = 0;

    ip->setButtonObj(interfaceButtonPerformance, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonParams, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonFile, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonConfig, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonMaster, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonSamplePlay, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonSampleEdit, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonSampleRec, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonSampleLoad, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonSong, buttonPress, functSwitchModule);
    ip->setButtonObj(interfaceButtonPattern, buttonPress, functSwitchModule);

    ip->setButtonObj(interfaceButtonPlay, buttonPress, functPlay);
    ip->setButtonObj(interfaceButtonRec, buttonPress, functRec);
    ip->setButtonObj(interfaceButtonShift, functShift);
    ip->setButtonObj(interfaceButtonUp, buttonPress, functUp);
    ip->setButtonObj(interfaceButtonDown, buttonPress, functDown);
    ip->setButtonObj(interfaceButtonLeft, buttonPress, functLeft);
    ip->setButtonObj(interfaceButtonRight, buttonPress, functRight);
    ip->setButtonObj(interfaceButtonInsert, buttonPress, functInsert);
    ip->setButtonObj(interfaceButtonDelete, buttonPress, functDelete);
    ip->setButtonObj(interfaceButtonCopy, buttonPress, functCopy);
    for (uint8_t i = 0; i < 8; i++)
        ip->setButtonObj(interfaceButton0 + i, buttonPress, functScreenButton);

    ip->setPotObj(interfacePot0, functEncoder);
    ip->setPadsGlobal(functPads);

    titleBar->show();
    titleBar->showRightLabel(false);
    titleBar->setTitle("Ferdinator");

    padsBacklight.clearGlobalPads(1, 1, 1);
    memset(padCache, 0xFF, sizeof(padCache));
    dirtyPads = dirtyCircle = dirtyPanel = true;
    refreshAll();
    refreshPads();
}

void cFerdinator::stop()
{
    padsBacklight.clearGlobalPads(1, 1, 1);
    view.shift = false;
    destroyDisplayControls();
}

void cFerdinator::update()
{
    if (uiTimer < 25)
        return;
    uiTimer = 0;

    const fd::EngineStatus& st = ferdEngine.status();
    if (st.stepCounter != lastStepCounter)
    {
        lastStepCounter = st.stepCounter;
        dirtyCircle = true;
    }

    for (int i = 0; i < fd::kInstrumentCount; i++)
    {
        if (st.flash[i] != lastFlash[i])
        {
            lastFlash[i] = st.flash[i];
            flashTimer[i] = 3; // ~75 ms
            dirtyPads = true;
        }
        else if (flashTimer[i] > 0 && --flashTimer[i] == 0)
        {
            dirtyPads = true;
        }
    }

    const uint16_t load = ferdAudio.loadPermille();
    const uint16_t peak = ferdAudio.peakLoadPermille();
    if (load / 10 != view.load / 10 || peak != view.peakLoad)
    {
        view.load = load;
        view.peakLoad = peak;
        dirtyPanel = true;
    }

    if (view.message[0] && messageTimer > 1500)
    {
        view.message[0] = 0;
        dirtyPanel = true;
    }

    if (dirtyCircle && circle >= 0)
    {
        display.refreshControl(circle);
        dirtyCircle = false;
    }
    if (dirtyPanel && panel >= 0)
    {
        display.refreshControl(panel);
        dirtyPanel = false;
    }
    if (dirtyPads)
        refreshPads();
}

void cFerdinator::showMessage(const char* text)
{
    snprintf(view.message, sizeof(view.message), "%s", text);
    messageTimer = 0;
    dirtyPanel = true;
}

// ---- pads ------------------------------------------------------------------
void cFerdinator::refreshPads()
{
    dirtyPads = false;
    const fd::Track& tr = selTrack();
    const fd::Pattern& pat = ferdEngine.pattern();
    const uint8_t dim = mtConfig.values.padsLightBackDim;
    const uint8_t mid = mtConfig.values.padsLightBack;
    const uint8_t bright = mtConfig.values.padsLightFront;

    for (uint8_t pad = 0; pad < 48; pad++)
    {
        const int row = padRow(pad), col = padCol(pad);
        uint8_t level = 0;
        if (col < 4 && row < 2)
        {
            const int inst = row * 4 + col;
            if (flashTimer[inst])
                level = bright;
            else if (inst == view.selected)
                level = mid;
            else
                level = pat.tracks[inst].mute ? 0 : dim;
        }
        else if (col < 4)
        {
            const int bars = (row - 2) * 4 + col + 1;
            level = bars <= pat.bars ? (bars == pat.bars ? mid : dim) : 0;
        }
        else if (col < 6)
        {
            if (row == 3)
                level = (col == 4 ? tr.mute : tr.euclidOn) ? mid : dim;
            else
                level = dim;
        }
        else
        {
            const int type = col - 6;
            const int intensity = fd::kDistLevels - row; // top row = 4
            const int lvl = tr.dist[type];
            level = lvl == intensity ? bright : (lvl > intensity ? dim : 0);
        }
        if (padCache[pad] != level)
        {
            padCache[pad] = level;
            padsBacklight.setBackLayer(level ? 1 : 0, level, pad);
        }
    }
}

void cFerdinator::selectInstrument(int inst)
{
    inst = clampi(inst, 0, fd::kInstrumentCount - 1);
    if (inst == view.selected)
        return;
    view.selected = (uint8_t)inst;
    const int len = selTrack().length;
    if (view.cursor >= len)
        view.cursor = (int16_t)(len - 1);
    dirtyPads = true;
    refreshAll();
}

void cFerdinator::onPad(uint8_t pad, uint8_t state, int16_t velocity)
{
    if (state != 1)
        return; // press only
    const int row = padRow(pad), col = padCol(pad);
    fd::Pattern& pat = ferdEngine.pattern();

    if (col < 4 && row < 2)
    {
        const int inst = row * 4 + col;
        const float vel = clampi(velocity, 1, 127) * (1.0f / 127.0f);
        const bool alt = view.shift;
        ferdEngine.trigger(inst, vel, alt);
        if (view.rec && ferdEngine.status().playing)
        {
            // Record onto the step that is playing now (quantised to the grid).
            fd::Track& t = pat.tracks[inst];
            const int p = ferdEngine.status().trackPos[inst];
            if (p >= 0 && p < t.length)
            {
                fd::Step& s = t.steps[p];
                s.flags = (uint8_t)((s.flags & ~fd::kStepOff) | fd::kStepOn | (alt ? fd::kStepAlt : 0));
                s.velocity = (uint8_t)clampi(velocity, 1, 127);
                dirtyCircle = true;
            }
        }
        selectInstrument(inst);
        return;
    }

    if (col < 4)
    {
        const int bars = (row - 2) * 4 + col + 1;
        fd::setBars(pat, bars);
        if (view.cursor >= selTrack().length)
            view.cursor = 0;
        dirtyPads = true;
        refreshAll();
        return;
    }

    fd::Track& t = selTrack();
    if (col < 6)
    {
        const int dir = col == 4 ? -1 : 1;
        switch (row)
        {
        case 0: editField(kFieldHits, dir, false); break;
        case 1: editField(kFieldRotate, dir, false); break;
        case 2: editField(kFieldLength, dir, false); break;
        case 3:
            if (col == 4)
                t.mute = !t.mute;
            else
                t.euclidOn = !t.euclidOn;
            break;
        }
        dirtyPads = true;
        refreshAll();
        return;
    }

    const int type = col - 6;
    const int intensity = fd::kDistLevels - row;
    t.dist[type] = (uint8_t)(t.dist[type] == intensity ? 0 : intensity);
    char msg[32];
    if (t.dist[type])
        snprintf(msg, sizeof(msg), "%s %d", fd::distName(type), t.dist[type]);
    else
        snprintf(msg, sizeof(msg), "%s OFF", fd::distName(type));
    showMessage(msg);
    dirtyPads = true;
    refreshAll();
}

// ---- editing ---------------------------------------------------------------
void cFerdinator::editField(int field, int delta, bool fine)
{
    fd::Pattern& pat = ferdEngine.pattern();
    fd::Track& t = selTrack();

    if (field < fd::kParamCount)
    {
        const float stepSize = fine ? 0.002f : 0.01f;
        float v = t.params[field] + delta * stepSize;
        t.params[field] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        return;
    }

    switch (field)
    {
    case kFieldLength:
        t.length = (uint8_t)clampi(t.length + delta, 1, fd::kMaxSteps);
        if (t.euclidHits > t.length)
            t.euclidHits = t.length;
        if (t.euclidRotate >= t.length)
            t.euclidRotate = 0;
        if (view.cursor >= t.length)
            view.cursor = (int16_t)(t.length - 1);
        break;
    case kFieldHits: t.euclidHits = (uint8_t)clampi(t.euclidHits + delta, 0, t.length); break;
    case kFieldRotate:
        t.euclidRotate = (uint8_t)(((t.euclidRotate + delta) % t.length + t.length) % t.length);
        break;
    case kFieldEuclid: t.euclidOn = delta > 0; break;
    case kFieldProb: t.probability = (uint8_t)clampi(t.probability + delta, 0, 100); break;
    case kFieldVelocity: t.velocity = (uint8_t)clampi(t.velocity + delta, 1, 127); break;
    case kFieldAccent: t.accent = (uint8_t)clampi(t.accent + delta, 0, 100); break;
    case kFieldSwing: t.swing = (uint8_t)clampi(t.swing + delta, 0, 100); break;
    case kFieldBars: fd::setBars(pat, pat.bars + (delta > 0 ? 1 : -1)); break;
    case kFieldBpm: ferdEngine.setBpm(ferdEngine.bpm() + delta * (fine ? 0.1f : 1.0f)); break;
    case kFieldMaster: ferdEngine.setMasterLevel(ferdEngine.masterLevelValue() + delta * 0.01f); break;
    }
}

void cFerdinator::editLock(int param, int delta)
{
    fd::Track& t = selTrack();
    fd::Step& s = t.steps[view.cursor];
    int base = s.lock[param] != fd::kNoLock ? s.lock[param] : (int)(t.params[param] * 127.0f + 0.5f);
    s.lock[param] = (uint8_t)clampi(base + delta, 0, 127);
}

void cFerdinator::onEncoder(int16_t delta)
{
    if (view.shift && view.field < fd::kParamCount)
        editLock(view.field, delta);
    else
        editField(view.field, delta, false);
    dirtyPads = true;
    dirtyCircle = true;
    dirtyPanel = true;
    ferdRefreshBottomLabels();
}

void cFerdinator::onUpDown(int dir)
{
    if (view.shift)
        selectInstrument(view.selected + dir);
    else
        view.field = (uint8_t)((view.field + dir + kFieldCount) % kFieldCount);
    refreshAll();
}

void cFerdinator::onLeftRight(int dir)
{
    const int len = selTrack().length;
    const int jump = view.shift ? fd::kStepsPerBar : 1;
    view.cursor = (int16_t)(((view.cursor + dir * jump) % len + len) % len);
    refreshAll();
}

void cFerdinator::onInsert()
{
    fd::Track& t = selTrack();
    fd::Step& s = t.steps[view.cursor];
    if (view.shift)
    {
        s.flags ^= fd::kStepAccent;
    }
    else if (fd::stepPlays(t, view.cursor))
    {
        if (s.flags & fd::kStepOn)
            s.flags &= (uint8_t)~fd::kStepOn;
        if (fd::stepPlays(t, view.cursor)) // still a Euclidean hit: mute it
            s.flags |= fd::kStepOff;
    }
    else
    {
        if (s.flags & fd::kStepOff)
            s.flags &= (uint8_t)~fd::kStepOff;
        else
            s.flags |= fd::kStepOn;
    }
    refreshAll();
}

void cFerdinator::onDelete()
{
    fd::Step& s = selTrack().steps[view.cursor];
    s.flags = 0;
    s.velocity = fd::kUseTrack;
    s.probability = fd::kUseTrack;
    for (int k = 0; k < fd::kParamCount; k++)
        s.lock[k] = fd::kNoLock;
    showMessage("STEP CLEARED");
    refreshAll();
}

void cFerdinator::onCopy()
{
    selTrack().steps[view.cursor].flags ^= fd::kStepAlt;
    refreshAll();
}

void cFerdinator::onPlay()
{
    if (ferdEngine.status().playing)
        ferdEngine.stop();
    else
        ferdEngine.play();
    ferdAudio.resetPeakLoad();
    dirtyCircle = true;
}

void cFerdinator::onRec()
{
    view.rec = !view.rec;
    showMessage(view.rec ? "REC ON" : "REC OFF");
    dirtyCircle = true;
}

void cFerdinator::onScreenButton(uint8_t index)
{
    view.field = ferdQuickField(index);
    refreshAll();
}
