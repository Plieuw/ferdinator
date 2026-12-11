#include "fd_pattern.h"

#include <string.h>

namespace fd
{

void clearTrackSteps(Track& t)
{
    for (int i = 0; i < kMaxSteps; i++)
    {
        Step& s = t.steps[i];
        s.flags = 0;
        s.velocity = kUseTrack;
        s.probability = kUseTrack;
        for (int k = 0; k < kParamCount; k++)
            s.lock[k] = kNoLock;
    }
}

void initPattern(Pattern& p)
{
    memset(&p, 0, sizeof(p));
    p.magic = kPatternMagic;
    p.version = kPatternVersion;
    p.bars = 1;
    p.bpmTenths = 1260;

    // hits, rotation: a classic four-on-the-floor with offbeat hats.
    static const uint8_t kHits[kInstrumentCount] = { 4, 2, 4, 0, 3, 0, 1, 2 };
    static const uint8_t kRot[kInstrumentCount] = { 0, 12, 14, 0, 3, 0, 0, 5 };
    static const uint8_t kOn[kInstrumentCount] = { 1, 1, 1, 0, 0, 0, 0, 0 };

    for (int i = 0; i < kInstrumentCount; i++)
    {
        Track& t = p.tracks[i];
        t.length = kStepsPerBar;
        t.euclidHits = kHits[i];
        t.euclidRotate = kRot[i];
        t.euclidOn = kOn[i];
        t.probability = 100;
        t.velocity = 100;
        t.accent = 50;
        t.swing = 0;
        t.mute = 0;
        defaultParams(i, t.params);
        clearTrackSteps(t);
    }
    static const uint8_t kShDefaults[kShParamCount] = { 0, 42, 95, 44, 89, 44, 96, 0, 64, 0, 44, 0 };
    for (int i = 0; i < kShParamCount; i++)
        p.sherman[i] = kShDefaults[i];

    // Default: 4 bars = 64 steps, generators stretched to keep the 1-bar feel.
    setBars(p, 4);
    // Hats: closed offbeats from the generator, a manual open hat closing each bar.
    for (int bar = 0; bar < 4; bar++)
    {
        Step& s = p.tracks[kHat].steps[bar * kStepsPerBar + 14];
        s.flags = kStepOn | kStepAlt;
        s.velocity = 90;
    }
}

bool isEuclidHit(const Track& t, int pos)
{
    const int len = t.length ? t.length : 1;
    const int hits = t.euclidHits > len ? len : t.euclidHits;
    if (!t.euclidOn || hits == 0)
        return false;
    const int idx = (pos + len - (t.euclidRotate % len)) % len;
    // Bresenham form of Bjorklund: evenly spread, first step always a hit.
    return ((idx * hits) % len) < hits;
}

bool stepPlays(const Track& t, int pos)
{
    const Step& s = t.steps[pos % kMaxSteps];
    if (s.flags & kStepOn)
        return true;
    if (s.flags & kStepOff)
        return false;
    return isEuclidHit(t, pos);
}

bool validatePattern(const Pattern& p)
{
    if (p.magic != kPatternMagic || p.version != kPatternVersion)
        return false;
    if (p.bars < 1 || p.bars > kMaxBars || p.bpmTenths < 600 || p.bpmTenths > 2400)
        return false;
    for (int i = 0; i < kShParamCount; i++)
        if (p.sherman[i] > 127)
            return false;
    if (p.sherman[kShOn] > 1 || p.sherman[kShHarm] > 11 || p.sherman[kShGate] > 8)
        return false;
    for (int i = 0; i < kInstrumentCount; i++)
    {
        const Track& t = p.tracks[i];
        if (t.length < 1 || t.length > kMaxSteps || t.euclidHits > t.length)
            return false;
        if (t.probability > 100 || t.accent > 100 || t.swing > 100 || t.velocity > 127)
            return false;
        for (int k = 0; k < kParamCount; k++)
            if (!(t.params[k] >= 0.0f && t.params[k] <= 1.0f)) // also rejects NaN
                return false;
        for (int k = 0; k < kDistTypeCount; k++)
            if (t.dist[k] > kDistLevels)
                return false;
    }
    return true;
}

void setBars(Pattern& p, int bars)
{
    if (bars < 1)
        bars = 1;
    if (bars > kMaxBars)
        bars = kMaxBars;
    const int oldLen = p.bars * kStepsPerBar;
    const int newLen = bars * kStepsPerBar;
    for (int i = 0; i < kInstrumentCount; i++)
    {
        Track& t = p.tracks[i];
        if (t.length == oldLen)
        {
            // Scale the hits with the pattern so the density stays the same.
            // The rotation stays in steps: the rhythm repeats every
            // length/hits steps, so a shift in steps keeps the same groove.
            t.euclidHits = (uint8_t)((t.euclidHits * newLen) / oldLen);
            t.length = (uint8_t)newLen;
            if (t.euclidRotate >= t.length)
                t.euclidRotate = 0;
        }
    }
    p.bars = (uint8_t)bars;
}

} // namespace fd
