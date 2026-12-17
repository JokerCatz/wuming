/* usage: render in.perf|in.song in.preset out.wav   (song parts load their templates from presets/) */
#include "../core/song.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s in.perf|in.song in.preset out.wav\n", argv[0]); return 2; }
    th_perf perf[TH_MAX_PARTS]; th_params p[TH_MAX_PARTS]; float gain[TH_MAX_PARTS] = {1};
    int n = 1;
    if (th_preset_load(argv[2], &p[0])) { fprintf(stderr, "cannot read template %s\n", argv[2]); return 1; }
    const char *dot = strrchr(argv[1], '.');
    if (dot && !strcmp(dot, ".song")) {
        th_song song;
        if (th_song_load(argv[1], &song)) { fprintf(stderr, "cannot read song %s\n", argv[1]); return 1; }
        n = song.nparts;
        for (int k = 0; k < n; k++) {
            if (k) {
                char path[128]; snprintf(path, sizeof path, "presets/%s.preset", song.preset[k]);
                if (th_preset_load(path, &p[k])) { fprintf(stderr, "cannot read template %s\n", path); return 1; }
                gain[k] = song.gain[k];
            }
            if (th_song_render(&song, k, &p[k], &perf[k])) return 1;
        }
        th_song_free(&song);
    } else if (th_perf_load(argv[1], &perf[0])) { fprintf(stderr, "cannot read performance %s\n", argv[1]); return 1; }
    FILE *o = fopen(argv[3], "wb");
    if (!o) { perror(argv[3]); return 1; }
    int step = TH_SR / TH_PERF_HZ, len = perf[0].n;
    int tail = (int)((p[0].rev_time + (p[0].echo_on > .5f ? 4 : .5f) + (p[0].polish_on > .5f ? p[0].tail_time : 0)) * TH_PERF_HZ);
    uint32_t data = (uint32_t)(len + tail) * step * 4;
    uint32_t h[11] = {0x46464952, data + 36, 0x45564157, 0x20746d66, 16, 0x20001, TH_SR, TH_SR * 4, 0x100004, 0x61746164, data};
    fwrite(h, 4, 11, o);
    th_engine *e[TH_MAX_PARTS];
    for (int k = 0; k < n; k++) { e[k] = th_new(); if (!e[k]) return 1; th_apply(e[k], &p[k]); }
    float buf[2 * (TH_SR / TH_PERF_HZ)], mix[2 * (TH_SR / TH_PERF_HZ)]; int16_t pcm[2 * (TH_SR / TH_PERF_HZ)];
    for (int i = 0; i < len + tail; i++) {
        int in = i < len;
        for (int k = 0; k < n; k++) {
            th_process(e[k], perf[k].f0[in ? i : len - 1], in ? perf[k].amp[i] : 0, k ? buf : mix, step);
            if (k) for (int j = 0; j < 2 * step; j++) mix[j] += gain[k] * buf[j];
        }
        for (int j = 0; j < 2 * step; j++) {
            float v = mix[j] > 1 ? 1 : mix[j] < -1 ? -1 : mix[j];
            pcm[j] = (int16_t)(v * 32767);
        }
        fwrite(pcm, 2, 2 * step, o);
    }
    for (int k = 0; k < n; k++) { th_free(e[k]); th_perf_free(&perf[k]); }
    return fclose(o) != 0;
}
