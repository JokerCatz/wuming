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

int th_song_load(const char *path, th_song *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    th_song t = {0, 90, NULL, NULL};
    int cap = 0, bad = 0;
    char line[256], name[16]; float v;
    while (!bad && fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || !strncmp(line, "title ", 6)) continue;
        if (sscanf(line, "tempo %f", &v) == 1) { if (v >= 10 && v <= 600) t.tempo = v; else bad = 1; continue; }
        float midi;
        if (sscanf(line, "%15s %f", name, &v) != 2 || parse_note(name, &midi) || !(v > 0 && v <= 256)) { bad = 1; break; }
        if (t.n == cap) {
            cap = cap ? cap * 2 : 128;
            float *x = realloc(t.midi, cap * sizeof *x); if (!x) { bad = 1; break; } t.midi = x;
            x = realloc(t.beats, cap * sizeof *x); if (!x) { bad = 1; break; } t.beats = x;
        }
        t.midi[t.n] = midi; t.beats[t.n++] = v;
    }
    fclose(f);
    if (bad || !t.n) { th_song_free(&t); return -2; }
    *out = t;
    return 0;
}

void th_song_free(th_song *s) {
    free(s->midi); free(s->beats);
    s->midi = s->beats = NULL; s->n = 0;
}

/* keep in step with web/song.js */
int th_song_render(const th_song *s, const th_params *p, th_perf *out) {
    const int tail = 120;
    int total = tail;
    for (int k = 0; k < s->n; k++) total += (int)floor(s->beats[k] * 60.0 / s->tempo * TH_PERF_HZ + .5);
    float *f0 = malloc(total * sizeof *f0), *amp = malloc(total * sizeof *amp);
    if (!f0 || !amp) { free(f0); free(amp); return -1; }
    double pitch = 69, vol = 0, vib = 0, glide = 1 - exp(-10.0 / p->glide_ms);
    int w = 0, fresh = 1;
    for (int k = 0; k < s->n; k++) {
        int n = (int)floor(s->beats[k] * 60.0 / s->tempo * TH_PERF_HZ + .5);
        int rest = s->midi[k] < 0;
        if (!rest && fresh) { pitch = s->midi[k]; fresh = 0; }
        for (int i = 0; i < n; i++) {
            if (!rest) pitch += (s->midi[k] - pitch) * glide;
            double ramp = (i - 10) / 30.0; ramp = ramp < .25 ? .25 : ramp > 1 ? 1 : ramp;
            vib += 2 * 3.14159265358979323846 * p->vib_rate / TH_PERF_HZ;
            double target = rest ? 0 : k == s->n - 1 ? .75 * fmax(0, 1 - i / (n * .85))
                          : .6 + .25 * sin(3.14159265358979323846 * i / n);
            vol += (target - vol) * .12;
            f0[w] = 440 * pow(2, (pitch + p->vib_depth / 100 * ramp * sin(vib) - 69) / 12);
            amp[w++] = vol;
        }
        if (rest) fresh = 1;
    }
    for (; w < total; w++) { f0[w] = w ? f0[w - 1] : 440; amp[w] = 0; }
    *out = (th_perf){total, f0, amp};
    return 0;
}
