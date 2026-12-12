// Ferdinator base firmware — UI. The Tracker's own buttons keep their meaning:
//
//   PATTERN  rhythm page: LENGTH HITS ROTATE EUCLID PROB SWING BARS BPM
//   PARAMS   sound page:  LEVEL TUNE DECAY TONE CHAR PAN VELOCITY ACCENT
//   FX       effect page: DRIVE GAIN FOLD WARP FM CRUSH (0-4)
//   VOL      step page:   velocity, probability, accent, alt of the cursor step
//   MASTER   master page: BPM, MASTER LEVEL, VOLUME, BARS
//   FILE     SYSTEM screen at the pattern slots;  CONFIG  SYSTEM screen
//   PERFORMANCE  latch the play layer of the pads (same as holding SHIFT)
//   INSTR    next instrument (SHIFT: previous); UP/DOWN also change instrument
//   NOTE     alternate sound (open hat, high tom, crash, conga) on the cursor step
//   screen buttons 1-8: the eight fields of the page; encoder edits the field
//   SHIFT + encoder on a sound field: p-lock on the cursor step
//   LEFT/RIGHT step cursor (SHIFT: a bar)
//   INSERT step on/off (SHIFT: accent)   DELETE clear step
//   COPY copy the track's steps (SHIFT+COPY paste)
//   PLAY play/stop   REC live record
//
// Pads, matrix layer (default): the whole 12 x 4 field is the distortion
// matrix of the selected instrument. Columns 1-2 DRIVE, 3-4 GAIN, 5-6 FOLD,
// 7-8 WARP, 9-10 FM, 11-12 CRUSH; row 1 (top) subtle .. row 4 maximum.
// Pressing the lit level again switches that stage off.
// Pads, play layer (hold SHIFT, or PERFORMANCE latches it), columns 1-8:
//   row 1 play + select instruments 1-8, row 2 their alternate sound,
//   row 3 pattern length 1-8 bars, row 4 mute 1-8;
//   columns 9-12: HITS- HITS+ ROT- ROT+ / LEN- LEN+ EUCLID - .
#include "ui.h"

#include "AudioFerdinator.h"
#include "Platform.h"
#include "gfx.h"
#include "input.h"
#include "storage.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ui
{
namespace
{
// ---------------------------------------------------------------- constants
constexpr uint32_t kBg = 0x101010;
constexpr uint32_t kDim = 0x2A2A2A;
constexpr uint32_t kRing = 0x555555;
constexpr uint32_t kHit = 0xB0B0B0;
constexpr uint32_t kWhite = 0xFFFFFF;
constexpr uint32_t kEuclid = 0xFFA030;
constexpr uint32_t kAccent = 0xFF4040;
constexpr uint32_t kAlt = 0x40D0FF;
constexpr uint32_t kMuted = 0x702020;
constexpr uint32_t kPlayhead = 0xFF2020;
constexpr uint32_t kGreen = 0x30FF60;
constexpr uint32_t kText = 0xD0D0D0;
constexpr uint32_t kTextDim = 0x707070;
constexpr uint32_t kHighlight = 0x3A2A10;
constexpr uint32_t kBarBg = 0x202020;

constexpr uint8_t kLedOff = 0, kLedDim = 4, kLedMid = 12, kLedBright = 31;

const char* const kShortNames[fd::kInstrumentCount] = { "BD", "SD", "HH", "CP", "RS", "TM", "CY", "PC" };

enum Field : uint8_t
{
    kFieldLevel = 0,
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
    kFieldVolume,
    kFieldDist0, // + distortion type
    kFieldStepVel = kFieldDist0 + 6, // fd::kDistTypeCount distortion fields
    kFieldStepProb,
    kFieldStepAccent,
    kFieldStepAlt,
    kFieldSh0, // + fd::ShermanParam
    kFieldNone = kFieldSh0 + 12,
    kFieldCount
};

static_assert(fd::kDistTypeCount == 6, "kFieldStepVel assumes six distortion fields");
static_assert(fd::kShParamCount == 12, "kFieldNone assumes twelve Sherman fields");

constexpr uint8_t shField(int k)
{
    return (uint8_t)((int)kFieldSh0 + k);
}

enum Page : uint8_t
{
    kPagePattern,
    kPageParams,
    kPageFx,
    kPageStep,
    kPageMaster,
    kPageSherman,
    kPageSherman2,
    kPageCount
};
const char* const kPageNames[kPageCount] = { "PATTERN", "PARAMS", "DISTORTION", "STEP", "MASTER",
                                             "SHERMAN 1", "SHERMAN 2" };
const uint8_t kPageFields[kPageCount][8] = {
    { kFieldLength, kFieldHits, kFieldRotate, kFieldEuclid, kFieldProb, kFieldSwing, kFieldBars, kFieldBpm },
    { kFieldLevel, kFieldTune, kFieldDecay, kFieldTone, kFieldSnap, kFieldPan, kFieldVelocity, kFieldAccent },
    { kFieldDist0, kFieldDist0 + 1, kFieldDist0 + 2, kFieldDist0 + 3, kFieldDist0 + 4, kFieldDist0 + 5,
      kFieldNone, kFieldNone },
    { kFieldStepVel, kFieldStepProb, kFieldStepAccent, kFieldStepAlt, kFieldNone, kFieldNone, kFieldNone,
      kFieldNone },
    { kFieldBpm, kFieldMaster, kFieldVolume, kFieldBars, kFieldNone, kFieldNone, kFieldNone, kFieldNone },
    { shField(fd::kShOn), shField(fd::kShInput), shField(fd::kShFreq1), shField(fd::kShReso1),
      shField(fd::kShFreq2), shField(fd::kShReso2), shField(fd::kShEnv1), shField(fd::kShHarm) },
    { shField(fd::kShEnv2), shField(fd::kShSerial), shField(fd::kShDecay), shField(fd::kShGate),
      kFieldNone, kFieldNone, kFieldNone, kFieldNone },
};

const char* const kHarmNames[12] = { "FREE", "x1", "x1.5", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x16" };

enum Screen : uint8_t
{
    kScreenDrum,
    kScreenSystem
};

enum SysItem : uint8_t
{
    kSysVolume = 0,
    kSysSlot,
    kSysSave,
    kSysLoad,
    kSysNew,
    kSysFirstFirmware
};

// ---------------------------------------------------------------- state
Platform* platform = nullptr;
Timer* timer = nullptr;
Leds* leds = nullptr;

Screen screen = kScreenDrum;
uint8_t selected = fd::kKick;
uint8_t page = kPagePattern;
uint8_t slot = 1; // selected field of the page (0..7)
bool playLayer = false; // PERFORMANCE latch
fd::Step clipboard[fd::kMaxSteps];
uint8_t clipboardLength = 0;
int16_t cursor = 0;
bool shift = false;
bool rec = false;

storage::Settings settings = { 0, 75, 1, { 0, 0 } };
uint8_t sysItem = kSysVolume;
int8_t confirmItem = -1; // item waiting for a second INSERT
char firmwares[storage::kMaxFirmwares][storage::kMaxNameLen];
int firmwareCount = 0;

char message[48] = {};
uint32_t messageAt = 0;
int powerOffPct = -1;

bool dirty = true;
uint32_t lastFrameAt = 0;
uint32_t lastStep = 0;
uint8_t lastFlash[fd::kInstrumentCount] = {};
uint32_t flashUntil[fd::kInstrumentCount] = {};
uint8_t ledCache[kPadCount];
uint16_t shownLoad = 0;

// ---------------------------------------------------------------- helpers
int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

fd::Pattern& pat()
{
    return ferdEngine.pattern();
}

fd::Track& track()
{
    return pat().tracks[selected];
}

uint8_t curField()
{
    return kPageFields[page][slot];
}

void say(const char* text)
{
    snprintf(message, sizeof(message), "%s", text);
    messageAt = timer->millis();
    dirty = true;
}

void applyVolume()
{
    platform->getCodecAudio()->setMasterVolume(settings.volume / 100.0f);
}

void fieldText(int f, char* name, char* value, float* bar, bool* locked)
{
    const fd::Track& tr = track();
    *bar = -1.0f;
    *locked = false;
    value[0] = 0;
    if (f < fd::kParamCount)
    {
        snprintf(name, 16, "%s", fd::paramName(selected, f));
        float x = tr.params[f];
        const uint8_t lock = tr.steps[cursor].lock[f];
        if (shift && lock != fd::kNoLock)
        {
            x = lock * (1.0f / 127.0f);
            *locked = true;
        }
        *bar = x;
        if (f == fd::kPan)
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
    switch (f)
    {
    case kFieldLength: snprintf(name, 16, "LENGTH"); snprintf(value, 16, "%d", tr.length); break;
    case kFieldHits: snprintf(name, 16, "HITS"); snprintf(value, 16, "%d", tr.euclidHits); break;
    case kFieldRotate: snprintf(name, 16, "ROTATE"); snprintf(value, 16, "%d", tr.euclidRotate); break;
    case kFieldEuclid: snprintf(name, 16, "EUCLID"); snprintf(value, 16, tr.euclidOn ? "ON" : "OFF"); break;
    case kFieldProb: snprintf(name, 16, "PROB"); snprintf(value, 16, "%d%%", tr.probability); break;
    case kFieldVelocity: snprintf(name, 16, "VELOCITY"); snprintf(value, 16, "%d", tr.velocity); break;
    case kFieldAccent: snprintf(name, 16, "ACCENT"); snprintf(value, 16, "%d", tr.accent); break;
    case kFieldSwing: snprintf(name, 16, "SWING"); snprintf(value, 16, "%d", tr.swing); break;
    case kFieldBars: snprintf(name, 16, "BARS"); snprintf(value, 16, "%d", pat().bars); break;
    case kFieldBpm:
        snprintf(name, 16, "BPM");
        snprintf(value, 16, "%d.%d", pat().bpmTenths / 10, pat().bpmTenths % 10);
        break;
    case kFieldMaster:
        snprintf(name, 16, "MASTER");
        snprintf(value, 16, "%d", (int)(ferdEngine.masterLevelValue() * 100.0f + 0.5f));
        *bar = ferdEngine.masterLevelValue();
        break;
    case kFieldVolume:
        snprintf(name, 16, "VOLUME");
        snprintf(value, 16, "%d", settings.volume);
        *bar = settings.volume / 100.0f;
        break;
    case kFieldStepVel:
    {
        const uint8_t v = tr.steps[cursor].velocity;
        snprintf(name, 16, "STEP VELO");
        if (v == fd::kUseTrack)
            snprintf(value, 16, "TRACK");
        else
            snprintf(value, 16, "%d", v);
        break;
    }
    case kFieldStepProb:
    {
        const uint8_t v = tr.steps[cursor].probability;
        snprintf(name, 16, "STEP PROB");
        if (v == fd::kUseTrack)
            snprintf(value, 16, "TRACK");
        else
            snprintf(value, 16, "%d%%", v);
        break;
    }
    case kFieldStepAccent:
        snprintf(name, 16, "ACCENT");
        snprintf(value, 16, (tr.steps[cursor].flags & fd::kStepAccent) ? "ON" : "OFF");
        break;
    case kFieldStepAlt:
        snprintf(name, 16, selected == fd::kCymbal ? "CRASH" : "ALT SOUND");
        snprintf(value, 16, (tr.steps[cursor].flags & fd::kStepAlt) ? "ON" : "OFF");
        break;
    case kFieldNone: name[0] = 0; break;
    default:
        if (f >= kFieldSh0 && f < (int)kFieldSh0 + (int)fd::kShParamCount)
        {
            const int k = f - kFieldSh0;
            const uint8_t v = pat().sherman[k];
            static const char* const names[fd::kShParamCount] = { "SHERMAN", "INPUT",  "FREQ 1", "RESO 1",
                                                                  "FREQ 2",  "RESO 2", "ENV>F1", "HARMON",
                                                                  "ENV>F2",  "SERIAL", "DECAY",  "GATE" };
            snprintf(name, 16, "%s", names[k]);
            switch (k)
            {
            case fd::kShOn: snprintf(value, 16, v ? "ON" : "OFF"); break;
            case fd::kShHarm: snprintf(value, 16, "%s", kHarmNames[v > 11 ? 11 : v]); break;
            case fd::kShGate: snprintf(value, 16, "%s", v >= 8 ? "ALL" : kShortNames[v]); break;
            case fd::kShEnv1:
            case fd::kShEnv2: snprintf(value, 16, "%+d", (int)v - 64); break;
            case fd::kShFreq1:
            case fd::kShFreq2:
            {
                // FREQ knob law of the model: 2 Hz .. ~12 kHz in octaves
                const float hz = exp2f(1.0f + 12.6f * (v / 127.0f));
                if (hz >= 1000.0f)
                    snprintf(value, 16, "%d.%dk", (int)(hz / 1000.0f), (int)(hz / 100.0f) % 10);
                else
                    snprintf(value, 16, "%d", (int)hz);
                *bar = v / 127.0f;
                break;
            }
            default:
                snprintf(value, 16, "%d", v);
                *bar = v / 127.0f;
                break;
            }
            return;
        }
        if (f >= kFieldDist0 && f < (int)kFieldDist0 + (int)fd::kDistTypeCount)
        {
            const int d = f - kFieldDist0;
            snprintf(name, 16, "%s", fd::distName(d));
            if (tr.dist[d])
                snprintf(value, 16, "%d", tr.dist[d]);
            else
                snprintf(value, 16, "OFF");
            *bar = tr.dist[d] / (float)fd::kDistLevels;
        }
        else
            snprintf(name, 16, "?");
        break;
    }
}

// Cymbal: an accented step above full velocity plays the crash (fd_voices).
bool crashStep(const fd::Track& tr, int step)
{
    if (&tr != &pat().tracks[fd::kCymbal])
        return false;
    const fd::Step& s = tr.steps[step];
    if (!(s.flags & fd::kStepAccent))
        return false;
    const int vel = s.velocity != fd::kUseTrack ? s.velocity : tr.velocity;
    return vel * (1.0f / 127.0f) * (1.0f + tr.accent * 0.005f) > 1.0f;
}

int ringWindow(int length, int focus, int* shown)
{
    if (length <= 64)
    {
        *shown = length;
        return 0;
    }
    if (focus < 0)
        focus = 0;
    const int first = (focus / 64) * 64;
    *shown = (length - first) < 64 ? (length - first) : 64;
    return first;
}

// ---------------------------------------------------------------- drawing
void drawHeader(const char* title)
{
    gfx::color(kText);
    gfx::text(10, 14, gfx::kMedium, gfx::kCenterY, title);
    char buf[40];
    const fd::EngineStatus& st = ferdEngine.status();
    snprintf(buf, sizeof(buf), "%s  DSP %d%%", st.playing ? "PLAY" : "STOP", (shownLoad + 5) / 10);
    gfx::color(ferdPeakLoadPermille() > 700 ? kAccent : kTextDim);
    gfx::text(790, 14, gfx::kSmall, gfx::kCenterY | gfx::kRight, buf);
    if (message[0])
    {
        gfx::color(kGreen);
        gfx::text(400, 14, gfx::kSmall, gfx::kCenter, message);
    }
    if (powerOffPct >= 0)
    {
        gfx::color(kAccent);
        gfx::rect(0, 0, (int16_t)(8 * clampi(powerOffPct, 0, 100)), 3);
    }
}

void drawBottomLabels(const char* const* labels, int highlight)
{
    for (int i = 0; i < 8; i++)
    {
        const int16_t x0 = (int16_t)(i * 100 + 3);
        gfx::color(i == highlight ? kHighlight : kBarBg);
        gfx::rect(x0, 444, (int16_t)(x0 + 94), 478);
        gfx::color(i == highlight ? kWhite : kTextDim);
        gfx::text((int16_t)(x0 + 47), 461, gfx::kSmall, gfx::kCenter, labels[i]);
    }
}

void drawCircle(bool detail)
{
    const fd::Pattern& p = pat();
    const fd::EngineStatus& st = ferdEngine.status();
    const int16_t cx = 235, cy = 236;
    const float outer = 190.0f, inner = 70.0f;
    const float spacing = (outer - inner) / (fd::kInstrumentCount - 1);

    for (int t = 0; t < fd::kInstrumentCount; t++)
    {
        const fd::Track& tr = p.tracks[t];
        const bool sel = t == selected;
        const float radius = outer - spacing * t;
        const int play = st.playing ? st.trackPos[t] : -1;
        int shown = 0;
        const int first = ringWindow(tr.length, sel ? cursor : (play >= 0 ? play : 0), &shown);
        if (shown <= 0)
            continue;
        float dot = (sel ? 5.0f : 3.2f);
        const float room = 6.2831853f * radius / shown * 0.42f;
        if (room < dot)
            dot = room < 1.4f ? 1.4f : room;

        // Drawn in passes by kind, so colour and size are set once per pass:
        // a frame only holds ~2040 words.
        enum Kind : uint8_t
        {
            kEmpty,
            kOff,
            kEuclidHit,
            kManualHit,
            kAltHit,
            kAccentHit,
            kMutedHit,
            kPlayNow,
            kKinds
        };
        static const uint32_t kKindColor[kKinds] = { 0, kMuted, kEuclid, 0, kAlt, kAccent, kMuted, kPlayhead };
        uint8_t kinds[64];
        for (int i = 0; i < shown; i++)
        {
            const int step = first + i;
            const fd::Step& s = tr.steps[step];
            Kind k;
            if (step == play)
                k = kPlayNow;
            else if (fd::stepPlays(tr, step))
                k = tr.mute ? kMutedHit
                            : (s.flags & fd::kStepAccent)
                                ? kAccentHit
                                : (s.flags & fd::kStepAlt) ? kAltHit
                                                           : ((s.flags & fd::kStepOn) && !fd::isEuclidHit(tr, step)) ? kManualHit
                                                                                                                       : kEuclidHit;
            else
                k = (s.flags & fd::kStepOff) && fd::isEuclidHit(tr, step) ? kOff : kEmpty;
            kinds[i] = k;
        }
        gfx::pointsBegin();
        for (int k = 0; k < kKinds; k++)
        {
            if (k == kEmpty && !detail && !sel)
                continue; // simplified frame: empty steps only on the selected ring
            uint32_t c = kKindColor[k];
            float size = dot;
            if (k == kEmpty || k == kOff)
            {
                size = dot * 0.45f;
                if (k == kEmpty)
                    c = sel ? kRing : kDim;
            }
            if (k == kManualHit)
                c = sel ? kWhite : kHit;
            if (k == kAccentHit)
                size = dot * 1.35f;
            if (k == kPlayNow)
                size = dot * 1.4f;
            bool started = false;
            for (int i = 0; i < shown; i++)
            {
                if (kinds[i] != k)
                    continue;
                if (!started)
                {
                    gfx::color(c);
                    started = true;
                }
                const float a = -1.5707963f + 6.2831853f * (float)i / shown;
                gfx::point((int16_t)(cx + cosf(a) * radius), (int16_t)(cy + sinf(a) * radius), size);
            }
        }
        gfx::pointsEnd();

        if (sel && cursor >= first && cursor < first + shown)
        {
            const float a = -1.5707963f + 6.2831853f * (float)(cursor - first) / shown;
            const int16_t x = (int16_t)(cx + cosf(a) * radius), y = (int16_t)(cy + sinf(a) * radius);
            gfx::color(kGreen);
            gfx::line(x - 8, y - 8, x + 8, y + 8, 1.5f);
            gfx::line(x - 8, y + 8, x + 8, y - 8, 1.5f);
        }
        gfx::color(sel ? kWhite : kTextDim);
        gfx::text(cx - 14, (int16_t)(cy - radius), gfx::kSmall, gfx::kCenterY | gfx::kRight, kShortNames[t]);
    }

    char buf[24];
    snprintf(buf, sizeof(buf), "%d.%d", p.bpmTenths / 10, p.bpmTenths % 10);
    gfx::color(kText);
    gfx::text(cx, cy - 14, gfx::kLarge, gfx::kCenter, buf);
    snprintf(buf, sizeof(buf), "%s%s", st.playing ? "PLAY" : "STOP", rec ? "  REC" : "");
    gfx::color(rec ? kAccent : (st.playing ? kGreen : kTextDim));
    gfx::text(cx, cy + 14, gfx::kSmall, gfx::kCenter, buf);
    snprintf(buf, sizeof(buf), "%d BAR%s", p.bars, p.bars > 1 ? "S" : "");
    gfx::color(kTextDim);
    gfx::text(cx, cy + 32, gfx::kSmall, gfx::kCenter, buf);
}

void drawPanel()
{
    const fd::Track& tr = track();
    const int16_t x0 = 480, x1 = 795;
    char buf[48];

    snprintf(buf, sizeof(buf), "%d %s%s", selected + 1, fd::instrumentName(selected), tr.mute ? "  MUTED" : "");
    gfx::color(kWhite);
    gfx::text(x0 + 4, 46, gfx::kMedium, gfx::kCenterY, buf);
    const fd::Step& cs = tr.steps[cursor];
    snprintf(buf, sizeof(buf), "STEP %d%s%s%s", cursor + 1, fd::stepPlays(tr, cursor) ? " ON" : " --",
             (cs.flags & fd::kStepAccent) ? " ACC" : "", (cs.flags & fd::kStepAlt) ? " ALT" : "");
    gfx::color(kText);
    gfx::text(x0 + 4, 66, gfx::kSmall, gfx::kCenterY, buf);

    gfx::color(kEuclid);
    gfx::text(x0 + 4, 90, gfx::kMedium, gfx::kCenterY, kPageNames[page]);
    gfx::color((playLayer || shift) ? kGreen : kTextDim);
    gfx::text(x1 - 4, 90, gfx::kSmall, gfx::kCenterY | gfx::kRight, (playLayer || shift) ? "PADS: PLAY" : "PADS: FX MATRIX");

    const int16_t top = 106, rowH = 26;
    for (int i = 0; i < 8; i++)
    {
        const int f = kPageFields[page][i];
        if (f == kFieldNone)
            continue;
        char name[16], value[16];
        float bar;
        bool locked;
        fieldText(f, name, value, &bar, &locked);
        const int16_t y = (int16_t)(top + i * rowH);
        if (i == slot)
        {
            gfx::color(shift && f < fd::kParamCount ? 0x103A18 : kHighlight);
            gfx::rect(x0, y, x1, (int16_t)(y + rowH - 2));
        }
        if (bar >= 0.0f)
        {
            gfx::color(locked ? kGreen : 0x5A4020);
            gfx::rect(x0 + 130, (int16_t)(y + 8), (int16_t)(x0 + 130 + bar * 110.0f), (int16_t)(y + rowH - 10));
        }
        gfx::color(i == slot ? kWhite : kText);
        gfx::text(x0 + 4, (int16_t)(y + rowH / 2), gfx::kMedium, gfx::kCenterY, name);
        gfx::text(x1 - 4, (int16_t)(y + rowH / 2), gfx::kMedium, gfx::kCenterY | gfx::kRight, value);
    }

    // Step grid of the selected track: 4 rows of 16 = one row per bar.
    // Gate = filled cell (orange: Euclid, white: manual), accent = red cap,
    // alt sound = cyan foot, p-lock = green corner, playhead = red frame,
    // cursor = green frame.
    const fd::EngineStatus& st = ferdEngine.status();
    const int play = st.playing ? st.trackPos[selected] : -1;
    const int first = tr.length > 64 ? (cursor / 64) * 64 : 0;
    const int16_t gy = (int16_t)(top + 8 * rowH + 4);
    const int16_t cw = 19, ch = 25;
    const int16_t gx = (int16_t)(x0 + 4);
    auto cellX = [&](int i) { return (int16_t)(gx + (i % 16) * cw + ((i % 16) / 4) * 2); };
    auto cellY = [&](int i) { return (int16_t)(gy + (i / 16) * ch); };
    const int count = (tr.length - first) < 64 ? (tr.length - first) : 64;

    // Pass 1: gates (by colour), empty steps and Euclid hits muted by hand.
    // Pass 2: accent caps, alt feet, p-lock corners. All in one RECTS batch.
    gfx::rectsBegin();
    for (int pass = 0; pass < 6; pass++)
    {
        bool started = false;
        for (int i = 0; i < count; i++)
        {
            const int step = first + i;
            const fd::Step& s = tr.steps[step];
            const bool plays = fd::stepPlays(tr, step);
            const bool euclid = fd::isEuclidHit(tr, step);
            const bool manual = (s.flags & fd::kStepOn) && !euclid;
            bool lock = false;
            for (int k = 0; k < fd::kParamCount; k++)
                lock = lock || s.lock[k] != fd::kNoLock;
            bool draw = false;
            uint32_t c = 0;
            const int16_t x = cellX(i), y = cellY(i);
            int16_t ax = (int16_t)(x + 1), ay = (int16_t)(y + 1), bx = (int16_t)(x + cw - 3), by = (int16_t)(y + ch - 3);
            switch (pass)
            {
            case 0: draw = plays && !manual; c = tr.mute ? kMuted : kEuclid; break;
            case 1: draw = plays && manual; c = tr.mute ? kMuted : kWhite; break;
            case 2:
                draw = !plays;
                c = (euclid && (s.flags & fd::kStepOff)) ? kMuted : kDim;
                ax = (int16_t)(x + 6);
                ay = (int16_t)(y + ch / 2 - 3);
                bx = (int16_t)(x + cw - 8);
                by = (int16_t)(y + ch / 2 + 1);
                break;
            case 3: draw = plays && (s.flags & fd::kStepAccent); c = kAccent; by = (int16_t)(y + 6); break;
            case 4: draw = plays && ((s.flags & fd::kStepAlt) || crashStep(tr, step)); c = kAlt; ay = (int16_t)(y + ch - 8); break;
            case 5: draw = lock; c = kGreen; ax = (int16_t)(x + cw - 7); ay = (int16_t)(y + ch - 7); break;
            }
            if (!draw)
                continue;
            if (pass == 2 || !started)
            {
                gfx::color(c); // pass 2 mixes two colours; gfx skips repeats
                started = true;
            }
            gfx::rectAdd(ax, ay, bx, by);
        }
    }
    gfx::rectsEnd();

    for (int which = 0; which < 2; which++)
    {
        const int step = which == 0 ? play : cursor;
        if (step < first || step >= first + count)
            continue;
        const int16_t x = cellX(step - first), y = cellY(step - first);
        const int16_t r = (int16_t)(x + cw - 2), b2 = (int16_t)(y + ch - 2);
        gfx::color(which == 0 ? kPlayhead : kGreen);
        gfx::line(x, y, r, y, 1.0f);
        gfx::line(r, y, r, b2, 1.0f);
        gfx::line(r, b2, x, b2, 1.0f);
        gfx::line(x, b2, x, y, 1.0f);
    }
}

void drawDrum(bool detail)
{
    gfx::begin(kBg);
    drawHeader("FERDINATOR");
    drawCircle(detail);
    drawPanel();
    static char labels[8][16];
    static const char* ptrs[8];
    int hl = -1;
    for (int i = 0; i < 8; i++)
    {
        char value[16];
        float bar;
        bool locked;
        fieldText(kPageFields[page][i], labels[i], value, &bar, &locked);
        ptrs[i] = labels[i];
        if (i == slot)
            hl = i;
    }
    drawBottomLabels(ptrs, hl);
    if (gfx::end())
        return;
    if (detail)
    {
        drawDrum(false); // too many words for one frame: draw it lighter
        return;
    }
    gfx::begin(kBg);
    drawHeader("FERDINATOR");
    gfx::color(kAccent);
    gfx::text(400, 240, gfx::kMedium, gfx::kCenter, "display list full - simplify the pattern view");
    gfx::end();
}

int sysItemCount()
{
    return kSysFirstFirmware + firmwareCount;
}

void drawSystem()
{
    gfx::begin(kBg);
    drawHeader("FERDINATOR  SYSTEM");
    char buf[64];
    int16_t y = 60;
    const int rowH = 26;
    for (int i = 0; i < sysItemCount(); i++)
    {
        if (i == kSysFirstFirmware)
        {
            y = (int16_t)(y + 10);
            gfx::color(kTextDim);
            gfx::text(20, (int16_t)(y + 10), gfx::kSmall, gfx::kCenterY,
                      "SWITCH FIRMWARE  (/Firmware on the SD card, INSERT twice to flash)");
            y = (int16_t)(y + 24);
        }
        if (i == sysItem)
        {
            gfx::color(confirmItem == i ? 0x4A1010 : kHighlight);
            gfx::rect(10, y, 790, (int16_t)(y + rowH - 2));
        }
        gfx::color(i == sysItem ? kWhite : kText);
        switch (i)
        {
        case kSysVolume: snprintf(buf, sizeof(buf), "VOLUME  %d", settings.volume); break;
        case kSysSlot:
            snprintf(buf, sizeof(buf), "PATTERN SLOT  %d%s", settings.slot,
                     storage::slotExists(settings.slot) ? "" : "  (empty)");
            break;
        case kSysSave: snprintf(buf, sizeof(buf), "SAVE PATTERN TO SLOT %d", settings.slot); break;
        case kSysLoad: snprintf(buf, sizeof(buf), "LOAD PATTERN FROM SLOT %d", settings.slot); break;
        case kSysNew:
            snprintf(buf, sizeof(buf), "%s", confirmItem == kSysNew ? "NEW PATTERN - press INSERT again" : "NEW PATTERN");
            break;
        default:
        {
            const char* name = firmwares[i - kSysFirstFirmware];
            if (confirmItem == i)
                snprintf(buf, sizeof(buf), "FLASH %s ?  INSERT again = yes", name);
            else
                snprintf(buf, sizeof(buf), "%s", name);
        }
        }
        gfx::text(24, (int16_t)(y + rowH / 2 - 1), gfx::kMedium, gfx::kCenterY, buf);
        y = (int16_t)(y + rowH);
        if (y > 420)
            break;
    }
    if (firmwareCount == 0)
    {
        gfx::color(kTextDim);
        gfx::text(24, (int16_t)(y + 40), gfx::kSmall, gfx::kCenterY,
                  storage::cardPresent() ? "no PolyendTrac*.ptf files in /Firmware" : "no SD card");
    }
    gfx::color(kTextDim);
    snprintf(buf, sizeof(buf), "Ferdinator %s  -  recovery: pinhole on the bottom + a .ptf in /Firmware",
             FERD_VERSION_STRING);
    gfx::text(400, 428, gfx::kSmall, gfx::kCenter, buf);
    static const char* const labels[8] = { "", "", "", "", "", "", "", "BACK" };
    drawBottomLabels(labels, -1);
    gfx::end();
}

// ---------------------------------------------------------------- pads
bool padsPlayLayer()
{
    return playLayer || shift;
}

void refreshLeds()
{
    const fd::Track& tr = track();
    const uint32_t now = timer->millis();
    const bool play = padsPlayLayer();
    for (int pad = 0; pad < kPadCount; pad++)
    {
        const int row = pad / kPadCols, col = pad % kPadCols;
        uint8_t level = kLedOff;
        if (!play)
        {
            // Matrix: the active level of each effect bright, the levels below it dim.
            const int lvl = tr.dist[col / 2];
            const int intensity = row + 1; // row 1 (top) = subtle
            level = lvl == intensity ? kLedBright : (lvl > intensity ? kLedDim : kLedOff);
        }
        else if (col < 8)
        {
            const fd::Track& t = pat().tracks[col];
            switch (row)
            {
            case 0:
            case 1:
                if ((int32_t)(flashUntil[col] - now) > 0)
                    level = kLedBright;
                else
                    level = col == selected ? kLedMid : kLedDim;
                break;
            case 2: level = col + 1 <= pat().bars ? (col + 1 == pat().bars ? kLedMid : kLedDim) : kLedOff; break;
            default: level = t.mute ? kLedOff : kLedDim; break;
            }
        }
        else if (row == 0 || (row == 1 && col < 10))
            level = kLedDim;
        else if (row == 1 && col == 10)
            level = tr.euclidOn ? kLedMid : kLedDim;
        if (ledCache[pad] != level)
        {
            ledCache[pad] = level;
            leds->setLed(pad, level != kLedOff, level);
        }
    }
}

// ---------------------------------------------------------------- editing
void selectInstrument(int inst)
{
    selected = (uint8_t)clampi(inst, 0, fd::kInstrumentCount - 1);
    if (cursor >= track().length)
        cursor = (int16_t)(track().length - 1);
}

void editField(int f, int delta)
{
    fd::Track& t = track();
    if (f < fd::kParamCount)
    {
        const float v = t.params[f] + delta * 0.01f;
        t.params[f] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        return;
    }
    switch (f)
    {
    case kFieldLength:
        t.length = (uint8_t)clampi(t.length + delta, 1, fd::kMaxSteps);
        if (t.euclidHits > t.length)
            t.euclidHits = t.length;
        if (t.euclidRotate >= t.length)
            t.euclidRotate = 0;
        if (cursor >= t.length)
            cursor = (int16_t)(t.length - 1);
        break;
    case kFieldHits: t.euclidHits = (uint8_t)clampi(t.euclidHits + delta, 0, t.length); break;
    case kFieldRotate: t.euclidRotate = (uint8_t)(((t.euclidRotate + delta) % t.length + t.length) % t.length); break;
    case kFieldEuclid: t.euclidOn = delta > 0; break;
    case kFieldProb: t.probability = (uint8_t)clampi(t.probability + delta, 0, 100); break;
    case kFieldVelocity: t.velocity = (uint8_t)clampi(t.velocity + delta, 1, 127); break;
    case kFieldAccent: t.accent = (uint8_t)clampi(t.accent + delta, 0, 100); break;
    case kFieldSwing: t.swing = (uint8_t)clampi(t.swing + delta, 0, 100); break;
    case kFieldBars:
        fd::setBars(pat(), pat().bars + (delta > 0 ? 1 : -1));
        if (cursor >= track().length)
            cursor = 0;
        break;
    case kFieldBpm: ferdEngine.setBpm(ferdEngine.bpm() + (float)delta); break;
    case kFieldMaster: ferdEngine.setMasterLevel(ferdEngine.masterLevelValue() + delta * 0.01f); break;
    case kFieldVolume:
        settings.volume = (uint8_t)clampi(settings.volume + delta, 0, 100);
        applyVolume();
        break;
    case kFieldStepVel:
    {
        fd::Step& s = t.steps[cursor];
        const int v = s.velocity == fd::kUseTrack ? t.velocity : s.velocity;
        s.velocity = (uint8_t)clampi(v + delta, 1, 127);
        break;
    }
    case kFieldStepProb:
    {
        fd::Step& s = t.steps[cursor];
        const int v = s.probability == fd::kUseTrack ? t.probability : s.probability;
        s.probability = (uint8_t)clampi(v + delta, 0, 100);
        break;
    }
    case kFieldStepAccent:
        if (delta > 0)
            t.steps[cursor].flags |= fd::kStepAccent;
        else
            t.steps[cursor].flags &= (uint8_t)~fd::kStepAccent;
        break;
    case kFieldStepAlt:
        if (delta > 0)
            t.steps[cursor].flags |= fd::kStepAlt;
        else
            t.steps[cursor].flags &= (uint8_t)~fd::kStepAlt;
        break;
    default:
        if (f >= kFieldSh0 && f < (int)kFieldSh0 + (int)fd::kShParamCount)
        {
            const int k = f - kFieldSh0;
            uint8_t& v = pat().sherman[k];
            if (k == fd::kShOn)
                v = delta > 0 ? 1 : 0;
            else if (k == fd::kShHarm)
                v = (uint8_t)clampi(v + (delta > 0 ? 1 : -1), 0, 11);
            else if (k == fd::kShGate)
                v = (uint8_t)clampi(v + (delta > 0 ? 1 : -1), 0, 8);
            else
                v = (uint8_t)clampi(v + delta, 0, 127);
            break;
        }
        if (f >= kFieldDist0 && f < (int)kFieldDist0 + (int)fd::kDistTypeCount)
            t.dist[f - kFieldDist0] = (uint8_t)clampi(t.dist[f - kFieldDist0] + (delta > 0 ? 1 : -1), 0, fd::kDistLevels);
        break;
    }
}

void editLock(int param, int delta)
{
    fd::Step& s = track().steps[cursor];
    const int base = s.lock[param] != fd::kNoLock ? s.lock[param] : (int)(track().params[param] * 127.0f + 0.5f);
    s.lock[param] = (uint8_t)clampi(base + delta, 0, 127);
}

void toggleStep()
{
    fd::Track& t = track();
    fd::Step& s = t.steps[cursor];
    if (fd::stepPlays(t, cursor))
    {
        s.flags &= (uint8_t)~fd::kStepOn;
        if (fd::stepPlays(t, cursor)) // still a Euclidean hit: mute it
            s.flags |= fd::kStepOff;
    }
    else if (s.flags & fd::kStepOff)
        s.flags &= (uint8_t)~fd::kStepOff;
    else
        s.flags |= fd::kStepOn;
}

void clearStep()
{
    fd::Step& s = track().steps[cursor];
    s.flags = 0;
    s.velocity = fd::kUseTrack;
    s.probability = fd::kUseTrack;
    for (int k = 0; k < fd::kParamCount; k++)
        s.lock[k] = fd::kNoLock;
}

void openSystem()
{
    screen = kScreenSystem;
    confirmItem = -1;
    firmwareCount = storage::listFirmwares(firmwares, storage::kMaxFirmwares);
    if (sysItem >= sysItemCount())
        sysItem = kSysVolume;
}

void systemAction()
{
    if (sysItem == kSysSave)
    {
        say(storage::savePattern(settings.slot, pat()) ? "PATTERN SAVED" : "SAVE FAILED");
        storage::saveSettings(settings);
    }
    else if (sysItem == kSysLoad)
    {
        say(storage::loadPattern(settings.slot, pat()) ? "PATTERN LOADED" : "NOTHING TO LOAD");
    }
    else if (sysItem == kSysNew)
    {
        if (confirmItem != kSysNew)
        {
            confirmItem = kSysNew;
            return;
        }
        const bool wasPlaying = ferdEngine.status().playing;
        ferdEngine.stop();
        fd::initPattern(pat());
        if (wasPlaying)
            ferdEngine.play();
        say("NEW PATTERN");
    }
    else if (sysItem >= kSysFirstFirmware)
    {
        if (confirmItem != sysItem)
        {
            confirmItem = (int8_t)sysItem;
            return;
        }
        // Save first: flashing restarts the machine.
        storage::savePattern(0, pat());
        storage::saveSettings(settings);
        ferdEngine.stop();
        char name[storage::kMaxNameLen];
        strncpy(name, firmwares[sysItem - kSysFirstFirmware], sizeof(name));
        say("FLASHING...");
        drawSystem();
        platform->runBootloader(name); // does not return when it works
        say("COULD NOT START THE BOOTLOADER");
    }
    confirmItem = -1;
}
} // namespace

// ================================================================ API
void init(Platform* p)
{
    platform = p;
    timer = p->getTimer();
    leds = p->getLeds();
    storage::init(p->getFileSystem());
    memset(ledCache, 0xFF, sizeof(ledCache));

    storage::loadSettings(settings);
    const bool restored = storage::loadPattern(0, pat());
    const uint8_t samples = storage::loadKitSamples();
    int n = 0;
    for (int i = 0; i < fd::kRomCount; i++)
        n += (samples >> i) & 1;
    char msg[40];
    snprintf(msg, sizeof(msg), "%s%s", restored ? "SESSION RESTORED" : "", n ? "  SD 909 SAMPLES IN USE" : "");
    say(msg);
}

float volume()
{
    return settings.volume / 100.0f;
}

void drawSplash()
{
    gfx::begin(0x000000);
    gfx::color(kWhite);
    gfx::text(400, 220, gfx::kLarge, gfx::kCenter, "FERDINATOR");
    gfx::color(kTextDim);
    gfx::text(400, 258, gfx::kSmall, gfx::kCenter, FERD_VERSION_STRING);
    gfx::end();
}

void update()
{
    const uint32_t now = timer->millis();
    const fd::EngineStatus& st = ferdEngine.status();

    if (st.stepCounter != lastStep)
    {
        lastStep = st.stepCounter;
        dirty = true;
    }
    for (int i = 0; i < fd::kInstrumentCount; i++)
        if (st.flash[i] != lastFlash[i])
        {
            lastFlash[i] = st.flash[i];
            flashUntil[i] = now + 70;
        }
    const uint16_t load = ferdLoadPermille();
    if (load / 10 != shownLoad / 10)
    {
        shownLoad = load;
        dirty = true;
    }
    if (message[0] && now - messageAt > 1800)
    {
        message[0] = 0;
        dirty = true;
    }

    refreshLeds();

    if (dirty && now - lastFrameAt >= 30 && gfx::ready())
    {
        dirty = false;
        lastFrameAt = now;
        if (screen == kScreenDrum)
            drawDrum(true);
        else
            drawSystem();
    }
}

void onButton(uint8_t b, uint8_t state)
{
    if (b == btn::kShift)
    {
        shift = state != kRelease;
        dirty = true;
        return;
    }
    // Holding an arrow repeats it.
    if (state == kHold && (b == btn::kUp || b == btn::kDown || b == btn::kLeft || b == btn::kRight))
        state = kPress;
    if (state != kPress)
        return;
    dirty = true;

    if (b == btn::kPlay)
    {
        if (ferdEngine.status().playing)
            ferdEngine.stop();
        else
            ferdEngine.play();
        ferdResetPeakLoad();
        return;
    }

    if (screen == kScreenSystem)
    {
        switch (b)
        {
        case btn::kConfig:
        case btn::kFile:
        case 7: screen = kScreenDrum; break;
        case btn::kPattern: screen = kScreenDrum; page = kPagePattern; slot = 0; break;
        case btn::kParams: screen = kScreenDrum; page = kPageParams; slot = 1; break;
        case btn::kUp: sysItem = (uint8_t)clampi(sysItem - 1, 0, sysItemCount() - 1); confirmItem = -1; break;
        case btn::kDown: sysItem = (uint8_t)clampi(sysItem + 1, 0, sysItemCount() - 1); confirmItem = -1; break;
        case btn::kInsert: systemAction(); break;
        default: break;
        }
        return;
    }

    switch (b)
    {
    case btn::kPattern: page = kPagePattern; slot = 0; break;
    case btn::kParams: page = kPageParams; slot = 1; break;
    case btn::kFx:
        // FX cycles: distortion -> Sherman 1/2 -> Sherman 2/2 -> distortion
        page = page == kPageFx ? kPageSherman : (page == kPageSherman ? kPageSherman2 : kPageFx);
        slot = 0;
        break;
    case btn::kVol: page = kPageStep; slot = 0; break;
    case btn::kMaster: page = kPageMaster; slot = 0; break;
    case btn::kConfig: openSystem(); break;
    case btn::kFile:
        openSystem();
        sysItem = kSysSlot;
        break;
    case btn::kPerformance:
        playLayer = !playLayer;
        say(playLayer ? "PADS: PLAY LAYER" : "PADS: FX MATRIX");
        break;
    case btn::kInstr: selectInstrument((selected + (shift ? fd::kInstrumentCount - 1 : 1)) % fd::kInstrumentCount); break;
    case btn::kUp: selectInstrument(selected - 1); break;
    case btn::kDown: selectInstrument(selected + 1); break;
    case btn::kNote: track().steps[cursor].flags ^= fd::kStepAlt; break;
    case btn::kRec:
        rec = !rec;
        say(rec ? "REC ON" : "REC OFF");
        break;
    case btn::kLeft:
    case btn::kRight:
    {
        const int len = track().length;
        const int dir = b == btn::kLeft ? -1 : 1;
        cursor = (int16_t)(((cursor + dir * (shift ? fd::kStepsPerBar : 1)) % len + len) % len);
        break;
    }
    case btn::kInsert:
        if (shift)
            track().steps[cursor].flags ^= fd::kStepAccent;
        else
            toggleStep();
        break;
    case btn::kDelete:
        clearStep();
        say("STEP CLEARED");
        break;
    case btn::kCopy:
        if (shift)
        {
            if (clipboardLength == 0)
            {
                say("NOTHING COPIED");
                break;
            }
            fd::Track& t = track();
            memcpy(t.steps, clipboard, sizeof(clipboard));
            t.length = clipboardLength;
            if (cursor >= t.length)
                cursor = 0;
            say("STEPS PASTED");
        }
        else
        {
            memcpy(clipboard, track().steps, sizeof(clipboard));
            clipboardLength = track().length;
            say("STEPS COPIED");
        }
        break;
    case btn::kSong:
    case btn::kSampleLoad:
    case btn::kSamplePlay:
    case btn::kSampleEdit:
    case btn::kSampleRec: say("NOT USED IN FERDINATOR"); break;
    default:
        if (b < 8 && kPageFields[page][b] != kFieldNone)
            slot = b;
        break;
    }
}

void onPad(uint8_t pad, bool pressed)
{
    if (!pressed || pad >= kPadCount)
        return;
    dirty = true;
    const int row = pad / kPadCols, col = pad % kPadCols;
    fd::Track& t = track();

    if (!padsPlayLayer())
    {
        // Distortion matrix of the selected instrument.
        const int type = col / 2;
        const int intensity = row + 1; // top row subtle .. bottom row maximum
        t.dist[type] = (uint8_t)(t.dist[type] == intensity ? 0 : intensity);
        char msg[32];
        if (t.dist[type])
            snprintf(msg, sizeof(msg), "%s %s  %s %d", kShortNames[selected], fd::instrumentName(selected),
                     fd::distName(type), t.dist[type]);
        else
            snprintf(msg, sizeof(msg), "%s %s  %s OFF", kShortNames[selected], fd::instrumentName(selected),
                     fd::distName(type));
        say(msg);
        return;
    }

    if (col < 8)
    {
        const int inst = col;
        fd::Track& it = pat().tracks[inst];
        switch (row)
        {
        case 0:
        case 1:
        {
            // The original Tracker's pads are not velocity sensitive: use the track velocity.
            const bool alt = row == 1;
            ferdEngine.trigger(inst, it.velocity * (1.0f / 127.0f), alt);
            if (rec && ferdEngine.status().playing)
            {
                const int p = ferdEngine.status().trackPos[inst];
                if (p >= 0 && p < it.length)
                {
                    fd::Step& s = it.steps[p];
                    s.flags = (uint8_t)((s.flags & ~fd::kStepOff) | fd::kStepOn | (alt ? fd::kStepAlt : 0));
                }
            }
            selectInstrument(inst);
            break;
        }
        case 2:
            fd::setBars(pat(), inst + 1);
            if (cursor >= track().length)
                cursor = 0;
            break;
        default:
            it.mute = !it.mute;
            say(it.mute ? "MUTED" : "UNMUTED");
            break;
        }
        return;
    }

    // Columns 9-12: Euclid controls of the selected track.
    if (row == 0)
    {
        if (col < 10)
            editField(kFieldHits, col == 8 ? -1 : 1);
        else
            editField(kFieldRotate, col == 10 ? -1 : 1);
    }
    else if (row == 1)
    {
        if (col < 10)
            editField(kFieldLength, col == 8 ? -1 : 1);
        else if (col == 10)
            t.euclidOn = !t.euclidOn;
    }
}

void onEncoder(int16_t delta)
{
    dirty = true;
    if (screen == kScreenSystem)
    {
        if (sysItem == kSysVolume)
        {
            settings.volume = (uint8_t)clampi(settings.volume + delta, 0, 100);
            applyVolume();
        }
        else if (sysItem == kSysSlot)
        {
            settings.slot = (uint8_t)clampi(settings.slot + (delta > 0 ? 1 : -1), 1, storage::kSlots);
        }
        return;
    }
    const uint8_t f = curField();
    if (f == kFieldNone)
        return;
    if (shift && f < fd::kParamCount)
        editLock(f, delta);
    else
        editField(f, delta);
}

void onCardChange(bool inserted)
{
    if (screen == kScreenSystem)
        openSystem();
    if (inserted)
    {
        const uint8_t samples = storage::loadKitSamples();
        int n = 0;
        for (int i = 0; i < fd::kRomCount; i++)
            n += (samples >> i) & 1;
        char msg[32];
        snprintf(msg, sizeof(msg), n ? "SD IN  909 SAMPLES %d/4" : "SD CARD IN", n);
        say(msg);
    }
    else
    {
        // The samples stay in memory; nothing to unload.
        say("SD CARD OUT");
    }
}

void setPowerOffProgress(int pct)
{
    if (pct != powerOffPct)
    {
        powerOffPct = pct;
        dirty = true;
    }
}

void beforePowerOff()
{
    ferdEngine.stop();
    storage::savePattern(0, pat());
    storage::saveSettings(settings);
    gfx::begin(0x000000);
    gfx::color(kTextDim);
    gfx::text(400, 240, gfx::kMedium, gfx::kCenter, "saved - bye");
    gfx::end();
}

} // namespace ui
