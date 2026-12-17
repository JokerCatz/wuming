/* theremin synth core: plain C11 + libm, no SDL. */
#ifndef THEREMIN_H
#define THEREMIN_H

#define TH_SR 48000
#define TH_NH 11 /* editable harmonics H2..H12 */
#define TH_NF 8  /* formant peaks */

/* X(field, min, max, default) */
#define TH_PARAMS(X) \
    X(master,      0,    1,    0.35f) \
    X(octave,     -3,    3,    0) \
    X(odd_db,    -40,   18,    0) \
    X(even_db,   -40,   40,    0) \
    X(tilt_db,   -12,    6,    0) \
    X(vol_bright,-12,   12,    0) \
    X(h2,  -40, 40, 0) X(h3,  -40, 40, 0) X(h4,  -40, 40, 0) X(h5,  -40, 40, 0) \
    X(h6,  -40, 40, 0) X(h7,  -40, 40, 0) X(h8,  -40, 40, 0) X(h9,  -40, 40, 0) \
    X(h10, -40, 40, 0) X(h11, -40, 40, 0) X(h12, -40, 40, 0) \
    X(noise_on,    0,    1,    0) \
    X(noise_level, 0,    1,    0.08f) \
    X(noise_freq,200, 8000, 2500) \
    X(form_on,     0,    1,    0) \
    X(form_q,      1,   30,    6) \
    X(f1_hz, 80, 6000, 200) X(f1_amt, 0, 4, 1) \
    X(f2_hz, 80, 6000, 290) X(f2_amt, 0, 4, 1) \
    X(f3_hz, 80, 6000, 415) X(f3_amt, 0, 4, 1) \
    X(f4_hz, 80, 6000, 520) X(f4_amt, 0, 4, 1) \
    X(f5_hz, 80, 6000, 810) X(f5_amt, 0, 4, 1) \
    X(f6_hz, 80, 6000,1020) X(f6_amt, 0, 4, 1) \
    X(f7_hz, 80, 6000,1400) X(f7_amt, 0, 4, 0) \
    X(f8_hz, 80, 6000,1710) X(f8_amt, 0, 4, 0) \
    X(lp_on,       0,    1,    0) \
    X(lp_hz,     100,16000, 4000) \
    X(lp_q,      0.5f,  12,  0.707f) \
    X(echo_on,     0,    1,    0) \
    X(echo_time, 0.05f,  1.5f, 0.36f) \
    X(echo_fb,     0,  0.9f, 0.34f) \
    X(echo_mix,    0,    1,  0.28f) \
    X(echo_tone, 500,12000, 2600) \
    X(rev_on,      0,    1,    1) \
    X(rev_time,  0.1f,   4,  0.45f) \
    X(rev_wet,     0,    1,  0.38f) \
    X(wave,        0,    1,    0) \
    X(vib_rate,    0,   10,  5.5f) \
    X(vib_depth,   0,  100,   28) \
    X(glide_ms,    5,  400,   40) \
    X(polish_on,   0,    1,    0) \
    X(breath,      0,  1.5f,   0) \
    X(center,      0,    1,    1) \
    X(tail_wet,    0,  0.3f, 0.06f) \
    X(tail_time, 0.5f,   4,  2.6f)

typedef struct {
#define X(f, lo, hi, d) float f;
    TH_PARAMS(X)
#undef X
} th_params;

void  th_defaults(th_params *p);          /* the measured tone, polish off */
void  th_clamp(th_params *p);
/* One dry sample. phase is in cycles and is advanced by f0/TH_SR first. */
double th_osc_sample(const th_params *p, double *phase, double f0, double amp);

typedef struct th_engine th_engine;
th_engine *th_new(void);
void th_free(th_engine *e);
/* Not real-time safe (may rebuild the reverb IR): don't run concurrently with th_process. */
void th_apply(th_engine *e, const th_params *p);
/* Render interleaved stereo. f0/amp ramp linearly from the previous call's values
   to the given ones over `frames`. */
void th_process(th_engine *e, double f0, double amp, float *out, int frames);
#endif
