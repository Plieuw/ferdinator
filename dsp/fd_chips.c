/* Ferdinator — the 909 voice models as one compilation unit ("chip").
 *
 * The component models in nh/ are compiled here together so each voice gets
 * a block runner: the per-sample tick is inlined into a loop over a run of
 * samples, the state stays in FPU registers instead of being loaded and
 * stored per sample, and there is one call per run instead of one per sample.
 * (The Cortex-M4F has 32 single-precision registers; a call per sample costs
 * the whole state round trip through SRAM.) The nh/ sources are not compiled on their
 * own any more. */
#include "nh/bd909.c"
static const float kBdCalOut = CAL_OUT;
#undef CAL_OUT
#include "nh/sd909.c"
static const float kSdCalOut = CAL_OUT;
#undef CAL_OUT
#include "nh/metal909.c"
#include "nh/hh909.c"
#include "nh/cym909.c"
#include "nh/cb909.c"
#include "nh/clap909.c"
#include "nh/rs909.c"
#include "nh/tom909.c"
#include "nh/sherman.c" /* reference model, used by the tests only */

#include "fd_chips.h"
#include "fd_fixed.h"

#define FD_RUN __attribute__((flatten))

/* IC11a saturation: the shared saturator table (fd_dsp.cpp, softClip). */
#define SAT_N 256
extern float fd_sat_lut[SAT_N + 2];
#define sat_lut fd_sat_lut

/* Bass drum chip: bd909_tick with the state in locals for the whole run. */
void chip_bd_run(BD909 *restrict b, float *restrict out, int n, float gain)
{
    const float e9 = b->e9_den, e8 = b->e8_den, a2 = b->a_env2;
    const float vth = b->cal_vth;
    if (b->k_pitch != b->pm_k) { b->pm_k = b->k_pitch; b->pm = mx_exp2(b->k_pitch); }
    /* VCO slope per sample: step = (A*vc9 + B) */
    const float sc = b->pm / (R59 * C14) * b->dt;
    const float A = b->cal_kcv * (1.f + b->k_depth) * (R28 / R26) * sc;
    const float B = 15.f * (R28 / R27) * sc;
    const float wS = BD_LUT_N / (2.f * CAL_VTH), gS = BD_LUT_N / PULSE_HI;
    const float sv = b->cal_sat, isv = 1.f / sv;
    const float outK = kBdCalOut * sv * b->k_level;
    const float clickK = b->k_attack * b->k_level;
    const float adc = b->a_dc;
    const float *lw = b->lut_w, *lg = b->lut_g;

    float vc9 = b->vc9, vc8 = b->vc8, vc12 = b->vc12, tri = b->tri, dir = b->dir;
    float dcx = b->dc_x1, dcy = b->dc_y1;
    /* attack/noise path */
    int click = b->click_on;
    float hpy = b->hp_y1, pprev = b->pulse_prev, s1 = b->sk_s1, s2 = b->sk_s2, nlp = b->nlp;
    uint32_t seed = b->seed;
    int trig = b->trig_left;
    const float vtrig = b->vtrig;
    const float ahp = b->a_click_hp, gg = b->g_sk, kg = b->k_sk + b->g_sk, skInv = b->sk_inv, anlp = b->a_nlp;
    const float kc = clickK * K_CLICK, kn = clickK * K_NOISE * (1.f / PULSE_HI) * 4.f;

    for (int i = 0; i < n; i++)
    {
        float vp = 0.f;
        if (trig > 0)
        {
            vp = vtrig;
            trig--;
            vc9 = (vc9 + b->e9_in * diode_r_current(vp - vc9, R21)) * e9;
            vc8 = (vc8 + b->e8_in * diode_r_current(vp - vc8, R35)) * e8;
            const float ic = (vp > vc12) ? (vp - vc12) * (1.f / R41) : 0.f;
            vc12 = vc12 * a2 + b->dt * ic * (1.f / C12);
        }
        else
        {
            vc9 *= e9;
            vc8 *= e8;
            vc12 *= a2;
        }

        tri += dir * (A * vc9 + B);
        if (tri > vth)       { tri = 2.f * vth - tri;  dir = -1.f; }
        else if (tri < -vth) { tri = -2.f * vth - tri; dir = 1.f; }

        /* tables addressed in Q16 fixed point, clamped by USAT */
        const float w = fd_lerp256(lw, fd_q16_256((tri + vth) * wS));
        const float g = fd_lerp256(lg, fd_q16_256(vc8 * gS));
        const float body = fd_lerp256(sat_lut, fd_q16_256((g * w * isv + 3.f) * (SAT_N / 6.f)));
        float y = body * outK;

        if (click)
        {
            const float hp = ahp * (hpy + vp - pprev);
            hpy = hp; pprev = vp;
            const float h  = (hp - kg * s1 - s2) * skInv;
            const float bp = gg * h + s1; s1 = gg * h + bp;
            const float lp = gg * bp + s2; s2 = gg * bp + lp;
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            const float nz = (float)(int32_t)seed * (1.f / 2147483648.f);
            nlp = nz + anlp * (nlp - nz);
            y += kc * lp + kn * nlp * vc12;
            if (trig == 0 && vc12 < 1e-3f && mx_abs(s1) + mx_abs(s2) + mx_abs(hp) < 1e-5f)
                click = 0;
        }

        const float o = adc * (dcy + y - dcx);
        dcx = y; dcy = o;
        out[i] = o * gain;
    }
    b->vc9 = vc9; b->vc8 = vc8; b->vc12 = vc12; b->tri = tri; b->dir = dir;
    b->dc_x1 = dcx; b->dc_y1 = dcy;
    b->click_on = click; b->hp_y1 = hpy; b->pulse_prev = pprev; b->sk_s1 = s1; b->sk_s2 = s2;
    b->nlp = nlp; b->seed = seed; b->trig_left = trig;
}

/* Snare chip: both VCOs, four envelopes, two noise high-passes and the
 * output coupling with the state in registers. */
static inline float sd_tri(float p) /* p in [0, 1): rounded triangle, no branch */
{
    const float tri = 1.f - 4.f * mx_abs(p - 0.5f);
    return tri * (1.5f - 0.5f * tri * tri);
}

void chip_sd_run(SD909 *restrict v, float *restrict out, int n, float gain)
{
    if (v->bank) /* shared metal noise: the plain per-sample path */
    {
        for (int i = 0; i < n; i++)
            out[i] = sd909_tick(v) * gain;
        return;
    }
    int i = 0;
    if (v->active)
    {
        float p1 = v->phase1, p2 = v->phase2;
        float eLo = v->env_lo, eHi = v->env_hi, eN = v->env_noise, eP = v->env_pitch, eT = v->env_trans;
        float h1x = v->hp1_x, h1y = v->hp1_y, h2x = v->hp2_x, h2y = v->hp2_y;
        float dcx = v->dc_x1, dcy = v->dc_y1;
        uint32_t seed = v->seed;
        const float d1 = v->f_low * v->dt, d2 = v->f_high * v->dt;
        const float aP = v->a_pitch, aLo = v->a_env_lo, aHi = v->a_env_hi, aN = v->a_noise, aT = v->a_trans;
        const float a1 = v->a_hp1, a2 = v->a_hp2, adc = v->a_dc;
        const float snap = (0.15f + 1.1f * v->k_snappy);
        const float outK = v->k_level * kSdCalOut;
        int active = 1;
        for (; i < n; i++)
        {
            const float bend = 1.f + SD_PITCH_DEPTH * eP;
            eP *= aP;
            p1 += d1 * bend;
            p2 += d2 * bend;
            p1 = p1 >= 1.f ? p1 - 1.f : p1;
            p2 = p2 >= 1.f ? p2 - 1.f : p2;
            eLo *= aLo;
            eHi *= aHi;
            eN *= aN;
            eT *= aT;
            const float body = sd_tri(p1) * eLo * W_LOW + sd_tri(p2) * eHi * W_HIGH;
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            const float raw = (float)(int32_t)seed * (1.f / 2147483648.f);
            const float n1 = a1 * (h1y + raw - h1x);
            const float n2 = a2 * (h2y + raw - h2x);
            h1x = h2x = raw;
            h1y = n1;
            h2y = n2;
            const float y = (body + (n1 * eN * snap + n2 * eT * W_TRANS) * W_NOISE) * outK;
            const float o = adc * (dcy + y - dcx);
            dcx = y;
            dcy = o;
            out[i] = o * gain;
            if (eLo < 0.001f && eN < 0.001f && eT < 0.001f)
            {
                active = 0;
                i++;
                break;
            }
        }
        v->phase1 = p1; v->phase2 = p2;
        v->env_lo = eLo; v->env_hi = eHi; v->env_noise = eN; v->env_pitch = eP; v->env_trans = eT;
        v->hp1_x = h1x; v->hp1_y = h1y; v->hp2_x = h2x; v->hp2_y = h2y;
        v->dc_x1 = dcx; v->dc_y1 = dcy;
        v->seed = seed;
        v->active = active;
    }
    for (; i < n; i++)
        out[i] = 0.f;
}

FD_RUN void chip_hh_run(MetalBank *restrict m, HH909 *restrict v, float *restrict out, int n, float gain)
{
    for (int i = 0; i < n; i++)
    {
        metal_tick(m);
        out[i] = hh909_tick(v) * gain;
    }
}

FD_RUN void chip_cym_run(MetalBank *restrict m, CYM909 *restrict v, float *restrict out, int n, float gain)
{
    for (int i = 0; i < n; i++)
    {
        metal_tick(m);
        out[i] = cym909_tick(v) * gain;
    }
}

/* Cowbell chip: only the two metal taps it listens to (A x 5/2, B x 7/4)
 * are generated, with their XOR, the band filter and the envelope. */
void chip_cb_run(MetalBank *restrict m, CB909 *restrict v, float *restrict out, int n, float gain)
{
    float env = v->env;
    int i = 0;
    if (v->bank && env >= 1e-5f)
    {
        float pa = m->m_phase[0], pb = m->m_phase[1], lo = v->bp_lo;
        const float ia = m->m_inc[0], ib = m->m_inc[1];
        const float tone = v->tone, alo = v->a_lo, ad = v->a_dec;
        const float g = (0.55f + 0.45f * v->accent) * v->level * 1.5f * gain;
        float s3 = 1.f, s5 = 1.f;
        for (; i < n; i++)
        {
            if (env < 1e-5f) { env = 0.f; break; }
            pa += ia; pa = pa >= 1.f ? pa - 1.f : pa;
            pb += ib; pb = pb >= 1.f ? pb - 1.f : pb;
            float qa = pa * 2.5f; qa -= (float)(int)qa;
            float qb = pb * 1.75f; qb -= (float)(int)qb;
            s3 = qa < 0.5f ? 1.f : -1.f;
            s5 = qb < 0.5f ? 1.f : -1.f;
            const float src = s3 * 0.55f + s5 * 0.45f - s3 * s5 * 0.25f * tone;
            lo = src + alo * (lo - src);
            env *= ad;
            out[i] = (src - lo * 0.35f) * env * g;
        }
        m->m_phase[0] = pa; m->m_phase[1] = pb;
        m->sq[3] = s3; m->sq[5] = s5;
        v->bp_lo = lo;
    }
    else
        env = 0.f;
    v->env = env;
    for (; i < n; i++)
        out[i] = 0.f;
}

/* Clap chip: the burst sequencer, noise band-pass and two envelopes. */
void chip_clap_run(CLAP909 *restrict c, float *restrict out, int n, float gain)
{
    if (c->bank)
    {
        for (int i = 0; i < n; i++)
            out[i] = clap909_tick(c) * gain;
        return;
    }
    int i = 0;
    if (c->active || c->env_burst >= 1e-5f || c->env_tail >= 1e-5f)
    {
        float eb = c->env_burst, et = c->env_tail, lo = c->bp_lo, hi = c->bp_hi;
        uint32_t seed = c->lfsr;
        int active = c->active, idx = c->burst_idx, next = c->samples_to_next;
        const int last = c->n_bursts - 1, spacing = c->burst_spacing;
        const float alo = c->a_lo, ahi = c->a_hi, ab = c->a_burst, at = c->a_tail;
        const float g = (0.5f + 0.5f * c->accent) * c->level * 2.4f * gain;
        for (; i < n; i++)
        {
            if (!active && eb < 1e-5f && et < 1e-5f)
                break;
            if (active && idx < last)
            {
                if (--next <= 0)
                {
                    idx++;
                    const float wobble = 1.f + ((float)(seed & 7u) - 3.5f) * 0.04f;
                    next = (int)((float)spacing * wobble);
                    eb = mx_clamp(1.f - (float)idx * 0.12f, 0.4f, 1.f);
                }
            }
            else if (idx >= last)
                active = 0;
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            const float nz = (float)(int32_t)seed * (1.f / 2147483648.f);
            lo = nz + alo * (lo - nz);
            const float hp = nz - lo;
            hi = hp + ahi * (hi - hp);
            eb *= ab;
            et *= at;
            eb = eb < 1e-5f ? 0.f : eb;
            et = et < 1e-5f ? 0.f : et;
            out[i] = hi * (eb * 0.85f + et * 0.45f) * g;
        }
        c->env_burst = eb; c->env_tail = et; c->bp_lo = lo; c->bp_hi = hi;
        c->lfsr = seed; c->active = active; c->burst_idx = idx; c->samples_to_next = next;
    }
    for (; i < n; i++)
        out[i] = 0.f;
}

/* Rim shot chip: two square oscillators, their sum/XOR blend, envelope
 * (the per-sample f/fs divisions of the model become one increment). */
void chip_rim_run(RS909 *restrict r, float *restrict out, int n, float gain)
{
    float env = r->env;
    int i = 0;
    if (env >= 1e-5f)
    {
        float p1 = r->phase1, p2 = r->phase2;
        const float d1 = r->f1 / r->fs, d2 = r->f2 / r->fs, ae = r->a_env;
        const float g = (0.55f + 0.45f * r->accent) * r->level * 1.9f * gain;
        const float ks = 0.5f * (1.f - r->tone), kx = r->tone;
        for (; i < n; i++)
        {
            if (env < 1e-5f) { env = 0.f; break; }
            p1 += d1; p1 = p1 >= 1.f ? p1 - 1.f : p1;
            p2 += d2; p2 = p2 >= 1.f ? p2 - 1.f : p2;
            const float s1 = p1 < 0.5f ? 1.f : -1.f;
            const float s2 = p2 < 0.5f ? 1.f : -1.f;
            const float osc = (s1 + s2) * ks + s1 * s2 * kx;
            env *= ae;
            out[i] = osc * env * g;
        }
        r->phase1 = p1; r->phase2 = p2;
    }
    else
        env = 0.f;
    r->env = env;
    for (; i < n; i++)
        out[i] = 0.f;
}

/* Toms: the three tom circuits one after the other over the run (each with
 * its state in registers), summed into the output. */
void chip_tom_run(TOM909 *restrict t, float *restrict out, int n, float gain)
{
    if (t->bank)
    {
        for (int i = 0; i < n; i++)
            out[i] = tom909_tick(t) * gain;
        return;
    }
    for (int i = 0; i < n; i++)
        out[i] = 0.f;
    uint32_t seed = t->lfsr;
    const float anl = t->a_noise_lp;
    uint32_t last = seed;
    for (int k = 0; k < TOM_N; k++)
    {
        float env = t->env[k];
        if (env < 1e-5f) { t->env[k] = 0.f; continue; }
        float ph = t->phase[k], pe = t->pitch_env[k], nl = t->noise_lp[k];
        const float f0 = t->base_hz[k] * t->inv_fs;
        const float ad = t->a_dec[k], ap = t->a_pitch[k];
        const float g = (0.55f + 0.45f * t->accent[k]) * t->level[k] * 1.7f * gain;
        uint32_t sd = seed;
        for (int i = 0; i < n; i++)
        {
            if (env < 1e-5f) { env = 0.f; break; }
            ph += f0 * (1.f + 0.55f * pe);
            ph = ph >= 1.f ? ph - 1.f : ph;
            const float tri = 1.f - 4.f * mx_abs(ph - 0.5f);
            const float body = tri - tri * tri * tri * 0.28f;
            sd ^= sd << 13; sd ^= sd >> 17; sd ^= sd << 5;
            const float nz = (float)(int32_t)sd * (1.f / 2147483648.f);
            nl = nz + anl * (nl - nz);
            const float att = env * env;
            const float tone = body * 0.78f + nl * 0.28f + (ph < 0.02f ? att * 0.35f : 0.f) + nz * att * 0.22f;
            env *= ad;
            pe *= ap;
            out[i] += tone * env * g;
        }
        t->env[k] = env; t->phase[k] = ph; t->pitch_env[k] = pe; t->noise_lp[k] = nl;
        last = sd;
    }
    t->lfsr = last; /* one shared noise source, like tick() (sequence order differs) */
}
