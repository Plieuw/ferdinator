// Minimal FT812 renderer for the Ferdinator base firmware.
// A frame is built in MCU memory as a raw display list (text is expanded with
// the chip's ROM font metrics), written to RAM_DL and swapped. No controls,
// no themes, no fonts to load. One frame holds at most ~2040 words.
#ifndef FERD_GFX_H_
#define FERD_GFX_H_

#include <stdint.h>

class DisplayDriver;
class Timer;

namespace gfx
{
// ROM fonts of the FT812 (anti-aliased).
constexpr int16_t kSmall = 26;  // ~13 px
constexpr int16_t kMedium = 28; // ~19 px
constexpr int16_t kLarge = 30;  // ~29 px

constexpr uint16_t kLeft = 0;
constexpr uint16_t kCenterX = 512;
constexpr uint16_t kCenterY = 1024;
constexpr uint16_t kCenter = 1536;
constexpr uint16_t kRight = 2048;

void init(DisplayDriver* driver, Timer* timer);
bool ready();          // false while the previous frame waits for its swap
void begin(uint32_t background);
bool end();            // sends the frame; false = it did not fit (nothing sent)
uint32_t lastWords();  // size of the last frame (debug)

void color(uint32_t rgb);
void text(int16_t x, int16_t y, int16_t font, uint16_t options, const char* s);
void rect(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
// Batched rectangles: 2 words each instead of 4 (colour changes allowed in between).
void rectsBegin();
void rectAdd(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
void rectsEnd();
void pointsBegin();
void point(int16_t x, int16_t y, float radius);
void pointsEnd();
void line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, float width);
} // namespace gfx

#endif
