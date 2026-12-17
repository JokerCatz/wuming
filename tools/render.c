/* usage: render in.perf|in.song in.preset out.wav */
#include "../core/song.h"
#include <string.h>
#include <stdint.h>
#include <stdio.h>
int main(int argc, char **argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s in.perf in.preset out.wav\n", argv[0]); return 2; }
    th_perf perf; th_params p;
    if (th_preset_load(argv[2], &p)) { fprintf(stderr, "cannot read template %s\n", argv[2]); return 1; }
    const char *dot = strrchr(argv[1], '.');
    th_song song;
    int bad = dot && !strcmp(dot, ".song") ? th_song_load(argv[1], &song) || th_song_render(&song, &p, &perf)
                                           : th_perf_load(argv[1], &perf);
    if (bad) { fprintf(stderr, "cannot read performance %s\n", argv[1]); return 1; }
    FILE *o = fopen(argv[3], "wb");
    if (!o) { perror(argv[3]); return 1; }
    int step = TH_SR / TH_PERF_HZ;
    int tail = (int)((p.rev_time + (p.echo_on > .5f ? 4 : .5f) + (p.polish_on > .5f ? p.tail_time : 0)) * TH_PERF_HZ);
    uint32_t data = (uint32_t)(perf.n + tail) * step * 4;
    uint32_t h[11] = {0x46464952, data + 36, 0x45564157, 0x20746d66, 16, 0x20001, TH_SR, TH_SR * 4, 0x100004, 0x61746164, data};
    fwrite(h, 4, 11, o);
    th_engine *e = th_new();
    th_apply(e, &p);
    float buf[2 * (TH_SR / TH_PERF_HZ)]; int16_t pcm[2 * (TH_SR / TH_PERF_HZ)];
    for (int i = 0; i < perf.n + tail; i++) {
        int in = i < perf.n;
        th_process(e, perf.f0[in ? i : perf.n - 1], in ? perf.amp[i] : 0, buf, step);
        for (int k = 0; k < 2 * step; k++) pcm[k] = (int16_t)(buf[k] * 32767);
        fwrite(pcm, 2, 2 * step, o);
    }
    th_free(e); th_perf_free(&perf);
    return fclose(o) != 0;
}
