#include "ferdinator/ferdControls.h"

#include "AudioFerdinator.h"
#include "FT812.h"
#include "display.h"
#include "ferdinator/ferdinator.h"

#include <math.h>
#include <stdio.h>

namespace
{
// Fixed palette: readable on every theme's (dark) background.
constexpr uint32_t kDim = 0x2A2A2A;
constexpr uint32_t kRing = 0x555555;
constexpr uint32_t kHit = 0xB0B0B0;
constexpr uint32_t kHitSelected = 0xFFFFFF;
constexpr uint32_t kEuclid = 0xFFA030;
constexpr uint32_t kAccent = 0xFF4040;
constexpr uint32_t kAlt = 0x40D0FF;
constexpr uint32_t kMuted = 0x702020;
constexpr uint32_t kPlayhead = 0xFF2020;
constexpr uint32_t kCursor = 0x30FF60;
constexpr uint32_t kText = 0xD0D0D0;
constexpr uint32_t kTextDim = 0x707070;
constexpr uint32_t kHighlight = 0x3A2A10;

const char* const kShortNames[fd::kInstrumentCount] = { "BD", "SD", "HH", "CP", "RS", "TM", "CY", "PC" };

inline int16_t fontHandle(int idx)
{
    return fonts[idx].handle;
}
} // namespace

int ferdRingWindow(int length, int focus, int* shown)
{
    if (length <= 32)
    {
        *shown = length;
        return 0;
    }
    if (focus < 0)
        focus = 0;
    const int first = (focus / 16) * 16;
    *shown = (length - first) < 16 ? (length - first) : 16;
    return first;
}

//=============================================================================
FerdCircleControl::FerdCircleControl(strControlProperties* properties)
  : cDisplayControl(controlIdSimpleBox, 1)
{
    if (properties)
    {
        posX = properties->x;
        posY = properties->y;
        width = properties->w;
        height = properties->h;
        style = properties->style;
    }
}

void FerdCircleControl::update()
{
    const FerdViewState& v = ferdinator.view;
    const fd::Pattern& pat = ferdEngine.pattern();
    const fd::EngineStatus& st = ferdEngine.status();

    const int16_t cx = posX + width / 2;
    const int16_t cy = posY + height / 2;
    const float outer = (float)((width < height ? width : height) / 2 - 14);
    const float inner = outer * 0.36f;
    const float spacing = (outer - inner) / (fd::kInstrumentCount - 1);

    API_SAVE_CONTEXT();
    API_BLEND_FUNC(SRC_ALPHA, ONE_MINUS_SRC_ALPHA);

    for (int t = 0; t < fd::kInstrumentCount; t++)
    {
        const fd::Track& tr = pat.tracks[t];
        const bool sel = (t == v.selected);
        const float radius = outer - spacing * t;
        const int play = st.playing ? st.trackPos[t] : -1;
        int shown = 0;
        const int first = ferdRingWindow(tr.length, sel ? v.cursor : (play >= 0 ? play : 0), &shown);
        if (shown <= 0)
            continue;

        const float dotBase = sel ? 5.0f : 3.0f;
        float perStep = (6.2831853f * radius) / shown * 0.38f;
        float dot = dotBase < perStep ? dotBase : perStep;
        if (dot < 1.5f)
            dot = 1.5f;

        // Ring guide
        API_COLOR(sel ? kRing : kDim);
        API_POINT_SIZE((uint16_t)(1.0f * 16));
        API_BEGIN(FTPOINTS);
        for (int i = 0; i < shown; i++)
        {
            const float a = -1.5707963f + 6.2831853f * ((float)i + 0.5f) / shown;
            API_VERTEX2F(cx + (int16_t)(cosf(a) * radius), cy + (int16_t)(sinf(a) * radius));
        }
        API_END();

        // Steps
        API_BEGIN(FTPOINTS);
        for (int i = 0; i < shown; i++)
        {
            const int step = first + i;
            const fd::Step& s = tr.steps[step];
            const bool plays = fd::stepPlays(tr, step);
            const bool euclid = fd::isEuclidHit(tr, step);
            uint32_t color;
            float size = dot;
            if (plays)
            {
                if (s.flags & fd::kStepAccent)
                    color = kAccent;
                else if (s.flags & fd::kStepAlt)
                    color = kAlt;
                else if ((s.flags & fd::kStepOn) && !euclid)
                    color = sel ? kHitSelected : kHit;
                else
                    color = kEuclid;
                if (tr.mute)
                    color = kMuted;
            }
            else if (euclid && (s.flags & fd::kStepOff))
            {
                color = kMuted;
                size = dot * 0.6f;
            }
            else
            {
                color = kDim;
                size = dot * 0.5f;
            }
            if (step == play)
            {
                color = kPlayhead;
                size = dot * 1.4f;
            }
            const float a = -1.5707963f + 6.2831853f * (float)i / shown;
            API_COLOR(color);
            API_POINT_SIZE((uint16_t)(size * 16));
            API_VERTEX2F(cx + (int16_t)(cosf(a) * radius), cy + (int16_t)(sinf(a) * radius));
        }
        API_END();

        if (sel && v.cursor >= first && v.cursor < first + shown)
        {
            const float a = -1.5707963f + 6.2831853f * (float)(v.cursor - first) / shown;
            const int16_t x = cx + (int16_t)(cosf(a) * radius);
            const int16_t y = cy + (int16_t)(sinf(a) * radius);
            API_COLOR(kCursor);
            API_LINE_WIDTH(24);
            API_BEGIN(LINES);
            API_VERTEX2F(x - 9, y - 9);
            API_VERTEX2F(x + 9, y + 9);
            API_VERTEX2F(x - 9, y + 9);
            API_VERTEX2F(x + 9, y - 9);
            API_END();
        }

        // Ring label, left of the top
        API_COLOR(sel ? kHitSelected : kTextDim);
        API_CMD_TEXT(cx - 14, cy - (int16_t)radius, fontHandle(4), OPT_CENTERY | OPT_RIGHTX,
                     kShortNames[t]);
    }

    // Centre: tempo and transport
    char buf[24];
    const int bpm10 = pat.bpmTenths;
    snprintf(buf, sizeof(buf), "%d.%d", bpm10 / 10, bpm10 % 10);
    API_COLOR(kText);
    API_CMD_TEXT(cx, cy - 12, fontHandle(3), OPT_CENTERX | OPT_CENTERY, buf);
    API_COLOR(st.playing ? kCursor : kTextDim);
    snprintf(buf, sizeof(buf), "%s%s", st.playing ? "PLAY" : "STOP", v.rec ? " REC" : "");
    API_CMD_TEXT(cx, cy + 10, fontHandle(4), OPT_CENTERX | OPT_CENTERY, buf);
    snprintf(buf, sizeof(buf), "%d BAR%s", pat.bars, pat.bars > 1 ? "S" : "");
    API_COLOR(kTextDim);
    API_CMD_TEXT(cx, cy + 28, fontHandle(4), OPT_CENTERX | OPT_CENTERY, buf);

    API_RESTORE_CONTEXT();
}

//=============================================================================
FerdPanelControl::FerdPanelControl(strControlProperties* properties)
  : cDisplayControl(controlIdSimpleBox, 1)
{
    if (properties)
    {
        posX = properties->x;
        posY = properties->y;
        width = properties->w;
        height = properties->h;
        style = properties->style;
    }
}

void FerdPanelControl::update()
{
    const FerdViewState& v = ferdinator.view;
    const fd::Pattern& pat = ferdEngine.pattern();
    const fd::Track& tr = pat.tracks[v.selected];
    char buf[48];

    API_SAVE_CONTEXT();
    API_BLEND_FUNC(SRC_ALPHA, ONE_MINUS_SRC_ALPHA);

    // Header: instrument and status
    snprintf(buf, sizeof(buf), "%d %s%s", v.selected + 1, fd::instrumentName(v.selected),
             tr.mute ? "  MUTED" : "");
    API_COLOR(kHitSelected);
    API_CMD_TEXT(posX + 4, posY + 10, fontHandle(3), OPT_CENTERY, buf);

    const fd::Step& cs = tr.steps[v.cursor];
    snprintf(buf, sizeof(buf), "STEP %d%s%s%s", v.cursor + 1,
             fd::stepPlays(tr, v.cursor) ? " ON" : " --", (cs.flags & fd::kStepAccent) ? " ACC" : "",
             (cs.flags & fd::kStepAlt) ? " ALT" : "");
    API_COLOR(kText);
    API_CMD_TEXT(posX + 4, posY + 30, fontHandle(4), OPT_CENTERY, buf);

    snprintf(buf, sizeof(buf), "DSP %d%%", (v.load + 5) / 10);
    API_COLOR(v.peakLoad > 700 ? kAccent : kTextDim);
    API_CMD_TEXT(posX + width - 4, posY + 30, fontHandle(4), OPT_CENTERY | OPT_RIGHTX, buf);

    // Fields
    const int16_t top = posY + 46;
    const int16_t rowH = 17;
    for (int f = 0; f < kFieldCount; f++)
    {
        char name[16], value[16];
        float bar = -1.0f;
        bool locked = false;
        ferdFieldText(f, name, value, &bar, &locked);
        const int16_t y = top + f * rowH;
        if (f == v.field)
        {
            API_COLOR(v.shift && f < fd::kParamCount ? 0x103A18 : kHighlight);
            API_BEGIN(RECTS);
            API_VERTEX2F(posX, y);
            API_VERTEX2F(posX + width, y + rowH - 1);
            API_END();
        }
        if (bar >= 0.0f)
        {
            API_COLOR(locked ? kCursor : 0x5A4020);
            API_BEGIN(RECTS);
            API_VERTEX2F(posX + 110, y + 5);
            API_VERTEX2F(posX + 110 + (int16_t)(bar * 120.0f), y + rowH - 6);
            API_END();
        }
        API_COLOR(f == v.field ? kHitSelected : kText);
        API_CMD_TEXT(posX + 4, y + rowH / 2, fontHandle(4), OPT_CENTERY, name);
        API_CMD_TEXT(posX + width - 4, y + rowH / 2, fontHandle(4), OPT_CENTERY | OPT_RIGHTX, value);
    }

    // Distortion matrix: 6 types x 4 levels, mirrors the right half of the pads.
    const int16_t my = top + kFieldCount * rowH + 4;
    const int16_t cellW = (width - 8) / fd::kDistTypeCount;
    for (int d = 0; d < fd::kDistTypeCount; d++)
    {
        const int16_t x = posX + 4 + d * cellW;
        const int lvl = tr.dist[d];
        API_COLOR(lvl ? kEuclid : kTextDim);
        API_CMD_TEXT(x + cellW / 2, my + 6, fontHandle(4), OPT_CENTERX | OPT_CENTERY, fd::distName(d));
        for (int l = 1; l <= fd::kDistLevels; l++)
        {
            // top row = maximum, like the pads
            const int16_t y = my + 14 + (fd::kDistLevels - l) * 9;
            API_COLOR(l <= lvl ? kEuclid : kDim);
            API_BEGIN(RECTS);
            API_VERTEX2F(x + 4, y);
            API_VERTEX2F(x + cellW - 4, y + 6);
            API_END();
        }
    }

    if (v.message[0])
    {
        API_COLOR(kCursor);
        API_CMD_TEXT(posX + width - 4, posY + 10, fontHandle(4), OPT_CENTERY | OPT_RIGHTX, v.message);
    }

    API_RESTORE_CONTEXT();
}
