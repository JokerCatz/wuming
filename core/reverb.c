#include "reverb.h"
#include "theremin.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define B TH_REV_BLOCK
#define N (2 * B)
typedef struct { float re, im; } cpx;

struct th_reverb {
    int max_parts, parts, pos, fill;
    cpx *ir[2], *hist[2];
    float in[2][N], out[2][B];
    cpx tw[N / 2];
};

static void fft(const th_reverb *r, cpx *a, int inverse) {
    for (int i = 1, j = 0; i < N; i++) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) { cpx t = a[i]; a[i] = a[j]; a[j] = t; }
    }
    for (int len = 2; len <= N; len <<= 1)
        for (int i = 0; i < N; i += len)
            for (int k = 0; k < len / 2; k++) {
                cpx w = r->tw[k * (N / len)];
                if (inverse) w.im = -w.im;
                cpx u = a[i + k], b = a[i + k + len / 2];
                cpx v = {b.re * w.re - b.im * w.im, b.re * w.im + b.im * w.re};
                a[i + k] = (cpx){u.re + v.re, u.im + v.im};
                a[i + k + len / 2] = (cpx){u.re - v.re, u.im - v.im};
            }
}

th_reverb *th_reverb_new(int max_ir) {
    th_reverb *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->max_parts = (max_ir + B - 1) / B;
    r->parts = 1;
    for (int k = 0; k < N / 2; k++)
        r->tw[k] = (cpx){cosf(-2 * 3.14159265f * k / N), sinf(-2 * 3.14159265f * k / N)};
    for (int c = 0; c < 2; c++) {
        r->ir[c] = calloc((size_t)r->max_parts * N, sizeof(cpx));
        r->hist[c] = calloc((size_t)r->max_parts * N, sizeof(cpx));
        if (!r->ir[c] || !r->hist[c]) { th_reverb_free(r); return NULL; }
    }
    return r;
}

void th_reverb_free(th_reverb *r) {
    if (!r) return;
    for (int c = 0; c < 2; c++) { free(r->ir[c]); free(r->hist[c]); }
    free(r);
}

void th_reverb_set_ir(th_reverb *r, const float *l, const float *rr, int len) {
    if (len > r->max_parts * B) len = r->max_parts * B;
    r->parts = (len + B - 1) / B;
    if (r->parts < 1) r->parts = 1;
    r->pos = r->fill = 0;
    memset(r->in, 0, sizeof r->in);
    memset(r->out, 0, sizeof r->out);
    for (int c = 0; c < 2; c++) {
        const float *src = c ? rr : l;
        memset(r->hist[c], 0, (size_t)r->max_parts * N * sizeof(cpx));
        for (int p = 0; p < r->parts; p++) {
            cpx *d = r->ir[c] + p * N;
            for (int i = 0; i < N; i++)
                d[i] = (cpx){i < B && p * B + i < len ? src[p * B + i] : 0, 0};
            fft(r, d, 0);
        }
    }
}

void th_reverb_make_ir(th_reverb *r, float seconds, float predelay, float lowpass_hz, float center) {
    double theta = (90 - 67.2 * center) * 3.14159265358979 / 180; /* 90 deg = independent channels */
    float shared = cos(theta), own = sin(theta);
    int pre = (int)(predelay * TH_SR) - B; /* the block latency is part of the predelay */
    int len = (int)(seconds * TH_SR);
    float *ir[2];
    for (int c = 0; c < 2; c++) {
        ir[c] = calloc(pre + len, sizeof(float));
        if (!ir[c]) { if (c) free(ir[0]); return; }
        uint32_t s = c ? 0x9e3779b9u : 0x7f4a7c15u, sm = 0x2545f491u;
        /* RBJ high-pass 200 Hz and low-pass 4500 Hz */
        double b[2][3], a[2][2], z[2][2] = {{0}};
        for (int f = 0; f < 2; f++) {
            double w = 2 * 3.14159265358979 * (f ? lowpass_hz : 200) / TH_SR;
            double cs = cos(w), al = sin(w) / 1.41421356, a0 = 1 + al;
            double e = f ? 1 - cs : 1 + cs;
            b[f][0] = e / 2 / a0; b[f][1] = (f ? e : -e) / a0; b[f][2] = b[f][0];
            a[f][0] = -2 * cs / a0; a[f][1] = (1 - al) / a0;
        }
        double energy = 0;
        for (int i = 0; i < len; i++) {
            double g = -6;
            for (int k = 0; k < 12; k++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; g += s / 4294967296.0; }
            double m = -6;
            for (int k = 0; k < 12; k++) { sm ^= sm << 13; sm ^= sm >> 17; sm ^= sm << 5; m += sm / 4294967296.0; }
            if (center > 0) g = shared * m + own * g;
            double x = g * exp(-6.9 * i / len);
            for (int f = 0; f < 2; f++) {
                double y = b[f][0] * x + z[f][0];
                z[f][0] = b[f][1] * x - a[f][0] * y + z[f][1];
                z[f][1] = b[f][2] * x - a[f][1] * y;
                x = y;
            }
            ir[c][pre + i] = x;
            energy += x * x;
        }
        float norm = energy > 0 ? 1 / sqrt(energy) : 0;
        for (int i = 0; i < len; i++) ir[c][pre + i] *= norm;
    }
    th_reverb_set_ir(r, ir[0], ir[1], pre + len);
    free(ir[0]); free(ir[1]);
}

void th_reverb_tick(th_reverb *r, const float in[2], float out[2]) {
    for (int c = 0; c < 2; c++) {
        out[c] = r->out[c][r->fill];
        r->in[c][B + r->fill] = in[c];
    }
    if (++r->fill < B) return;
    r->fill = 0;
    for (int c = 0; c < 2; c++) {
        cpx *x = r->hist[c] + r->pos * N, acc[N] = {{0, 0}};
        for (int i = 0; i < N; i++) x[i] = (cpx){r->in[c][i], 0};
        fft(r, x, 0);
        for (int p = 0, q = r->pos; p < r->parts; p++, q = q ? q - 1 : r->parts - 1) {
            const cpx *h = r->ir[c] + p * N, *s = r->hist[c] + q * N;
            for (int i = 0; i < N; i++) {
                acc[i].re += h[i].re * s[i].re - h[i].im * s[i].im;
                acc[i].im += h[i].re * s[i].im + h[i].im * s[i].re;
            }
        }
        fft(r, acc, 1);
        for (int i = 0; i < B; i++) r->out[c][i] = acc[B + i].re / N;
        memcpy(r->in[c], r->in[c] + B, B * sizeof(float));
    }
    r->pos = (r->pos + 1) % r->parts;
}
