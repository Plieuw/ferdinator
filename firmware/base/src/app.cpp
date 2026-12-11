// Ferdinator base firmware: the whole application behind the MK66 platform.
//
// The Polyend platform layer (boot, SDRAM, codec, I2S, buttons, pads, LEDs,
// encoder, SD card, display driver, bootloader hand-off) is linked unchanged;
// this file replaces the Tracker application ("libTracker.a") with a small
// drum-machine app. Contract with the platform: core/include/Tracker.h plus
// the input callbacks below.
#include "AudioFerdinator.h"
#include "Platform.h"
#include "SdPaths.h"
#include "Tracker.h"
#include "gfx.h"
#include "input.h"
#include "ui.h"

extern void muteAudioOutByKey();   // platform: hardware.cpp
extern void unmuteAudioOutByKey(); // platform: hardware.cpp

namespace
{
constexpr uint32_t kPowerOffHoldMs = 1500;

volatile bool powerPressed = false;
uint32_t powerPressedAt = 0;
bool poweringOff = false;

void onPowerButton(int pressed)
{
    powerPressed = pressed != 0;
}

void onCardChange(bool inserted)
{
    ui::onCardChange(inserted);
}
} // namespace

class FerdApp : public Tracker
{
  public:
    void init(Platform* p) override
    {
        platform = p;
        platform->setPowerButtonCallback(onPowerButton);
        platform->getFileSystem()->setMountEventCallback(onCardChange);

        ferdAudioInit();

        // Signal path I2S -> DAC -> headphone/line out, without the codec's DSP.
        // (setHeadphoneSource(kAudioOutput) would route the DAC through the
        // DSP block, which is off unless enabled: that gave silence in 0.2b.)
        Sgtl5000* codec = platform->getCodecAudio();
        codec->enableHardwareProcessor(false);

        ui::init(platform);
        codec->setMasterVolume(ui::volume());
        unmuteAudioOutByKey();
        started = true;
    }

    void update() override
    {
        if (!started)
            return;
        handlePower();
        ui::update();
    }

    void updateAudioBuffers(void* left, void* right, int length) override
    {
        ferdAudioRender((int16_t*)left, (int16_t*)right, length);
    }

    void updateInputAudioBuffers(void*, void*, int) override {}

    void (*getStartDisplayFunc())(Platform*) override
    {
        return startDisplay;
    }

    Platform* getPlatform() override { return platform; }

  private:
    static void startDisplay(Platform* p)
    {
        gfx::init(p->getDisplayDriver(), p->getTimer());
        ui::drawSplash();
    }

    void handlePower()
    {
        const uint32_t now = platform->getTimer()->millis();
        if (!powerPressed)
        {
            powerPressedAt = 0;
            if (poweringOff)
            {
                poweringOff = false;
                ui::setPowerOffProgress(-1);
            }
            return;
        }
        if (powerPressedAt == 0)
            powerPressedAt = now ? now : 1;
        const uint32_t held = now - powerPressedAt;
        poweringOff = true;
        ui::setPowerOffProgress((int)(held * 100 / kPowerOffHoldMs));
        if (held >= kPowerOffHoldMs)
        {
            ui::beforePowerOff(); // saves the session
            muteAudioOutByKey();
            platform->setPowerMode(false); // sleeps; the power button wakes with a reset
        }
    }

    Platform* platform = nullptr;
    bool started = false;
};

namespace
{
FerdApp app;
}

Tracker* Tracker::getInstance()
{
    return &app;
}

const char* Tracker::getVersion()
{
    return FERD_VERSION_STRING;
}

// Input callbacks the platform calls from its main-loop polling.
void onButtonPush(uint8_t n)
{
    ui::onButton(n, kPress);
}
void onButtonRelease(uint8_t n)
{
    ui::onButton(n, kRelease);
}
void onButtonHold(uint8_t n)
{
    ui::onButton(n, kHold);
}
void onPadPush(uint8_t n)
{
    ui::onPad(n, true);
}
void onPadRelease(uint8_t n)
{
    ui::onPad(n, false);
}
void onPadHold(uint8_t)
{
}
void onPotChange(uint8_t n, int16_t value)
{
    if (n == 0)
        ui::onEncoder(value);
}

// The platform clears this cache on SD remount; we have none.
namespace SdPaths
{
void resetCache()
{
}
} // namespace SdPaths
