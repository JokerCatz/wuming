#include "song.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_note(const char *s, float *midi) {
    if (!strcmp(s, "R")) { *midi = -1; return 0; }
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7}; /* A..G */
    if (*s < 'A' || *s > 'G') return -1;
    int k = base[*s++ - 'A'];
    if (*s == '#') { k++; s++; } else if (*s == 'b') { k--; s++; }
    if (*s < '0' || *s > '9' || s[1]) return -1;
    *midi = k + 12 * (*s - '0' + 1);
    return 0;
}

/* dyn holds the marked values and -1 elsewhere: fill the gaps, linear in beats */
static void fill_dyn(th_song *t, int from, int to) {
    int last = -1; double last_beat = 0, beat = 0;
    for (int i = from; i < to; beat += t->beats[i], i++) {
        if (t->dyn[i] < 0) continue;
        if (last < 0) for (int j = from; j < i; j++) t->dyn[j] = t->dyn[i];
        else {
            double b = last_beat;
            for (int j = last + 1; j < i; j++) {
                b += t->beats[j - 1];
                t->dyn[j] = t->dyn[last] + (t->dyn[i] - t->dyn[last]) * (b - last_beat) / (beat - last_beat);
            }
        }
        last = i; last_beat = beat;
    }
    for (int j = last < 0 ? from : last + 1; j < to; j++) t->dyn[j] = last < 0 ? .75f : t->dyn[last];
}

int th_song_load(const char *path, th_song *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    th_song t; memset(&t, 0, sizeof t);
    t.tempo = 90; t.nparts = 1; t.gain[0] = 1;
    int cap = 0, bad = 0;
    char line[256], name[48]; float v, mark = -1;
    while (!bad && fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || !strncmp(line, "title ", 6)) continue;
        if (!strncmp(line, "style expressive", 16)) { t.expressive = 1; continue; }
        if (sscanf(line, "tempo %f", &v) == 1) { if (v >= 10 && v <= 600) t.tempo = v; else bad = 1; continue; }
        if (sscanf(line, "dyn %f", &v) == 1) { if (v >= 0 && v <= 1) mark = v; else bad = 1; continue; }
        if (!strncmp(line, "part ", 5)) {
            if (t.nparts == TH_MAX_PARTS || sscanf(line, "part %47[a-zA-Z0-9_] %f", name, &v) != 2 || !(v >= 0 && v <= 2)) { bad = 1; break; }
            memcpy(t.preset[t.nparts], name, sizeof name);
            t.gain[t.nparts] = v;
            t.start[t.nparts++] = t.n; mark = -1;
            continue;
        }
        float midi;
        if (sscanf(line, "%15s %f", name, &v) != 2 || parse_note(name, &midi) || !(v > 0 && v <= 1024)) { bad = 1; break; }
        if (t.n == cap) {
            cap = cap ? cap * 2 : 128;
            float *x = realloc(t.midi, cap * sizeof *x); if (!x) { bad = 1; break; } t.midi = x;
            x = realloc(t.beats, cap * sizeof *x); if (!x) { bad = 1; break; } t.beats = x;
            x = realloc(t.dyn, cap * sizeof *x); if (!x) { bad = 1; break; } t.dyn = x;
        }
        t.midi[t.n] = midi; t.dyn[t.n] = mark; t.beats[t.n++] = v; mark = -1;
    }
    fclose(f);
    t.start[t.nparts] = t.n;
    for (int k = 0; !bad && k < t.nparts; k++) if (t.start[k] == t.start[k + 1]) bad = 1;
    if (bad || !t.n) { th_song_free(&t); return -2; }
    for (int k = 0; k < t.nparts; k++) fill_dyn(&t, t.start[k], t.start[k + 1]);
    *out = t;
    return 0;
}

void th_song_free(th_song *s) {
    free(s->midi); free(s->beats); free(s->dyn);
    s->midi = s->beats = s->dyn = NULL; s->n = 0;
}

static int frames_of(const th_song *s, int k) { return (int)floor(s->beats[k] * 60.0 / s->tempo * TH_PERF_HZ + .5); }
static double clampd(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }

/* keep in step with web/song.js */
int th_song_render(const th_song *s, int part, const th_params *p, th_perf *out) {
    const double PI = 3.14159265358979323846;
    int total = 0;
    for (int q = 0; q < s->nparts; q++) {
        int len = 0;
        for (int k = s->start[q]; k < s->start[q + 1]; k++) len += frames_of(s, k);
        if (len > total) total = len;
    }
    total += 120;
    float *f0 = malloc(total * sizeof *f0), *amp = malloc(total * sizeof *amp);
    if (!f0 || !amp) { free(f0); free(amp); return -1; }
    double pitch = 69, vol = 0, vib = 0, glide = 1 - exp(-10.0 / p->glide_ms);
    int w = 0, fresh = 1, from = s->start[part], to = s->start[part + 1];
    for (int k = from; k < to; k++) {
        int n = frames_of(s, k), rest = s->midi[k] < 0;
        int same = 0, ends = k == to - 1 || s->midi[k + 1] < 0;
        if (s->expressive && !rest) {
            if (!fresh) {
                double step = fabs(s->midi[k] - s->midi[k - 1]);
                glide = 1 - exp(-10.0 / (p->glide_ms * (.6 + .1 * (step < 12 ? step : 12))));
                same = step == 0;
            }
        }
        if (!rest && fresh) { pitch = s->midi[k]; fresh = 0; }
        double d0 = s->dyn[k], d1 = k + 1 < to ? s->dyn[k + 1] : d0;
        for (int i = 0; i < n; i++) {
            if (!rest) pitch += (s->midi[k] - pitch) * glide;
            double depth, target;
            if (s->expressive) {
                double ramp = clampd((i / 100.0 - .22) / .5, .06, 1);
                depth = ramp;
                vib += 2 * PI * p->vib_rate * (.94 + .12 * ramp) / TH_PERF_HZ;
                target = rest ? 0 : (d0 + (d1 - d0) * i / n) * (.82 + .18 * sin(PI * i / n));
                if (same && i < 7) target *= .45;
                if (!rest && ends) {
                    double rel = k == to - 1 ? n * .7 : (n / 2 < 30 ? n / 2 : 30);
                    target *= clampd((n - i) / (rel > 1 ? rel : 1), 0, 1);
                }
                vol += (target - vol) * .18;
            } else {
                depth = clampd((i - 10) / 30.0, .25, 1);
                vib += 2 * PI * p->vib_rate / TH_PERF_HZ;
                target = rest ? 0 : k == to - 1 ? .75 * fmax(0, 1 - i / (n * .85)) : .6 + .25 * sin(PI * i / n);
                vol += (target - vol) * .12;
            }
            f0[w] = 440 * pow(2, (pitch + p->vib_depth / 100 * depth * sin(vib) - 69) / 12);
            amp[w++] = vol;
        }
        if (rest) fresh = 1;
    }
    for (; w < total; w++) { f0[w] = w ? f0[w - 1] : 440; amp[w] = 0; }
    *out = (th_perf){total, f0, amp};
    return 0;
}
