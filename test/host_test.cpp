// Host regression tests for the Ferdinator DSP core.
// Build & run: make -C test   (writes test/out/*.wav for listening)
#include "fd_engine.h"

extern "C"
{
#include "nh/sherman.h"
}

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace fd;

// Engine with its pattern storage alongside (the firmware puts it in SDRAM).
struct TestEngine : Engine
{
    Pattern storage;
    void init() { Engine::init(&storage); }
};

static int failures = 0;
#define CHECK(cond, ...)                                                                          \
    do                                                                                            \
    {                                                                                             \
        if (!(cond))                                                                              \
        {                                                                                         \
            failures++;                                                                           \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                           \
            printf(__VA_ARGS__);                                                                  \
            printf("\n");                                                                         \
        }                                                                                         \
    } while (0)

static void writeWav(const char* path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = fopen(path, "wb");
    if (!f)
        return;
    const uint32_t n = (uint32_t)l.size();
    const uint32_t rate = 44118, bytes = n * 4;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16);
    fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; i++)
    {
        int16_t a = (int16_t)lrintf(fmaxf(-1.f, fminf(1.f, l[i])) * 32767.f);
        int16_t b = (int16_t)lrintf(fmaxf(-1.f, fminf(1.f, r[i])) * 32767.f);
        fwrite(&a, 2, 1, f);
        fwrite(&b, 2, 1, f);
    }
    fclose(f);
}

struct Render
{
    std::vector<float> l, r;
};

static Render run(Engine& e, int samples)
{
    Render out;
    out.l.resize(samples);
    out.r.resize(samples);
    for (int i = 0; i < samples; i += kBlockSize)
    {
        int n = samples - i < kBlockSize ? samples - i : kBlockSize;
        e.render(&out.l[i], &out.r[i], n);
    }
    return out;
}

static float peakOf(const Render& x, int from = 0, int to = -1)
{
    if (to < 0)
        to = (int)x.l.size();
    float p = 0;
    for (int i = from; i < to; i++)
        p = fmaxf(p, fmaxf(fabsf(x.l[i]), fabsf(x.r[i])));
    return p;
}

static bool finite(const Render& x)
{
    for (size_t i = 0; i < x.l.size(); i++)
        if (!isfinite(x.l[i]) || !isfinite(x.r[i]))
            return false;
    return true;
}

static void testEuclid()
{
    Track t{};
    t.length = 16;
    t.euclidOn = 1;
    t.euclidHits = 4;
    clearTrackSteps(t);
    int hits = 0;
    for (int i = 0; i < 16; i++)
        if (isEuclidHit(t, i))
        {
            hits++;
            CHECK(i % 4 == 0, "4/16 hit on step %d", i);
        }
    CHECK(hits == 4, "4/16 gives %d hits", hits);

    // E(3,8): 3 hits spread over 8, rotation moves them.
    t.length = 8;
    t.euclidHits = 3;
    for (int rot = 0; rot < 8; rot++)
    {
        t.euclidRotate = rot;
        int c = 0;
        for (int i = 0; i < 8; i++)
            c += isEuclidHit(t, i);
        CHECK(c == 3, "E(3,8) rot %d gives %d hits", rot, c);
        CHECK(isEuclidHit(t, rot), "E(3,8) rot %d: first hit not at rotation", rot);
    }

    // Manual steps combine with the generator.
    t.length = 16;
    t.euclidHits = 4;
    t.euclidRotate = 0;
    t.steps[0].flags = kStepOff; // mute a generated hit
    t.steps[3].flags = kStepOn;  // add a manual hit
    CHECK(!stepPlays(t, 0), "kStepOff must mute a euclid hit");
    CHECK(stepPlays(t, 3), "kStepOn must add a hit");
    CHECK(stepPlays(t, 4), "untouched euclid hit must play");
    t.euclidOn = 0;
    CHECK(stepPlays(t, 3) && !stepPlays(t, 4), "manual-only track");

    // Every length/hits/rotation combination stays in range and gives exactly `hits`.
    t.euclidOn = 1;
    clearTrackSteps(t);
    for (int len = 1; len <= kMaxSteps; len++)
        for (int h = 0; h <= len; h += (len > 16 ? 7 : 1))
        {
            t.length = (uint8_t)len;
            t.euclidHits = (uint8_t)h;
            t.euclidRotate = (uint8_t)(len / 3);
            int c = 0;
            for (int i = 0; i < len; i++)
                c += isEuclidHit(t, i);
            CHECK(c == h, "E(%d,%d) gives %d", h, len, c);
        }
}

static void testVoices()
{
    for (int inst = 0; inst < kInstrumentCount; inst++)
    {
        for (int alt = 0; alt < 2; alt++)
        {
            TestEngine e;
            e.init();
            e.trigger(inst, 1.0f, alt);
            const float secs = inst == kCymbal ? 9.0f : 4.0f; // a 909 crash rings long
            Render x = run(e, (int)(kSampleRate * secs));
            const float p = peakOf(x);
            printf("  %-7s alt%d peak %.2f\n", instrumentName(inst), alt, p);
            CHECK(finite(x), "%s alt%d: NaN/Inf", instrumentName(inst), alt);
            CHECK(p > 0.05f && p <= 1.0f, "%s alt%d: peak %.3f", instrumentName(inst), alt, p);
            const float tail = peakOf(x, (int)(kSampleRate * (secs - 0.2f)));
            CHECK(tail < 0.001f, "%s alt%d: not decayed (%.5f)", instrumentName(inst), alt, tail);
        }
    }

    // Kick fundamental after the sweep: count zero crossings 150..400 ms.
    TestEngine e;
    e.init();
    for (int k = 0; k < kParamCount; k++)
        e.pattern().tracks[kKick].params[k] = 0.5f;
    e.pattern().tracks[kKick].params[kDecay] = 1.0f;
    e.trigger(kKick, 1.0f, false);
    Render x = run(e, (int)(kSampleRate * 0.5f));
    int zc = 0;
    const int a = (int)(kSampleRate * 0.15f), b = (int)(kSampleRate * 0.4f);
    for (int i = a + 1; i < b; i++)
        zc += (x.l[i - 1] < 0) != (x.l[i] < 0);
    const float hz = zc / 2.0f / ((b - a) / kSampleRate);
    CHECK(hz > 45 && hz < 65, "kick fundamental %.1f Hz", hz);
}

static void testDistortion()
{
    for (int type = 0; type < kDistTypeCount; type++)
        for (int lvl = 1; lvl <= kDistLevels; lvl++)
        {
            TestEngine e;
            e.init();
            e.pattern().tracks[kKick].dist[type] = (uint8_t)lvl;
            e.pattern().tracks[kSnare].dist[type] = (uint8_t)lvl;
            e.trigger(kKick, 1.0f, false);
            e.trigger(kSnare, 1.0f, false);
            Render x = run(e, (int)(kSampleRate * 1.0f));
            CHECK(finite(x), "%s L%d: NaN", distName(type), lvl);
            CHECK(peakOf(x) <= 1.0f && peakOf(x) > 0.05f, "%s L%d: peak %.3f", distName(type), lvl,
                  peakOf(x));
        }

    // Independence: distortion on the kick must not change a snare-only render.
    TestEngine a, b;
    a.init();
    b.init();
    b.pattern().tracks[kKick].dist[kCrush] = 4;
    b.pattern().tracks[kKick].dist[kFold] = 4;
    a.trigger(kSnare, 1.0f, false);
    b.trigger(kSnare, 1.0f, false);
    Render ra = run(a, 20000), rb = run(b, 20000);
    CHECK(memcmp(ra.l.data(), rb.l.data(), ra.l.size() * 4) == 0,
          "kick distortion leaked into snare");
}

static void testTiming()
{
    TestEngine e;
    e.init();
    Pattern& p = e.pattern();
    for (int i = 0; i < kInstrumentCount; i++)
    {
        p.tracks[i].euclidOn = 0;
        p.tracks[i].length = 16;
        clearTrackSteps(p.tracks[i]);
    }
    p.tracks[kKick].steps[0].flags = kStepOn;
    p.tracks[kKick].steps[8].flags = kStepOn;
    e.setBpm(120.0f);
    e.play();
    // 120 BPM: a sixteenth = 0.125 s. Kick on steps 0 and 8 -> onsets at 0 s and 1.0 s.
    Render x = run(e, (int)(kSampleRate * 2.05f));
    auto onset = [&](float from, float to) {
        for (int i = (int)(from * kSampleRate); i < (int)(to * kSampleRate); i++)
            if (fabsf(x.l[i]) > 0.02f)
                return i;
        return -1;
    };
    const int o1 = onset(0, 0.1f), o2 = onset(0.9f, 1.1f), o3 = onset(1.9f, 2.05f);
    CHECK(o1 >= 0 && o1 < 4, "first kick at sample %d", o1);
    const int expect2 = (int)(kSampleRate * 1.0f);
    CHECK(abs(o2 - expect2) <= 3, "second kick at %d, expected %d", o2, expect2);
    const int expect3 = (int)(kSampleRate * 2.0f);
    CHECK(abs(o3 - expect3) <= 3, "loop kick at %d, expected %d", o3, expect3);

    // Swing delays odd steps only, by swing% of half a step.
    TestEngine s;
    s.init();
    Pattern& q = s.pattern();
    for (int i = 0; i < kInstrumentCount; i++)
    {
        q.tracks[i].euclidOn = 0;
        clearTrackSteps(q.tracks[i]);
    }
    q.tracks[kRim].steps[1].flags = kStepOn;
    q.tracks[kRim].swing = 100;
    s.setBpm(120.0f);
    s.play();
    Render y = run(s, (int)(kSampleRate * 0.4f));
    int on = -1;
    for (int i = 0; i < (int)y.l.size(); i++)
        if (fabsf(y.l[i]) > 0.01f)
        {
            on = i;
            break;
        }
    const int want = (int)(kSampleRate * (0.125f + 0.0625f));
    CHECK(abs(on - want) <= 3, "swung rim at %d, expected %d", on, want);

    // Polymeter: a 5-step track wraps on its own.
    TestEngine m;
    m.init();
    m.pattern().tracks[kPerc].length = 5;
    m.play();
    run(m, (int)(kSampleRate * 15.0f / 126.0f * 7) + 10);
    CHECK(m.status().trackPos[kPerc] == 7 % 5, "5-step track pos %d", m.status().trackPos[kPerc]);
    CHECK(m.status().trackPos[kKick] == 7, "16-step track pos %d", m.status().trackPos[kKick]);
}

static void testDeterminism()
{
    TestEngine a, b;
    a.init();
    b.init();
    a.pattern().tracks[kHat].probability = 60;
    b.pattern().tracks[kHat].probability = 60;
    a.play();
    b.play();
    Render ra = run(a, 200000), rb = run(b, 200000);
    CHECK(memcmp(ra.l.data(), rb.l.data(), ra.l.size() * 4) == 0, "renders differ");
}

static void testSherman()
{
    // Master Sherman: every HARMONICS setting, resonance up, both envelopes: finite, bounded.
    for (int harm = 0; harm <= 11; harm += 3)
    {
        TestEngine e;
        e.init();
        uint8_t* sh = e.pattern().sherman;
        sh[kShOn] = 1;
        sh[kShHarm] = (uint8_t)harm;
        sh[kShReso1] = 120;
        sh[kShReso2] = 120;
        sh[kShInput] = 110;
        sh[kShEnv2] = 20;
        sh[kShGate] = 8;
        e.play();
        Render x = run(e, (int)(kSampleRate * 2.0f));
        CHECK(finite(x), "sherman harm %d: NaN", harm);
        CHECK(peakOf(x) <= 1.0001f && peakOf(x) > 0.02f, "sherman harm %d: peak %.3f", harm, peakOf(x));
    }
    // Off = no change to the dry mix.
    TestEngine a, b;
    a.init();
    b.init();
    b.pattern().sherman[kShFreq1] = 10; // settings change nothing while it is off
    a.play();
    b.play();
    Render ra = run(a, 30000), rb = run(b, 30000);
    CHECK(memcmp(ra.l.data(), rb.l.data(), ra.l.size() * 4) == 0, "sherman off still changes the sound");
}

static void testSampleHats()
{
    // A synthetic "ROM": decaying noise, 0.3 s.
    static int16_t rom[13235];
    Noise n;
    for (int i = 0; i < 13235; i++)
        rom[i] = (int16_t)(n.next() * 30000.0f * expf(-i / 3000.0f));
    TestEngine e;
    e.init();
    e.setSample(kRomOpenHat, rom, 13235, 1.0f);
    e.setSample(kRomClosedHat, rom, 13235, 1.0f);
    CHECK(e.hasSample(kRomOpenHat) && e.hasSample(kRomRide), "built-in 909 samples present");
    e.setSample(kRomRide, nullptr, 0, 1.0f);
    CHECK(!e.hasSample(kRomRide), "slot emptied");
    e.trigger(kHat, 1.0f, true);
    Render open = run(e, 6000);
    CHECK(finite(open) && peakOf(open) > 0.1f && peakOf(open) <= 1.0f, "rom open hat peak %.3f", peakOf(open));
    // Closed chokes open: a closed hit right after decays much faster.
    e.pattern().tracks[kHat].params[kDecay] = 0.0f;
    e.trigger(kHat, 1.0f, false);
    run(e, 128);
    Render after = run(e, 8000);
    CHECK(peakOf(after, 6000) < 0.01f, "closed hat did not choke (%.4f)", peakOf(after, 6000));
    // Empty slot -> synthesized cymbal still sounds.
    e.trigger(kCymbal, 1.0f, false);
    CHECK(peakOf(run(e, 4000)) > 0.05f, "synth cymbal fallback");
}

static void testCrashOnVelocity()
{
    // Cymbal track: plain step = ride, accented step at full velocity = crash.
    auto render = [](bool accent, uint8_t vel) {
        TestEngine e;
        e.init();
        Pattern& p = e.pattern();
        for (int i = 0; i < kInstrumentCount; i++)
        {
            p.tracks[i].euclidOn = 0;
            clearTrackSteps(p.tracks[i]);
        }
        p.tracks[kCymbal].steps[0].flags = (uint8_t)(kStepOn | (accent ? kStepAccent : 0));
        p.tracks[kCymbal].steps[0].velocity = vel;
        e.play();
        return run(e, (int)(kSampleRate * 0.8f));
    };
    const Render ride = render(false, 127), soft = render(true, 90), crash = render(true, 127);
    // The crash sample differs from the ride sample from the first samples on.
    float diff = 0.0f;
    for (int i = 0; i < 3000; i++)
    {
        diff += fabsf(crash.l[i] - ride.l[i]);
    }
    CHECK(diff > 5.0f, "accent at 127 did not switch to the crash (%.2f)", diff);
    // An accented hit at lower velocity stays a ride (same waveform, other level).
    float corr = 0.0f, e1 = 0.0f, e2 = 0.0f;
    for (int i = 0; i < 3000; i++)
    {
        corr += soft.l[i] * ride.l[i];
        e1 += soft.l[i] * soft.l[i];
        e2 += ride.l[i] * ride.l[i];
    }
    CHECK(corr / sqrtf(e1 * e2 + 1e-12f) > 0.95f, "accent at velocity 90 should stay a ride");
}

// The "chip" forms must stay true to the component references.
static void testChipVsReference()
{
    // Bass drum: merged tables vs the full component model, sample by sample.
    for (float tune = 0.0f; tune <= 1.0f; tune += 0.5f)
        for (float decay = 0.0f; decay <= 1.0f; decay += 0.5f)
        {
            BD909 r, c;
            bd909_init(&r, kSampleRate);
            bd909_init(&c, kSampleRate);
            bd909_set(&r, tune, decay, 0.5f, 1.0f);
            bd909_set(&c, tune, decay, 0.5f, 1.0f);
            bd909_trigger(&r, 0.7f);
            bd909_trigger(&c, 0.7f);
            double e = 0.0, s2 = 0.0;
            for (int i = 0; i < (int)(kSampleRate * 1.2f); i++)
            {
                const float a = bd909_tick_ref(&r), b = bd909_tick(&c);
                e += (a - b) * (a - b);
                s2 += a * a;
            }
            const double snr = 10.0 * log10(s2 / (e + 1e-20));
            CHECK(snr > 60.0, "BD chip vs reference tune %.1f decay %.1f: SNR %.1f dB", tune, decay, snr);
        }

    // Block runner vs per-sample chip tick (same state, same trigger).
    {
        BD909 a, b;
        bd909_init(&a, kSampleRate);
        bd909_init(&b, kSampleRate);
        bd909_set(&a, 0.4f, 0.7f, 0.8f, 0.9f);
        bd909_set(&b, 0.4f, 0.7f, 0.8f, 0.9f);
        bd909_trigger(&a, 0.8f);
        bd909_trigger(&b, 0.8f);
        double e = 0.0, s2 = 0.0;
        float blk[37];
        for (int i = 0; i < 40000; i += 37)
        {
            chip_bd_run(&b, blk, 37, 0.5f);
            for (int k = 0; k < 37; k++)
            {
                const float r = bd909_tick(&a) * 0.5f;
                e += (r - blk[k]) * (r - blk[k]);
                s2 += r * r;
            }
        }
        const double snr = 10.0 * log10(s2 / (e + 1e-20));
        CHECK(snr > 60.0, "BD block runner vs tick: SNR %.1f dB", snr);
    }
    {
        SD909 a, b;
        sd909_init(&a, nullptr, kSampleRate);
        sd909_init(&b, nullptr, kSampleRate);
        sd909_set(&a, 0.6f, 0.5f, 0.8f, 0.9f);
        sd909_set(&b, 0.6f, 0.5f, 0.8f, 0.9f);
        sd909_trigger(&a, 0.9f);
        sd909_trigger(&b, 0.9f);
        double e = 0.0, s2 = 0.0;
        float blk[29];
        for (int i = 0; i < 30000; i += 29)
        {
            chip_sd_run(&b, blk, 29, 0.7f);
            for (int k = 0; k < 29; k++)
            {
                const float r = sd909_tick(&a) * 0.7f;
                e += (r - blk[k]) * (r - blk[k]);
                s2 += r * r;
            }
        }
        const double snr = 10.0 * log10(s2 / (e + 1e-20));
        CHECK(snr > 60.0, "SD block runner vs tick: SNR %.1f dB", snr);
    }
    {
        // clap, rim, cowbell: run in odd-sized pieces vs the per-sample ticks
        CLAP909 ca, cb;
        RS909 ra, rb;
        MetalBank ma, mb;
        CB909 ba, bb;
        clap909_init(&ca, nullptr, kSampleRate);
        clap909_init(&cb, nullptr, kSampleRate);
        rs909_init(&ra, kSampleRate);
        rs909_init(&rb, kSampleRate);
        metal_init(&ma, kSampleRate);
        metal_init(&mb, kSampleRate);
        cb909_init(&ba, &ma, kSampleRate);
        cb909_init(&bb, &mb, kSampleRate);
        clap909_trigger(&ca, 0.8f);
        clap909_trigger(&cb, 0.8f);
        rs909_trigger(&ra, 0.8f);
        rs909_trigger(&rb, 0.8f);
        cb909_trigger(&ba, 0.8f);
        cb909_trigger(&bb, 0.8f);
        double e[3] = {}, p2[3] = {};
        float blk[3][23];
        for (int i = 0; i < 20000; i += 23)
        {
            chip_clap_run(&cb, blk[0], 23, 1.0f);
            chip_rim_run(&rb, blk[1], 23, 1.0f);
            chip_cb_run(&mb, &bb, blk[2], 23, 1.0f);
            for (int k = 0; k < 23; k++)
            {
                metal_tick(&ma);
                const float r[3] = { clap909_tick(&ca), rs909_tick(&ra), cb909_tick(&ba) };
                for (int v = 0; v < 3; v++)
                {
                    e[v] += (r[v] - blk[v][k]) * (r[v] - blk[v][k]);
                    p2[v] += r[v] * r[v];
                }
            }
        }
        const char* nm[3] = { "clap", "rim", "cowbell" };
        for (int v = 0; v < 3; v++)
        {
            const double snr = 10.0 * log10(p2[v] / (e[v] + 1e-20));
            CHECK(snr > 50.0, "%s block runner vs tick: SNR %.1f dB", nm[v], snr);
        }
    }

    // Distortion stages: block form (tables) vs the per-sample component path.
    {
        BossDrive::buildTables();
        MackieGain::buildTables();
        for (int level = 1; level <= 4; level++)
        {
            for (int kind = 0; kind < 3; kind++)
            {
                BossDrive da, db;
                MackieGain ma, mb;
                if (kind < 2)
                {
                    da.init((BossDrive::Model)kind);
                    db.init((BossDrive::Model)kind);
                    da.setLevel(level);
                    db.setLevel(level);
                }
                else
                {
                    ma.init();
                    mb.init();
                    ma.setLevel(level);
                    mb.setLevel(level);
                }
                double e = 0.0, s2 = 0.0;
                float buf[64];
                for (int i = 0; i < 20000; i += 64)
                {
                    for (int k = 0; k < 64; k++)
                    {
                        const float t = (float)(i + k) / kSampleRate;
                        buf[k] = 0.9f * sinf(kTwoPi * 110.0f * t) * expf(-t * 3.0f);
                    }
                    float ref[64];
                    for (int k = 0; k < 64; k++)
                        ref[k] = kind < 2 ? da.process(buf[k]) : ma.process(buf[k]);
                    if (kind < 2)
                        db.run(buf, 64, 1.0f, 0.0f);
                    else
                        mb.run(buf, 64, 1.0f, 0.0f);
                    for (int k = 0; k < 64; k++)
                    {
                        e += (ref[k] - buf[k]) * (ref[k] - buf[k]);
                        s2 += ref[k] * ref[k];
                    }
                }
                const double snr = 10.0 * log10(s2 / (e + 1e-20));
                const char* nm[3] = { "SD-1", "OD-1", "Mackie" };
                CHECK(snr > 45.0, "%s level %d block form vs component path: SNR %.1f dB", nm[kind], level, snr);
            }
        }
    }

    // Sherman: resonance peak level and frequency vs the switched-capacitor reference.
    for (float kf = 0.45f; kf <= 0.76f; kf += 0.15f)
    {
        float bestRef = 0, bestChip = 0, fRef = 0, fChip = 0;
        for (float hz = 40.0f; hz < 8000.0f; hz *= 1.12f)
        {
            Sherman r;
            sherman_init(&r, kSampleRate);
            r.k_in = 0.2f; r.k_f1 = kf; r.k_r1 = 0.7f; r.k_f2 = 0.0f; r.k_r2 = 0.0f; r.k_env1 = 0.0f;
            r.fmax = 12000.0f;
            sherman_update(&r);
            r.in_k = -1.0f;
            ShermanChip c;
            c.fmax = 12000.0f;
            c.init(kSampleRate);
            c.k_in = 0.2f; c.k_f1 = kf; c.k_r1 = 0.7f; c.k_f2 = 0.0f; c.k_r2 = 0.0f; c.k_env1 = 0.0f;
            c.update();
            double ea = 0, eb = 0;
            const int n = 8000;
            for (int i = 0; i < n; i++)
            {
                const float x = 0.1f * sinf(kTwoPi * hz * i / kSampleRate);
                const float a = sherman_tick(&r, x), b = c.tick(x);
                if (i > n / 2)
                {
                    ea += a * a;
                    eb += b * b;
                }
            }
            if (ea > bestRef) { bestRef = (float)ea; fRef = hz; }
            if (eb > bestChip) { bestChip = (float)eb; fChip = hz; }
        }
        const float db = 10.0f * log10f(bestChip / bestRef);
        CHECK(fabsf(db) < 1.5f && fabsf(log2f(fChip / fRef)) < 0.2f,
              "Sherman chip k_f %.2f: peak %.1f dB off, at %.0f Hz vs %.0f Hz", kf, db, fChip, fRef);
    }
}

static void testPatternValidation()
{
    Pattern p;
    initPattern(p);
    CHECK(validatePattern(p), "default pattern invalid");
    CHECK(p.bars == 4 && p.tracks[kKick].length == 64, "default is 4 bars / 64 steps");
    // Default groove keeps its 1-bar feel over 64 steps.
    for (int i = 0; i < 64; i++)
    {
        CHECK(stepPlays(p.tracks[kKick], i) == (i % 4 == 0), "kick step %d", i);
        CHECK(stepPlays(p.tracks[kSnare], i) == (i % 16 == 4 || i % 16 == 12), "snare step %d", i);
    }
    setBars(p, 8);
    CHECK(p.tracks[kKick].length == 128 && p.tracks[kKick].euclidHits == 32, "setBars scaling");
    CHECK(validatePattern(p), "8-bar pattern invalid");
    p.tracks[2].params[1] = NAN;
    CHECK(!validatePattern(p), "NaN param accepted");
    initPattern(p);
    p.tracks[0].length = 0;
    CHECK(!validatePattern(p), "zero length accepted");
    printf("sizeof(Pattern) = %u bytes\n", (unsigned)sizeof(Pattern));
}

static void demo()
{
    // Eight bars: default groove, then the extra voices, then the distortion matrix.
    TestEngine e;
    e.init();
    Pattern& p = e.pattern();
    p.tracks[kClap].euclidOn = 1;
    p.tracks[kClap].euclidHits = 1;
    p.tracks[kClap].euclidRotate = 4;
    p.tracks[kHat].swing = 40;
    p.tracks[kHat].steps[6].flags = kStepAccent;
    p.tracks[kKick].steps[15].flags = kStepOn;
    p.tracks[kKick].steps[15].velocity = 70;
    p.tracks[kKick].steps[15].lock[kTune] = 90;
    e.play();
    const int bar = (int)(kSampleRate * 60.0f / 126.0f * 4.0f);
    Render all;
    auto add = [&](int samples) {
        Render x = run(e, samples);
        all.l.insert(all.l.end(), x.l.begin(), x.l.end());
        all.r.insert(all.r.end(), x.r.begin(), x.r.end());
    };
    add(bar * 2);
    p.tracks[kTom].euclidOn = 1; p.tracks[kTom].euclidHits = 3; p.tracks[kTom].euclidRotate = 1;
    p.tracks[kTom].steps[10].flags = kStepAlt | kStepOn;
    p.tracks[kCymbal].euclidOn = 1; p.tracks[kCymbal].euclidHits = 1;
    p.tracks[kRim].euclidOn = 1; p.tracks[kPerc].euclidOn = 1;
    add(bar * 2);
    for (int t = 0; t < kDistTypeCount; t++)
    {
        p.tracks[kKick].dist[t] = 3;
        p.tracks[kSnare].dist[(t + 2) % kDistTypeCount] = 2;
        add(bar / 2);
        p.tracks[kKick].dist[t] = 0;
        p.tracks[kSnare].dist[(t + 2) % kDistTypeCount] = 0;
    }
    p.sherman[kShOn] = 1;
    p.sherman[kShReso1] = 95;
    p.sherman[kShGate] = kKick;
    add(bar * 2);
    p.sherman[kShHarm] = 4;
    p.sherman[kShEnv2] = 110;
    add(bar * 2);
    writeWav("out/ferdinator_demo.wav", all.l, all.r);

    for (int inst = 0; inst < kInstrumentCount; inst++)
    {
        TestEngine v;
        v.init();
        Render x;
        for (int alt = 0; alt < 2; alt++)
        {
            v.trigger(inst, 1.0f, alt);
            Render y = run(v, (int)(kSampleRate * 1.2f));
            x.l.insert(x.l.end(), y.l.begin(), y.l.end());
            x.r.insert(x.r.end(), y.r.begin(), y.r.end());
        }
        char path[64];
        snprintf(path, sizeof(path), "out/voice_%d_%s.wav", inst + 1, instrumentName(inst));
        writeWav(path, x.l, x.r);
    }
}

int main()
{
    testEuclid();
    testVoices();
    testDistortion();
    testTiming();
    testDeterminism();
    testSherman();
    testSampleHats();
    testCrashOnVelocity();
    testChipVsReference();
    testPatternValidation();
    demo();
    if (failures)
    {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all host tests passed\n");
    return 0;
}
