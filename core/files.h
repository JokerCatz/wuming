/* template (.preset) and performance (.perf) files */
#ifndef TH_FILES_H
#define TH_FILES_H
#include "theremin.h"

/* All return 0 on success. On failure the destination is left untouched. */
int th_preset_load(const char *path, th_params *p);
int th_preset_save(const char *path, const th_params *p);

typedef struct {
    int n;          /* frames at TH_PERF_HZ */
    float *f0, *amp;
} th_perf;
#define TH_PERF_HZ 100
int  th_perf_load(const char *path, th_perf *out);
int  th_perf_save(const char *path, const th_perf *p);
void th_perf_free(th_perf *p);
#endif
