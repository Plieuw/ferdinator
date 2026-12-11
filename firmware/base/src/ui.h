// Ferdinator base firmware — user interface (drum screen + system screen).
// Everything here runs in the main loop; the audio interrupt only talks to
// the engine.
#ifndef FERD_UI_H_
#define FERD_UI_H_

#include <stdint.h>

class Platform;

namespace ui
{
void init(Platform* platform);
void update();
void drawSplash();

void onButton(uint8_t button, uint8_t state);
void onPad(uint8_t pad, bool pressed);
void onEncoder(int16_t delta);
void onCardChange(bool inserted);

float volume();                    // 0..1 codec volume
void setPowerOffProgress(int pct); // -1 = cancelled
void beforePowerOff();             // save the session
} // namespace ui

#endif
