#include "gfx.h"

#include "DisplayDriver.h"
#include "DisplayList.h"
#include "FT812.h"
#include "Platform.h"
#include "cr_section_macros.h"
#include "display.h"

#include <string.h>

FerdDisplayShim display;

namespace gfx
{
namespace
{
constexpr uint32_t kFrameWords = 2048; // RAM_DL is 8 KB
constexpr uint8_t kFirstRomFont = 16;
constexpr uint8_t kLastRomFont = 31;
constexpr uint32_t kRomFontTablePointer = 0x2FFFFC;
constexpr uint32_t kRomFontBlockSize = 148;
constexpr int kFontSlots = 3;

__NOINIT(EXTERNAL_RAM) uint32_t frameWords[kFrameWords];
uint8_t fontMetrics[kFontSlots][displayList::kFontMetricsSize];
uint8_t fontKept[kFontSlots] = { 0, 0, 0 };
uint8_t fontNext = 0;

DisplayDriver* drv = nullptr;
Timer* tmr = nullptr;
bool swapPending = false;
uint32_t swapAt = 0;
uint32_t words = 0;
// Skip redundant state words: a frame only holds ~2040 of them.
uint32_t curColor = 0xFFFFFFFFu;
uint16_t curPointSize = 0xFFFF;
uint16_t curLineWidth = 0xFFFF;

const uint8_t* metricsFor(uint8_t handle)
{
    if (handle < kFirstRomFont || handle > kLastRomFont || drv == nullptr)
        return nullptr;
    for (int i = 0; i < kFontSlots; i++)
        if (fontKept[i] == handle)
            return fontMetrics[i];
    const int slot = fontNext;
    fontNext = (uint8_t)((fontNext + 1) % kFontSlots);
    uint8_t p[4];
    drv->readDataRAMG(p, sizeof(p), kRomFontTablePointer);
    const uint32_t table = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
    drv->readDataRAMG(fontMetrics[slot], sizeof(fontMetrics[slot]),
                      table + (handle - kFirstRomFont) * kRomFontBlockSize);
    fontKept[slot] = handle;
    return fontMetrics[slot];
}
} // namespace

void init(DisplayDriver* driver, Timer* timer)
{
    drv = driver;
    tmr = timer;
    display.driver = driver;
    displayList::setFontMetrics(metricsFor);
    // Read the three fonts once, outside any frame.
    metricsFor(kSmall);
    metricsFor(kMedium);
    metricsFor(kLarge);
    driver->setPowerState(true);
    driver->setBrightness(100);
}

bool ready()
{
    if (!swapPending)
        return true;
    // A swap happens at the next panel frame; don't hang if the panel is off.
    if (!drv->isDisplayListSwapPending() || tmr->millis() - swapAt > 100)
        swapPending = false;
    return !swapPending;
}

void begin(uint32_t background)
{
    displayList::capture(frameWords, kFrameWords - 1);
    curColor = 0xFFFFFFFFu;
    curPointSize = 0xFFFF;
    curLineWidth = 0xFFFF;
    API_CLEAR_COLOR(background);
    API_CLEAR(1, 1, 1);
    API_VERTEX_FORMAT(0);
}

bool end()
{
    uint32_t count = displayList::finish();
    if (count == 0)
        return false; // overflow: keep the old frame on screen, caller redraws simpler
    frameWords[count++] = FT_DISPLAY();
    while (!ready())
    {
    }
    drv->writeDisplayList(0, frameWords, count);
    drv->swapDisplayList();
    swapPending = true;
    swapAt = tmr->millis();
    words = count;
    return true;
}

uint32_t lastWords()
{
    return words;
}

void color(uint32_t rgb)
{
    if (rgb == curColor)
        return;
    curColor = rgb;
    API_COLOR(rgb);
}

void text(int16_t x, int16_t y, int16_t font, uint16_t options, const char* s)
{
    API_CMD_TEXT(x, y, font, options, s);
}

void rect(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    API_BEGIN(RECTS);
    API_VERTEX2F(x0, y0);
    API_VERTEX2F(x1, y1);
    API_END();
}

void rectsBegin()
{
    API_BEGIN(RECTS);
}

void rectAdd(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    API_VERTEX2F(x0, y0);
    API_VERTEX2F(x1, y1);
}

void rectsEnd()
{
    API_END();
}

void pointsBegin()
{
    API_BEGIN(FTPOINTS);
}

void point(int16_t x, int16_t y, float radius)
{
    const uint16_t size = (uint16_t)(radius * 16.0f);
    if (size != curPointSize)
    {
        curPointSize = size;
        API_POINT_SIZE(size);
    }
    API_VERTEX2F(x, y);
}

void pointsEnd()
{
    API_END();
}

void line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, float width)
{
    const uint16_t w = (uint16_t)(width * 16.0f);
    if (w != curLineWidth)
    {
        curLineWidth = w;
        API_LINE_WIDTH(w);
    }
    API_BEGIN(LINES);
    API_VERTEX2F(x0, y0);
    API_VERTEX2F(x1, y1);
    API_END();
}

} // namespace gfx
