// Runs the base firmware UI on a PC against fake hardware and checks that
// every screen fits the FT812 display list (2048 words) in busy patterns.
#include "fakes.h"

#include "AudioFerdinator.h"
#include "gfx.h"
#include "input.h"
#include "ui.h"

#include <stdio.h>

fd::Engine ferdEngine;
static fd::Pattern pattern;
void ferdAudioInit() { ferdEngine.init(&pattern); }
void ferdAudioRender(int16_t*, int16_t*, int) {}
uint16_t ferdLoadPermille() { return 123; }
uint16_t ferdPeakLoadPermille() { return 456; }
void ferdResetPeakLoad() {}

static uint32_t now = 1000;
static uint32_t maxWords = 0, frames = 0;

struct TestTimer : FakeTimer
{
    uint32_t millis() override { return now; }
};
struct TestLeds : FakeLeds
{
};
struct TestCodec : FakeSgtl5000
{
};
struct TestDisplay : FakeDisplayDriver
{
    void readDataRAMG(uint8_t* d, uint32_t n, uint32_t addr) override
    {
        if (addr == 0x2FFFFC) // ROM font table pointer
        {
            uint32_t table = 0x201EE0;
            memcpy(d, &table, 4);
            return;
        }
        // Font metrics: 13 px wide glyphs, 20 px high (generous).
        memset(d, 13, n);
        if (n > 140)
            d[140] = 20;
    }
    void writeDisplayList(uint32_t, const uint32_t*, uint32_t count) override
    {
        frames++;
        if (count > maxWords)
            maxWords = count;
    }
};
struct TestFs : FakeFileSystem
{
};
struct TestPlatform : FakePlatform
{
    TestTimer timer;
    TestLeds leds;
    TestCodec codec;
    TestDisplay display;
    TestFs fs;
    Timer* getTimer() override { return &timer; }
    Leds* getLeds() override { return &leds; }
    Sgtl5000* getCodecAudio() override { return &codec; }
    DisplayDriver* getDisplayDriver() override { return &display; }
    FileSystem* getFileSystem() override { return &fs; }
};

static int failures = 0;

static void frame()
{
    now += 40;
    ui::update();
}

int main()
{
    TestPlatform platform;
    gfx::init(&platform.display, &platform.timer);
    ferdAudioInit();
    ui::init(&platform);

    // Worst realistic case: every track 64 steps, most steps on, with
    // accents, alt sounds and p-locks everywhere, playing.
    fd::Pattern& p = ferdEngine.pattern();
    for (int t = 0; t < fd::kInstrumentCount; t++)
    {
        p.tracks[t].euclidOn = 1;
        p.tracks[t].euclidHits = 40;
        for (int s = 0; s < 64; s++)
        {
            fd::Step& st = p.tracks[t].steps[s];
            st.flags = (uint8_t)((s % 3 == 0 ? fd::kStepOn : 0) | (s % 5 == 0 ? fd::kStepAccent : 0) |
                                 (s % 7 == 0 ? fd::kStepAlt : 0));
            if (s % 4 == 0)
                st.lock[0] = 64;
        }
    }
    ferdEngine.play();
    float l[128], r[128];
    ferdEngine.render(l, r, 128); // start the transport

    const uint8_t pages[] = { btn::kPattern, btn::kParams, btn::kFx, btn::kFx, btn::kFx, btn::kVol, btn::kMaster };
    for (uint8_t b : pages)
    {
        ui::onButton(b, kPress);
        frame();
        ui::onButton(btn::kShift, kPress);
        frame();
        ui::onButton(btn::kShift, kRelease);
    }
    for (int i = 0; i < 70; i++)
    {
        ui::onButton(btn::kRight, kPress);
        frame();
    }
    ui::onButton(btn::kConfig, kPress);
    frame();
    printf("frames %u, largest %u words (limit 2048)\n", frames, maxWords);
    if (frames < 10 || maxWords == 0 || maxWords > 2000)
    {
        printf("FAIL: display list too large or not drawn\n");
        failures++;
    }
    return failures ? 1 : 0;
}
