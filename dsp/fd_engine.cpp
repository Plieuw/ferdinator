#include "fd_engine.h"

#include <string.h>

namespace fd
{

void Engine::init(Pattern* storage)
{
    pat = storage;
    initPattern(*pat);
    memset((void*)&stat, 0, sizeof(stat));
    for (int i = 0; i < kInstrumentCount; i++)
    {
        dist[i].reset();
        active[i] = false;
        pending[i] = -1;
        pos[i] = -1;
        level[i] = 0.0f;
        panL[i] = panR[i] = 0.7071f;
        stat.trackPos[i] = -1;
    }
    qHead = 0;
    qTail = 0;
    setBpm(bpm());
    stepClock = 0.0f;
}

void Engine::setBpm(float b)
{
    b = clampf(b, 60.0f, 240.0f);
    pat->bpmTenths = (uint16_t)(b * 10.0f + 0.5f);
    // samplesPerStep is recomputed by the audio thread at each step.
}

void Engine::push(const Command& c)
{
    const uint32_t head = qHead;
    if (head - qTail >= (uint32_t)kQueueSize)
        return; // full: drop (a pad hit lost beats a glitch)
    queue[head & (kQueueSize - 1)] = c;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    qHead = head + 1;
}

void Engine::play()
{
    push({ kCmdPlay, 0, 0, 0 });
}

void Engine::stop()
{
    push({ kCmdStop, 0, 0, 0 });
}

void Engine::trigger(int inst, float velocity, bool alt)
{
    if (inst < 0 || inst >= kInstrumentCount)
        return;
    const int v = (int)(clampf(velocity, 0.0f, 1.0f) * 127.0f + 0.5f);
    push({ kCmdTrigger, (uint8_t)inst, (uint8_t)v, (uint8_t)(alt ? 1 : 0) });
}

void Engine::drainQueue()
{
    while (qTail != qHead)
    {
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const Command c = queue[qTail & (kQueueSize - 1)];
        qTail = qTail + 1;
        switch (c.type)
        {
        case kCmdTrigger:
            startVoice(c.inst, pat->tracks[c.inst].params, c.velocity * (1.0f / 127.0f), c.alt != 0);
            break;
        case kCmdPlay:
            if (!stat.playing)
            {
                for (int i = 0; i < kInstrumentCount; i++)
                {
                    pos[i] = -1;
                    pending[i] = -1;
                }
                stat.stepCounter = 0;
                stepClock = 0.0f; // first step fires on the next sample
                stat.playing = true;
            }
            break;
        case kCmdStop:
            stat.playing = false;
            for (int i = 0; i < kInstrumentCount; i++)
            {
                pending[i] = -1;
                stat.trackPos[i] = -1;
            }
            break;
        }
    }
}

void Engine::startVoice(int inst, const float* params, float velocity, bool alt)
{
    TriggerInfo t;
    for (int k = 0; k < kParamCount; k++)
        t.params[k] = clampf(params[k], 0.0f, 1.0f);
    t.velocity = clampf(velocity, 0.0f, 1.5f);
    t.alt = alt;

    switch (inst)
    {
    case kKick: kick.trigger(t); break;
    case kSnare: snare.trigger(t); break;
    case kHat: hat.trigger(t); break;
    case kClap: clap.trigger(t); break;
    case kRim: rim.trigger(t); break;
    case kTom: tom.trigger(t); break;
    case kCymbal: cymbal.trigger(t); break;
    case kPerc: perc.trigger(t); break;
    default: return;
    }

    // Level: quadratic feel; pan: equal power (cheap polynomial).
    const float l = t.params[kLevel];
    level[inst] = l * l * 1.2f;
    const float pan = t.params[kPan];
    // sin/cos quarter-wave via the sine table
    panL[inst] = sinPhase(0.25f + pan * 0.25f);
    panR[inst] = sinPhase(pan * 0.25f);
    active[inst] = true;
    stat.flash[inst] = (uint8_t)(stat.flash[inst] + 1);
}

void Engine::onStep()
{
    const float swingUnit = samplesPerStep * 0.5f * 0.01f; // swing 100 = half a step
    for (int i = 0; i < kInstrumentCount; i++)
    {
        Track& tr = pat->tracks[i];
        int len = tr.length;
        if (len < 1 || len > kMaxSteps)
            len = kStepsPerBar;
        int p = pos[i] + 1;
        if (p >= len)
            p = 0;
        pos[i] = (int16_t)p;
        stat.trackPos[i] = (int16_t)p;

        if (tr.mute || !stepPlays(tr, p))
            continue;

        const Step& s = tr.steps[p];
        const int prob = s.probability != kUseTrack ? s.probability : tr.probability;
        if (prob < 100 && (int)(rng.nextU32() % 100u) >= prob)
            continue;

        TriggerInfo& t = pendingInfo[i];
        for (int k = 0; k < kParamCount; k++)
            t.params[k] = s.lock[k] != kNoLock ? s.lock[k] * (1.0f / 127.0f) : tr.params[k];
        const int vel = s.velocity != kUseTrack ? s.velocity : tr.velocity;
        float v = vel * (1.0f / 127.0f);
        if (s.flags & kStepAccent)
            v *= 1.0f + tr.accent * 0.005f; // up to +50 %
        t.velocity = v;
        t.alt = (s.flags & kStepAlt) != 0;

        int32_t delay = 0;
        if ((p & 1) && tr.swing)
            delay = (int32_t)(tr.swing * swingUnit);
        if (delay <= 0)
        {
            startVoice(i, t.params, t.velocity, t.alt);
            pending[i] = -1;
        }
        else
        {
            pending[i] = delay;
        }
    }
    stat.stepCounter = stat.stepCounter + 1;
}

float Engine::processVoice(int inst)
{
    switch (inst)
    {
    case kKick: return kick.process();
    case kSnare: return snare.process();
    case kHat: return hat.process();
    case kClap: return clap.process();
    case kRim: return rim.process();
    case kTom: return tom.process();
    case kCymbal: return cymbal.process();
    case kPerc: return perc.process();
    }
    return 0.0f;
}

bool Engine::isIdle() const
{
    if (stat.playing || qTail != qHead)
        return false;
    for (int i = 0; i < kInstrumentCount; i++)
        if (active[i])
            return false;
    return true;
}

void Engine::render(float* left, float* right, int n)
{
    drainQueue();

    // Copy the UI-owned distortion levels into the chains once per block.
    for (int i = 0; i < kInstrumentCount; i++)
        for (int k = 0; k < kDistTypeCount; k++)
            dist[i].level[k] = pat->tracks[i].dist[k];

    const float master = masterLevel;
    float blockPeak = 0.0f;

    for (int s = 0; s < n; s++)
    {
        if (stat.playing)
        {
            stepClock -= 1.0f;
            if (stepClock <= 0.0f)
            {
                // Tempo is read per step, so BPM changes land on the grid.
                samplesPerStep = kSampleRate * 15.0f / (clampf(pat->bpmTenths, 600, 2400) * 0.1f);
                onStep();
                stepClock += samplesPerStep;
            }
            for (int i = 0; i < kInstrumentCount; i++)
            {
                if (pending[i] > 0 && --pending[i] == 0)
                {
                    pending[i] = -1;
                    startVoice(i, pendingInfo[i].params, pendingInfo[i].velocity, pendingInfo[i].alt);
                }
            }
        }

        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < kInstrumentCount; i++)
        {
            if (!active[i])
                continue;
            float x = processVoice(i);
            if (!dist[i].isIdle())
                x = dist[i].process(x);
            x *= level[i];
            l += x * panL[i];
            r += x * panR[i];
        }
        l = softClip(l * master * 1.2f);
        r = softClip(r * master * 1.2f);
        left[s] = l;
        right[s] = r;
        const float a = absf(l) > absf(r) ? absf(l) : absf(r);
        if (a > blockPeak)
            blockPeak = a;
    }

    // Retire silent voices once per block (their process() is cheap anyway).
    for (int i = 0; i < kInstrumentCount; i++)
    {
        if (!active[i])
            continue;
        bool silent = false;
        switch (i)
        {
        case kKick: silent = kick.amp < 0.00002f; break;
        case kSnare: silent = snare.body < 0.00002f && snare.nz < 0.00002f; break;
        case kHat: silent = hat.amp < 0.00002f; break;
        case kClap: silent = clap.burstsLeft == 0 && clap.burst < 0.00002f && clap.tail < 0.00002f; break;
        case kRim: silent = rim.amp < 0.00002f; break;
        case kTom: silent = tom.amp < 0.00002f; break;
        case kCymbal: silent = cymbal.amp < 0.00002f; break;
        case kPerc: silent = perc.amp < 0.00002f; break;
        }
        if (silent)
            active[i] = false; // the chain's tail of a silent voice is silence too
    }

    peak = peak * 0.9f;
    if (blockPeak > peak)
        peak = blockPeak;
    stat.peak = peak;
}

} // namespace fd
