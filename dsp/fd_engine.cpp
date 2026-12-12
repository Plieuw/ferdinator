#include "fd_engine.h"

#include "fd_rom909.h"

#include <string.h>

namespace fd
{

void Engine::init(Pattern* storage)
{
    pat = storage;
    BossDrive::buildTables(); // SD-1 / OD-1 feedback tables, once
    kit.init();
    sherman.fmax = 12000.0f; // same ceiling as the hardware: the chip form costs the same at any cutoff
    sherman.init(kSampleRate);
    for (int i = 0; i < 16; i++)
        shCache[i] = 0xFF;
    shMix = 0.0f;
    shGateLeft = 0;
    // Built-in TR-909 ROM samples for hats and cymbals (SD card files may replace them).
    for (int i = 0; i < kRomCount; i++)
        setSample(i, kRom909[i].data, kRom909[i].length, (float)kRom909[i].rate / kSampleRate);
    initPattern(*pat);
    memset((void*)&stat, 0, sizeof(stat));
    for (int i = 0; i < kInstrumentCount; i++)
    {
        dist[i].reset();
        active[i] = false;
        pending[i] = -1;
        pos[i] = -1;
        quiet[i] = 0;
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

void Engine::setSample(int slot, const int16_t* data, uint32_t length, float rate)
{
    if (slot < 0 || slot >= kRomCount)
        return;
    SampleRom& r = kit.rom[slot];
    // Empty first, so the audio thread never sees a new pointer with an old length.
    r.length = 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    r.data = data;
    r.rate = rate;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    r.length = data ? length : 0;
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
            addHit(0, c.inst, pat->tracks[c.inst].params, c.velocity * (1.0f / 127.0f), c.alt != 0);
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

void Engine::addHit(int offset, int inst, const float* params, float velocity, bool alt)
{
    if (inst < 0 || inst >= kInstrumentCount || hitCount >= kMaxHits)
        return;
    Hit& h = hits[hitCount++];
    h.offset = (int16_t)offset;
    h.inst = (uint8_t)inst;
    for (int k = 0; k < kParamCount; k++)
        h.info.params[k] = clampf(params[k], 0.0f, 1.0f);
    h.info.velocity = clampf(velocity, 0.0f, 1.5f);
    h.info.alt = alt;
}

void Engine::applyHit(int inst, const TriggerInfo& t)
{
    kit.trigger(inst, t);
    quiet[inst] = 0;
    // Level: quadratic feel; pan: equal power (cheap polynomial).
    const float l = t.params[kLevel];
    level[inst] = l * l * 1.2f;
    const float pan = t.params[kPan];
    panL[inst] = sinPhase(0.25f + pan * 0.25f);
    panR[inst] = sinPhase(pan * 0.25f);
    active[inst] = true;
    stat.flash[inst] = (uint8_t)(stat.flash[inst] + 1);
    shermanGate(inst);
}

void Engine::shermanGate(int inst)
{
    const uint8_t src = pat->sherman[kShGate];
    if (src != 8 && src != inst)
        return;
    sherman.gate(true);
    shGateLeft = (int32_t)(0.03f * kSampleRate); // 30 ms gate, like a trigger
}

void Engine::updateSherman()
{
    const uint8_t* v = pat->sherman;
    bool changed = false;
    for (int i = 0; i < kShParamCount; i++)
        if (v[i] != shCache[i])
        {
            shCache[i] = v[i];
            changed = true;
        }
    if (!changed)
        return;
    static const uint8_t kHarmValid = 11;
    auto u = [](uint8_t x) { return x * (1.0f / 127.0f); };
    auto bi = [](uint8_t x) { return clampf((x - 64) * (1.0f / 63.0f), -1.0f, 1.0f); };
    sherman.k_in = u(v[kShInput]);
    sherman.k_f1 = u(v[kShFreq1]);
    sherman.k_r1 = u(v[kShReso1]);
    sherman.k_f2 = u(v[kShFreq2]);
    sherman.k_r2 = u(v[kShReso2]);
    sherman.k_env1 = bi(v[kShEnv1]);
    sherman.k_env2 = bi(v[kShEnv2]);
    sherman.harm = v[kShHarm] > kHarmValid ? kHarmValid : v[kShHarm];
    sherman.k_ser = u(v[kShSerial]);
    sherman.k_d = u(v[kShDecay]);
    sherman.update();
}

void Engine::onStep(int offset)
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
        const int32_t at = offset + delay;
        if (at < blockN)
        {
            addHit(at, i, t.params, t.velocity, t.alt);
            pending[i] = -1;
        }
        else
        {
            pending[i] = at - blockN; // relative to the next block's start
        }
    }
    stat.stepCounter = stat.stepCounter + 1;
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
    if (n > kBlockSize)
        n = kBlockSize;
    blockN = n;
    hitCount = 0;

    // Swung hits carried over from earlier blocks.
    if (stat.playing)
        for (int i = 0; i < kInstrumentCount; i++)
            if (pending[i] >= 0)
            {
                if (pending[i] < n)
                {
                    addHit(pending[i], i, pendingInfo[i].params, pendingInfo[i].velocity, pendingInfo[i].alt);
                    pending[i] = -1;
                }
                else
                    pending[i] -= n;
            }

    drainQueue();

    // Sequencer: sixteenths that fall in this block (the same sample positions
    // as counting the clock down per sample).
    if (stat.playing)
    {
        float clk = stepClock;
        while (true)
        {
            int at = clk <= 1.0f ? 0 : (int)(clk - 1.0f);
            if ((float)at < clk - 1.0f)
                at++; // ceil
            if (at >= n)
                break;
            // Tempo is read per step, so BPM changes land on the grid.
            samplesPerStep = kSampleRate * 15.0f / (clampf(pat->bpmTenths, 600, 2400) * 0.1f);
            onStep(at);
            clk += samplesPerStep;
        }
        stepClock = clk - (float)n;
    }

    // Copy the UI-owned distortion levels into the chains once per block.
    for (int i = 0; i < kInstrumentCount; i++)
        for (int k = 0; k < kDistTypeCount; k++)
            dist[i].level[k] = pat->tracks[i].dist[k];

    float mixL[kBlockSize], mixR[kBlockSize], v[kBlockSize];
    for (int s = 0; s < n; s++)
        mixL[s] = mixR[s] = 0.0f;

    // Voices, one instrument at a time over the whole block.
    for (int i = 0; i < kInstrumentCount; i++)
    {
        int mine[kMaxHits];
        int count = 0;
        for (int h = 0; h < hitCount; h++)
            if (hits[h].inst == i)
            {
                int k = count++;
                while (k > 0 && hits[mine[k - 1]].offset > hits[h].offset)
                {
                    mine[k] = mine[k - 1];
                    k--;
                }
                mine[k] = h;
            }
        if (!active[i] && count == 0)
            continue;

        // Level/pan segments: a hit can change them mid-block.
        int segStart[kMaxHits + 1];
        float segL[kMaxHits + 1], segR[kMaxHits + 1];
        int segs = 0;
        segStart[0] = 0;
        segL[0] = level[i] * panL[i];
        segR[0] = level[i] * panR[i];
        segs = 1;

        int next = 0;
        uint16_t q = quiet[i];
        for (int s = 0; s < n; s++)
        {
            while (next < count && hits[mine[next]].offset <= s)
            {
                applyHit(i, hits[mine[next]].info);
                q = 0;
                next++;
                segStart[segs] = s;
                segL[segs] = level[i] * panL[i];
                segR[segs] = level[i] * panR[i];
                segs++;
            }
            float x = 0.0f;
            if (active[i])
            {
                x = kit.process(i);
                if (x > 0.00003f || x < -0.00003f)
                    q = 0;
                else if (q < 0xFFFF)
                    q++;
            }
            v[s] = x;
        }
        quiet[i] = q;

        if (!dist[i].isIdle())
            dist[i].processBlock(v, n);

        for (int g = 0; g < segs; g++)
        {
            const int a = segStart[g], b = g + 1 < segs ? segStart[g + 1] : n;
            const float gl = segL[g], gr = segR[g];
            for (int s = a; s < b; s++)
            {
                mixL[s] += v[s] * gl;
                mixR[s] += v[s] * gr;
            }
        }
    }

    const float master = masterLevel * 1.2f;
    float blockPeak = 0.0f;
    updateSherman();
    const float shTarget = pat->sherman[kShOn] ? 1.0f : 0.0f;
    const bool sh = shMix > 0.0001f || shTarget > 0.0f;

    for (int s = 0; s < n; s++)
    {
        float l = mixL[s], r = mixR[s];
        if (sh)
        {
            shMix += (shTarget - shMix) * 0.002f;
            if (shGateLeft > 0 && --shGateLeft == 0)
                sherman.gate(false);
            // Mono filterbank on the mix (+-1 full scale ~ +-2 V at its input).
            // CAL: x0.16 brings open filters at unity INPUT back to the dry level.
            const float wet = sherman.tick(l + r) * 0.16f;
            l += (wet - l) * shMix;
            r += (wet - r) * shMix;
        }
        l = softClip(l * master);
        r = softClip(r * master);
        left[s] = l;
        right[s] = r;
        const float a = absf(l) > absf(r) ? absf(l) : absf(r);
        if (a > blockPeak)
            blockPeak = a;
    }

    // Retire voices that stayed silent for ~0.1 s (their tick costs nothing then).
    for (int i = 0; i < kInstrumentCount; i++)
        if (active[i] && quiet[i] > 4400)
            active[i] = false;

    peak = peak * 0.9f;
    if (blockPeak > peak)
        peak = blockPeak;
    stat.peak = peak;
}

} // namespace fd
