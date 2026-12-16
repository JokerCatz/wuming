#include "files.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int th_preset_load(const char *path, th_params *p) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    th_params t; th_defaults(&t);
    char line[256], key[64]; float v; int known = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || sscanf(line, " %63[a-z0-9_] = %f", key, &v) != 2) continue;
#define X(n, lo, hi, d) if (!strcmp(key, #n) && isfinite(v)) { t.n = v; known++; continue; }
        TH_PARAMS(X)
#undef X
    }
    fclose(f);
    if (!known) return -2;
    th_clamp(&t);
    *p = t;
    return 0;
}

int th_preset_save(const char *path, const th_params *p) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fputs("# theremin template\n", f);
#define X(n, lo, hi, d) fprintf(f, "%-11s = %.6g\n", #n, p->n);
    TH_PARAMS(X)
#undef X
    return fclose(f) ? -1 : 0;
}

int th_perf_load(const char *path, th_perf *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    int ver, hz;
    if (fscanf(f, "theremin-perf %d %d", &ver, &hz) != 2 || ver != 1 || hz != TH_PERF_HZ) {
        fclose(f); return -2;
    }
    th_perf t = {0, NULL, NULL}; int cap = 0, r; float a, b;
    while ((r = fscanf(f, "%f %f", &a, &b)) == 2) {
        if (!isfinite(a) || !isfinite(b) || a < 0 || a > 20000 || b < 0 || b > 4) { r = 0; break; }
        if (t.n == cap) {
            cap = cap ? cap * 2 : 4096;
            float *x = realloc(t.f0, cap * sizeof *x); if (!x) { r = 0; break; } t.f0 = x;
            x = realloc(t.amp, cap * sizeof *x); if (!x) { r = 0; break; } t.amp = x;
        }
        t.f0[t.n] = a; t.amp[t.n++] = b;
    }
    fclose(f);
    if (r != EOF || t.n < 2) { th_perf_free(&t); return -3; }
    *out = t;
    return 0;
}

int th_perf_save(const char *path, const th_perf *p) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "theremin-perf 1 %d\n", TH_PERF_HZ);
    for (int i = 0; i < p->n; i++) fprintf(f, "%.3f %.5f\n", p->f0[i], p->amp[i]);
    return fclose(f) ? -1 : 0;
}

void th_perf_free(th_perf *p) {
    free(p->f0); free(p->amp);
    p->f0 = p->amp = NULL; p->n = 0;
}
