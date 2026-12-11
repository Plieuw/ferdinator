// Ferdinator — display controls setup.
#include "display.h"
#include "ferdinator/ferdControls.h"
#include "ferdinator/ferdinator.h"

namespace
{
hControl bottomLabel[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
hControl bottomBg = -1;
char bottomText[8][12];

// Screen buttons jump straight to these fields.
const uint8_t kQuickFields[8] = { kFieldLevel, kFieldTune, kFieldDecay, kFieldTone,
                                  kFieldSnap,  kFieldPan,  kFieldHits,  kFieldBpm };
} // namespace

uint8_t ferdQuickField(uint8_t index)
{
    return index < 8 ? kQuickFields[index] : (uint8_t)kFieldTune;
}

void ferdRefreshBottomLabels()
{
    for (int i = 0; i < 8; i++)
    {
        if (bottomLabel[i] < 0)
            continue;
        char name[16], value[16];
        float bar;
        bool locked;
        ferdFieldText(kQuickFields[i], name, value, &bar, &locked);
        snprintf(bottomText[i], sizeof(bottomText[i]), "%s", name);
        display.setControlText(bottomLabel[i], bottomText[i]);
        display.setControlColors(bottomLabel[i], kQuickFields[i] == ferdinator.view.field
                                                   ? display.getTheme().activeLabelsColors
                                                   : display.getTheme().inactiveLabelsColors);
        display.refreshControl(bottomLabel[i]);
    }
}

void cFerdinator::initDisplayControls()
{
    strControlProperties prop{};

    prop.style = controlStyleShow;
    prop.x = 0;
    prop.y = 30;
    prop.w = 470;
    prop.h = 392;
    circle = display.createControl<FerdCircleControl>(&prop);

    prop.x = 474;
    prop.y = 30;
    prop.w = 322;
    prop.h = 392;
    panel = display.createControl<FerdPanelControl>(&prop);

    strControlProperties bg{};
    bg.value = 255;
    bg.style = controlStyleNoTransparency | controlStyleShow;
    bg.x = 0;
    bg.w = 800;
    bg.y = 425;
    bg.h = 54;
    bottomBg = display.createControl<cBgLabel>(&bg);

    for (uint8_t i = 0; i < 8; i++)
    {
        strControlProperties p{};
        p.colors = display.getTheme().activeLabelsColors;
        p.text = (char*)"";
        p.style = controlStyleShow | controlStyleCenterX | controlStyleCenterY | controlStyleFont3;
        p.x = (800 / 8) * i + (800 / 16);
        p.y = 424;
        p.w = 800 / 8 - 6;
        p.h = 55;
        bottomLabel[i] = display.createControl<cLabel>(&p);
    }
}

void cFerdinator::destroyDisplayControls()
{
    // Interface::deactivateModule() destroys all module controls; forget the handles.
    circle = -1;
    panel = -1;
    bottomBg = -1;
    for (int i = 0; i < 8; i++)
        bottomLabel[i] = -1;
}

void cFerdinator::refreshAll()
{
    if (circle >= 0)
        display.refreshControl(circle);
    if (panel >= 0)
        display.refreshControl(panel);
    ferdRefreshBottomLabels();
    dirtyCircle = dirtyPanel = false;
}
