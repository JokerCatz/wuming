#include "theremin.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void th_defaults(th_params *p) {
#define X(f, lo, hi, d) p->f = d;
    TH_PARAMS(X)
#undef X
}

void th_clamp(th_params *p) {
#define X(f, lo, hi, d) if (!(p->f >= lo)) p->f = lo; if (p->f > hi) p->f = hi;
    TH_PARAMS(X)
#undef X
}

/* Harmonic levels (dB re fundamental) measured from the reference recording,
   at three pitches; interpolated between them, held flat outside. */
static const double knot_hz[3] = {320, 395, 495};
static const double knot_db[3][TH_NH] = {
    {-44, -20, -56, -26, -66, -32, -78, -38, -72, -46, -70},
    {-32, -18, -48, -25, -69, -30, -62, -38, -62, -46, -78},
    {-30, -16, -57, -23, -61, -31, -60, -40, -74, -48, -98},
};

double th_osc_sample(const th_params *p, double *phase, double f0, double amp) {
    *phase += f0 / TH_SR;
    *phase -= floor(*phase);
    double w = 2 * M_PI * *phase;
    double y = sin(w);

    int k = f0 < knot_hz[1] ? 0 : 1;
    double t = (f0 - knot_hz[k]) / (knot_hz[k + 1] - knot_hz[k]);
    t = t < 0 ? 0 : t > 1 ? 1 : t;

    const float off[TH_NH] = {p->h2, p->h3, p->h4, p->h5, p->h6, p->h7,
                              p->h8, p->h9, p->h10, p->h11, p->h12};
    for (int i = 0; i < TH_NH; i++) {
        int h = i + 2;
        double fade = (16000 - f0 * h) / 2000; /* keep partials away from Nyquist */
        if (fade <= 0) break;
        if (fade > 1) fade = 1;
        double base = knot_db[k][i] + t * (knot_db[k + 1][i] - knot_db[k][i]);
        if (p->wave > 0) base += p->wave * (-20 * log10(h) - base); /* towards a sawtooth */
        double db = base + off[i] + (h & 1 ? p->odd_db : p->even_db)
                  + (h - 1) * (p->tilt_db + p->vol_bright * (amp - 0.7) / 2);
        if (p->breath > 0) {
            /* partials grow with playing level, more so the higher they are (measured; D-Lev's vmod) */
            double lv = 20 * log10(amp + 1e-6) + 9; lv = lv < -28 ? -28 : lv > 3 ? 3 : lv;
            db += p->breath * 0.42 * (h - 1) * lv;
        }
        if (db > 0) db = 0;
        y += pow(10, db / 20) * fade * sin(h * w);
    }
    return y * amp;
}

/* ---- engine: osc -> noise -> formants -> low-pass -> echo -> reverb ---- */
#include "reverb.h"
#include <stdint.h>
#include <stdlib.h>

typedef struct { double b0, b1, b2, a1, a2, z1, z2; } biquad;

static double bq_tick(biquad *q, double x) {
    double y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
static void bq_set(biquad *q, int lowpass, double hz, double Q) {
    double w = 2 * M_PI * hz / TH_SR, cs = cos(w), al = sin(w) / (2 * Q), a0 = 1 + al;
    if (lowpass) { q->b0 = q->b2 = (1 - cs) / 2 / a0; q->b1 = (1 - cs) / a0; }
    else         { q->b0 = al / a0; q->b1 = 0; q->b2 = -al / a0; }
    q->a1 = -2 * cs / a0; q->a2 = (1 - al) / a0;
}

#define ECHO_MAX (2 * TH_SR)
struct th_engine {
    th_params p;
    double phase, f0, amp;
    uint32_t rng;
    biquad noise_bp, form[TH_NF], lp;
    float echo[ECHO_MAX][2], echo_lp[2];
    int echo_pos;
    th_reverb *rev, *tail;
    float ir_time, ir_center, tail_time, tail_center;
};

th_engine *th_new(void) {
    th_engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->rev = th_reverb_new(5 * TH_SR);
    e->tail = th_reverb_new(5 * TH_SR);
    if (!e->rev || !e->tail) { th_free(e); return NULL; }
    e->f0 = 440; e->rng = 1;
    th_params p; th_defaults(&p);
    th_apply(e, &p);
    return e;
}

void th_free(th_engine *e) {
    if (!e) return;
    th_reverb_free(e->rev);
    th_reverb_free(e->tail);
    free(e);
}

void th_apply(th_engine *e, const th_params *p) {
    e->p = *p;
    th_clamp(&e->p);
    p = &e->p;
    bq_set(&e->noise_bp, 0, p->noise_freq, 1.2);
    const float hz[TH_NF] = {p->f1_hz, p->f2_hz, p->f3_hz, p->f4_hz, p->f5_hz, p->f6_hz, p->f7_hz, p->f8_hz};
    for (int i = 0; i < TH_NF; i++) bq_set(&e->form[i], 0, hz[i], p->form_q);
    bq_set(&e->lp, 1, p->lp_hz, p->lp_q);
    int on = p->polish_on > .5f;
    float center = on ? p->center : 0;
    if (e->ir_time != p->rev_time || e->ir_center != center) {
        th_reverb_make_ir(e->rev, p->rev_time, 0.028f - 0.006f * center, 4500, center);
        e->ir_time = p->rev_time; e->ir_center = center;
    }
    if (on && p->tail_wet > 0 && (e->tail_time != p->tail_time || e->tail_center != center)) {
        th_reverb_make_ir(e->tail, p->tail_time, 0.060f, 3200, center);
        e->tail_time = p->tail_time; e->tail_center = center;
    }
}

void th_process(th_engine *e, double f0, double amp, float *out, int frames) {
    const th_params *p = &e->p;
    const float amt[TH_NF] = {p->f1_amt, p->f2_amt, p->f3_amt, p->f4_amt, p->f5_amt, p->f6_amt, p->f7_amt, p->f8_amt};
    double oct = pow(2, lrintf(p->octave));
    int delay = (int)(p->echo_time * TH_SR);
    double tone = 1 - exp(-2 * M_PI * p->echo_tone / TH_SR);
    for (int n = 0; n < frames; n++) {
        double t = (double)(n + 1) / frames;
        double f = (e->f0 + (f0 - e->f0) * t) * oct, a = e->amp + (amp - e->amp) * t;
        double y = th_osc_sample(p, &e->phase, f, a);

        e->rng = e->rng * 1664525u + 1013904223u;
        double nz = bq_tick(&e->noise_bp, (int32_t)e->rng / 2147483648.0);
        if (p->noise_on > .5f) y += nz * p->noise_level * a;

        double fs = 0;
        for (int i = 0; i < TH_NF; i++) fs += amt[i] * bq_tick(&e->form[i], y);
        if (p->form_on > .5f) y = 0.35 * y + fs;

        double l = bq_tick(&e->lp, y);
        if (p->lp_on > .5f) y = l;

        float s[2] = {y, y};
        int rd = (e->echo_pos - delay + ECHO_MAX) % ECHO_MAX;
        for (int c = 0; c < 2; c++) e->echo_lp[c] += tone * (e->echo[rd][c] - e->echo_lp[c]);
        float in_gain = p->echo_on > .5f ? 1 : 0;
        e->echo[e->echo_pos][0] = s[0] * in_gain + e->echo_lp[1] * p->echo_fb + 1e-20f;
        e->echo[e->echo_pos][1] = e->echo_lp[0] * p->echo_fb + 1e-20f;
        e->echo_pos = (e->echo_pos + 1) % ECHO_MAX;
        for (int c = 0; c < 2; c++) s[c] += p->echo_mix * e->echo_lp[c];

        float wet[2], tw[2] = {0, 0}, w = 0, wt = 0;
        if (p->rev_on > .5f) {
            w = p->rev_wet;
            if (p->polish_on > .5f) { w *= 1 - p->center * (1 - 0.16f / 0.38f); wt = p->tail_wet; }
            if (w + wt > 1) w = 1 - wt;
        }
        th_reverb_tick(e->rev, s, wet);
        if (wt > 0) th_reverb_tick(e->tail, s, tw);
        for (int c = 0; c < 2; c++) {
            double v = (s[c] * (1 - w - wt) + wet[c] * w + tw[c] * wt) * p->master;
            double m = fabs(v); /* transparent below 0.8, soft knee above: don't colour the timbre */
            if (m > 0.8) v = copysign(0.8 + 0.2 * tanh((m - 0.8) / 0.2), v);
            out[2 * n + c] = v;
        }
    }
    e->f0 = f0; e->amp = amp;
}
