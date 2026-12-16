/* .song: notes only. Vibrato and glide come from the template at render time. */
#ifndef TH_SONG_H
#define TH_SONG_H
#include "files.h"

typedef struct {
    int n;
    float tempo;
    float *midi, *beats; /* midi < 0 is a rest */
} th_song;

int  th_song_load(const char *path, th_song *out); /* 0 = ok; on failure *out is untouched */
void th_song_free(th_song *s);
/* Performance for this song played the way template p says. Length does not depend on p. */
int  th_song_render(const th_song *s, const th_params *p, th_perf *out);
#endif
