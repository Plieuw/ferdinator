// Ferdinator display controls: the circular sequencer and the edit panel.
// Both read the engine and FerdViewState directly; the module just asks for
// a refresh when something changed. Display-list budget: one frame holds at
// most ~2040 words, so the ring view draws at most 32 steps per ring.
#ifndef INTERFACE_FERDINATOR_FERDCONTROLS_H_
#define INTERFACE_FERDINATOR_FERDCONTROLS_H_

#include "displayControls.h"

class FerdCircleControl : public cDisplayControl
{
  public:
    FerdCircleControl(strControlProperties* properties = nullptr);
    virtual ~FerdCircleControl() {}
    virtual void update();
    virtual void setStyle(uint32_t style) { this->style = style; }
    virtual void setText(const char* text) { this->text = text; }
    virtual void setValue(int value) { this->value = value; }
    virtual void setColors(const uint32_t* colors) { (void)colors; }
    virtual void setData(void* data) { (void)data; }
};

class FerdPanelControl : public cDisplayControl
{
  public:
    FerdPanelControl(strControlProperties* properties = nullptr);
    virtual ~FerdPanelControl() {}
    virtual void update();
    virtual void setStyle(uint32_t style) { this->style = style; }
    virtual void setText(const char* text) { this->text = text; }
    virtual void setValue(int value) { this->value = value; }
    virtual void setColors(const uint32_t* colors) { (void)colors; }
    virtual void setData(void* data) { (void)data; }
};

// First step shown on a ring (rings show at most 32 steps; longer tracks
// show the 16-step page around `focus`).
int ferdRingWindow(int length, int focus, int* shown);

#endif /* INTERFACE_FERDINATOR_FERDCONTROLS_H_ */
