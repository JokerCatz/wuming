/* .song: notes only. Vibrato and glide come from the template at render time.
   Part 0 is the melody; `part <preset> <gain>` starts an accompaniment part with its own template. */
#ifndef TH_SONG_H
#define TH_SONG_H
#include "files.h"

#define TH_MAX_PARTS 4
typedef struct {
    int n;                       /* notes, all parts */
    float tempo;
    float *midi, *beats, *dyn;   /* midi < 0 is a rest; dyn is the loudness at the start of the note */
    int expressive;
    int nparts, start[TH_MAX_PARTS + 1]; /* part k owns notes [start[k], start[k+1]) */
    char preset[TH_MAX_PARTS][48];
    float gain[TH_MAX_PARTS];
} th_song;

int  th_song_load(const char *path, th_song *out); /* 0 = ok; on failure *out is untouched */
void th_song_free(th_song *s);
/* Performance of one part played the way template p says. Every part comes out the same length,
   and the length does not depend on p. */
int  th_song_render(const th_song *s, int part, const th_params *p, th_perf *out);
#endif
