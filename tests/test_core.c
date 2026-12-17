#include "../core/theremin.h"
#include <math.h>
#include "../core/files.h"
#include "../core/reverb.h"
#include "../core/song.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(ok, ...) do { printf("%s ", (ok) ? "  ok  " : " FAIL "); printf(__VA_ARGS__); puts(""); fails += !(ok); } while (0)

static void golden_dry(void) {
    FILE *f = fopen("build/golden.f64", "rb");
    th_params p; th_defaults(&p);
    double row[3], ph = 0, worst = 0; int n = 0;
    while (f && fread(row, 8, 3, f) == 3) {
        double d = fabs(th_osc_sample(&p, &ph, row[0], row[1]) - row[2]);
        if (!(d <= worst)) worst = d;
        n++;
    }
    if (f) fclose(f);
    CHECK(n == 96000 && worst < 1e-3, "golden_dry: %d samples, max |C - python| = %g", n, worst);
}

static void breath_dump(void) { /* reference for the web engine */
    FILE *in = fopen("build/golden.f64", "rb"), *out = fopen("build/breath_c.f64", "wb");
    th_params p; th_defaults(&p); p.breath = 1;
    double row[3], ph = 0, diff = 0; int n = 0;
    while (in && out && fread(row, 8, 3, in) == 3) {
        double y = th_osc_sample(&p, &ph, row[0], row[1]);
        fwrite(&y, 8, 1, out); diff += fabs(y - row[2]); n++;
    }
    if (in) fclose(in);
    if (out) fclose(out);
    CHECK(n == 96000 && diff / n > 1e-3, "breath changes the tone when on");
}

static void files(void) {
    th_params a, b; th_defaults(&a); a.rev_time = 1.25f; a.h5 = -7;
    CHECK(!th_preset_save("build/t.preset", &a) && !th_preset_load("build/t.preset", &b)
          && !memcmp(&a, &b, sizeof a), "preset roundtrip");
    FILE *f = fopen("build/bad", "w"); fputs("\x01garbage\n???", f); fclose(f);
    b = a;
    CHECK(th_preset_load("build/bad", &b) && !memcmp(&a, &b, sizeof a), "garbage preset rejected, target untouched");
    f = fopen("build/wild.preset", "w"); fputs("rev_wet = 99\nnot_a_key = 3\n", f); fclose(f);
    CHECK(!th_preset_load("build/wild.preset", &b) && b.rev_wet == 1, "out-of-range clamped, unknown key ignored");
    float hz[3] = {440, 441, 442}, am[3] = {0, .5, 1};
    th_perf p = {3, hz, am}, q = {0};
    CHECK(!th_perf_save("build/t.perf", &p) && !th_perf_load("build/t.perf", &q) && q.n == 3 && q.f0[2] == 442, "perf roundtrip");
    th_perf_free(&q);
    CHECK(th_perf_load("build/bad", &q) && q.n == 0, "garbage perf rejected");
    f = fopen("build/empty.perf", "w"); fclose(f);
    CHECK(th_perf_load("build/empty.perf", &q), "empty perf rejected");
}

static void convolution(void) {
    enum { L = 1000, M = 4000 };
    static float ir[L], x[M];
    srand(3);
    for (int i = 0; i < L; i++) ir[i] = rand() / (float)RAND_MAX - .5f;
    for (int i = 0; i < M; i++) x[i] = rand() / (float)RAND_MAX - .5f;
    th_reverb *r = th_reverb_new(L); th_reverb_set_ir(r, ir, ir, L);
    double worst = 0;
    for (int n = 0; n < M; n++) {
        float in[2] = {x[n], x[n]}, out[2];
        th_reverb_tick(r, in, out);
        double ref = 0; int m = n - TH_REV_BLOCK;
        for (int k = 0; k < L && k <= m; k++) ref += (double)ir[k] * x[m - k];
        double d = fabs(out[0] - ref) / 10; if (!(d <= worst)) worst = d;
    }
    th_reverb_free(r);
    CHECK(worst < 1e-4, "partitioned == direct convolution (%g)", worst);
}

static void engine(void) {
    th_engine *e = th_new(); float buf[512];
    th_params p;
    int finite = 1;
    for (int c = 0; c < 2; c++) {
#define X(n, lo, hi, d) p.n = c ? hi : lo;
        TH_PARAMS(X)
#undef X
        th_apply(e, &p);
        for (int i = 0; i < 400; i++) {
            th_process(e, i & 1 ? 20 : 8000, (i / 7) & 1, buf, 256);
            for (int k = 0; k < 512; k++) finite &= isfinite(buf[k]) && fabsf(buf[k]) <= 1;
        }
    }
    CHECK(finite, "all-min / all-max params stay finite and in range");
    th_free(e);
    e = th_new();
    for (int i = 0; i < 200; i++) th_process(e, 440, 1, buf, 256);
    double on = 0, off = 0;
    for (int k = 0; k < 512; k++) on = fmax(on, fabsf(buf[k]));
    for (int i = 0; i < 400; i++) th_process(e, 440, 0, buf, 256);
    for (int k = 0; k < 512; k++) off = fmax(off, fabsf(buf[k]));
    CHECK(on > .05 && off < on / 1000, "sounds when played, < -60 dB after release (%g -> %g)", on, off);
    th_free(e);
}

static void songs(void) {
    th_song s = {0};
    CHECK(!th_song_load("songs/04_going_home.song", &s) && s.n > 40 && s.tempo == 66 && s.midi[0] == 64, "song parses");
    th_params p; th_defaults(&p);
    th_perf a = {0}, b = {0};
    CHECK(!th_song_render(&s, 0, &p, &a) && a.n > 1000 && a.amp[a.n - 1] == 0, "song renders and ends silent");
    th_perf_save("build/song_c.perf", &a);
    p.vib_depth = 80; p.glide_ms = 250;
    CHECK(!th_song_render(&s, 0, &p, &b) && b.n == a.n && memcmp(a.f0, b.f0, a.n * sizeof(float)), "expression changes the curve, not the length");
    th_perf_free(&a); th_perf_free(&b); th_song_free(&s);
    CHECK(!th_song_load("songs/07_shchedryk_arr.song", &s) && s.nparts == 4 && s.expressive
          && !strcmp(s.preset[1], "04_cello_ish"), "arrangement parses into 4 parts");
    FILE *dump = fopen("build/arr_c.f64", "wb");
    int same_len = 1, len0 = 0;
    th_defaults(&p);
    for (int k = 0; k < s.nparts && dump; k++) {
        th_perf q = {0};
        if (th_song_render(&s, k, &p, &q)) { same_len = 0; break; }
        if (!k) len0 = q.n;
        same_len &= q.n == len0;
        for (int i = 0; i < q.n; i++) { double row[2] = {q.f0[i], q.amp[i]}; fwrite(row, 8, 2, dump); }
        th_perf_free(&q);
    }
    if (dump) fclose(dump);
    CHECK(same_len && len0 > 5000, "all parts render to the same length");
    th_song_free(&s);
    FILE *f = fopen("build/bad.song", "w"); fputs("tempo 90\nH9 banana\n", f); fclose(f);
    CHECK(th_song_load("build/bad.song", &s) && s.n == 0, "garbage song rejected");
}

int main(void) {
    golden_dry(); breath_dump(); files(); convolution(); engine(); songs();
    return fails != 0;
}
