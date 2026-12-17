/* SDL2 front end for the theremin core. */
#include "../core/song.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { W = 1400, H = 912, CHUNK = 64, REC_MAX = TH_PERF_HZ * 600, FFTN = 4096, LIST_MAX = 128 };
#define F_LO 65.406 /* C2 */
#define F_HI 2093.0 /* C7 */

static const SDL_Rect pad = {20, 50, 860, 470}, spec = {20, 535, 860, 165};

/* ---- state shared with the audio callback (guarded by SDL_LockAudioDevice) ---- */
static struct {
    th_engine *eng;
    th_engine *back[TH_MAX_PARTS - 1]; th_perf back_perf[TH_MAX_PARTS - 1]; float back_gain[TH_MAX_PARTS - 1]; int n_back;
    double in_f0, in_vol;          /* live input targets */
    double f0, amp;                /* what is sounding */
    th_perf perf; int playing; double pos; /* pos in samples */
    float *orig; int orig_frames; int use_orig;
    int recording, rec_n, rec_acc; float rec_f0[REC_MAX], rec_amp[REC_MAX];
    float ring[FFTN]; int ring_pos; float peak;
    float master;
} au;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    float *out = (float *)stream;
    int frames = len / (2 * sizeof(float));
    for (int done = 0; done < frames; done += CHUNK) {
        int n = frames - done < CHUNK ? frames - done : CHUNK;
        double f0 = au.f0, amp;
        if (au.playing && au.perf.n > 1) {
            double total = (double)au.perf.n * (TH_SR / TH_PERF_HZ);
            au.pos += n;
            if (au.pos >= total) au.pos -= total;
            double x = au.pos * TH_PERF_HZ / TH_SR;
            int i = (int)x, j = i + 1 < au.perf.n ? i + 1 : i;
            double t = x - i;
            f0 = au.perf.f0[i] + t * (au.perf.f0[j] - au.perf.f0[i]);
            amp = au.perf.amp[i] + t * (au.perf.amp[j] - au.perf.amp[i]);
        } else {
            double target = au.in_vol * au.in_vol;
            if (au.amp < 1e-3 && target > 0) f0 = au.in_f0; /* new note: no glide from the old one */
            else f0 *= pow(au.in_f0 / f0, 1 - exp(-n / (0.025 * TH_SR)));
            amp = au.amp + (target - au.amp) * (1 - exp(-n / (0.045 * TH_SR)));
            if (amp < 1e-6) amp = 0;
        }
        float *o = out + 2 * done;
        th_process(au.eng, f0, amp, o, n);
        for (int b = 0; b < au.n_back; b++) { /* accompaniment parts of a .song */
            float tmp[2 * CHUNK];
            const th_perf *q = &au.back_perf[b];
            double bf = 440, ba = 0;
            if (au.playing) {
                double x = au.pos * TH_PERF_HZ / TH_SR;
                int i = (int)x < q->n ? (int)x : q->n - 1, j = i + 1 < q->n ? i + 1 : i;
                bf = q->f0[i] + (x - i) * (q->f0[j] - q->f0[i]);
                ba = q->amp[i] + (x - i) * (q->amp[j] - q->amp[i]);
            }
            th_process(au.back[b], bf, ba, tmp, n);
            for (int k = 0; k < 2 * n; k++) {
                float v = o[k] + au.back_gain[b] * tmp[k];
                o[k] = v > 1 ? 1 : v < -1 ? -1 : v;
            }
        }
        au.f0 = f0; au.amp = amp;
        if (au.playing && au.use_orig && au.orig) {
            int p = (int)au.pos - n;
            for (int k = 0; k < n; k++) {
                int q = p + k < 0 ? 0 : p + k >= au.orig_frames ? au.orig_frames - 1 : p + k;
                o[2*k] = au.orig[2*q] * au.master * 1.6f;
                o[2*k+1] = au.orig[2*q+1] * au.master * 1.6f;
            }
        }
        for (int k = 0; k < n; k++) {
            float v = (o[2*k] + o[2*k+1]) / 2;
            au.ring[au.ring_pos] = v; au.ring_pos = (au.ring_pos + 1) % FFTN;
            if (fabsf(v) > au.peak) au.peak = fabsf(v);
        }
        if (au.recording) {
            au.rec_acc += n;
            while (au.rec_acc >= TH_SR / TH_PERF_HZ && au.rec_n < REC_MAX) {
                au.rec_acc -= TH_SR / TH_PERF_HZ;
                au.rec_f0[au.rec_n] = f0; au.rec_amp[au.rec_n++] = amp;
            }
        }
    }
}

/* ---- UI state ---- */
static SDL_Renderer *ren;
static SDL_AudioDeviceID dev;
static TTF_Font *font, *small;
static th_params cur, loaded, slot[2];
static int slot_i;
static char presets[LIST_MAX][128], perfs[LIST_MAX][128];
static int n_presets, n_perfs, sel_preset = -1, sel_perf = -1;
static int scroll[2];
static int first_row(int col) {
    int n = col ? n_perfs : n_presets, max = n > 6 ? n - 6 : 0;
    if (scroll[col] > max) scroll[col] = max;
    if (scroll[col] < 0) scroll[col] = 0;
    return scroll[col];
}
static char status[256];

static th_song song;               /* loaded score, if the current performance is a .song */
static float song_expr[3];
static void render_song(void) {
    th_perf p, old;
    if (!song.n || th_song_render(&song, 0, &cur, &p)) return;
    song_expr[0] = cur.vib_rate; song_expr[1] = cur.vib_depth; song_expr[2] = cur.glide_ms;
    SDL_LockAudioDevice(dev);
    old = au.perf; au.perf = p; /* same length, so the play position stays valid */
    SDL_UnlockAudioDevice(dev);
    th_perf_free(&old);
}

static void apply(void) {
    if (song.n && (song_expr[0] != cur.vib_rate || song_expr[1] != cur.vib_depth || song_expr[2] != cur.glide_ms))
        render_song();
    SDL_LockAudioDevice(dev);
    th_apply(au.eng, &cur);
    au.master = cur.master;
    SDL_UnlockAudioDevice(dev);
}

static int cmp_name(const void *a, const void *b) { return strcmp(a, b); }
static int scan(const char *dir, const char *ext, char out[][128]) {
    static char all[256][128];
    int n = 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    for (struct dirent *e; n < 256 && (e = readdir(d));) {
        size_t l = strlen(e->d_name), x = strlen(ext);
        if (l > x && l + strlen(dir) + 2 < 128 && !strcmp(e->d_name + l - x, ext))
            snprintf(all[n++], 128, "%s/%.*s", dir, (int)(126 - strlen(dir)), e->d_name);
    }
    closedir(d);
    qsort(all, n, 128, cmp_name);
    int skip = n > LIST_MAX ? n - LIST_MAX : 0;
    for (int i = skip; i < n; i++) memcpy(out[i - skip], all[i], 128);
    return n - skip;
}
static void scan_perfs(void) { /* songs first, then recorded / extracted performances */
    static char more[LIST_MAX][128];
    n_perfs = scan("songs", ".song", perfs);
    int k = scan("perf", ".perf", more);
    for (int i = 0; i < k && n_perfs < LIST_MAX; i++) memcpy(perfs[n_perfs++], more[i], 128);
}
static int find(char list[][128], int n, const char *path) {
    for (int i = 0; i < n; i++) if (!strcmp(list[i], path)) return i;
    return -1;
}

static void load_preset(const char *path) {
    if (th_preset_load(path, &cur)) { snprintf(status, sizeof status, "讀不了 template：%s", path); return; }
    loaded = cur;
    sel_preset = find(presets, n_presets, path);
    apply();
    snprintf(status, sizeof status, "template：%s", path);
}

static void load_perf(const char *path) {
    th_perf p;
    th_song s = {0};
    const char *dot = strrchr(path, '.');
    int is_song = dot && !strcmp(dot, ".song");
    if (is_song ? th_song_load(path, &s) || th_song_render(&s, 0, &cur, &p) : th_perf_load(path, &p)) {
        th_song_free(&s); snprintf(status, sizeof status, "讀不了演奏檔：%s", path); return; }
    th_perf back[TH_MAX_PARTS - 1]; int n_back = 0;
    for (int k = 1; is_song && k < s.nparts; k++) {
        char pp[128]; th_params bp;
        snprintf(pp, sizeof pp, "presets/%s.preset", s.preset[k]);
        if (th_preset_load(pp, &bp) || th_song_render(&s, k, &bp, &back[n_back])) continue;
        SDL_LockAudioDevice(dev);
        au.n_back = 0;
        th_apply(au.back[n_back], &bp);
        au.back_gain[n_back] = s.gain[k];
        SDL_UnlockAudioDevice(dev);
        n_back++;
    }
    th_perf old_back[TH_MAX_PARTS - 1];
    SDL_LockAudioDevice(dev);
    memcpy(old_back, au.back_perf, sizeof old_back);
    memset(au.back_perf, 0, sizeof au.back_perf);
    memcpy(au.back_perf, back, n_back * sizeof *back);
    au.n_back = n_back;
    au.playing = 0;
    SDL_UnlockAudioDevice(dev);
    for (int b = 0; b < TH_MAX_PARTS - 1; b++) th_perf_free(&old_back[b]);
    th_song_free(&song);
    song = s;
    song_expr[0] = cur.vib_rate; song_expr[1] = cur.vib_depth; song_expr[2] = cur.glide_ms;
    float *orig = NULL; int frames = 0;
    char wav[512];
    snprintf(wav, sizeof wav, "%.*s.wav", (int)(strlen(path) > 5 ? strlen(path) - 5 : 0), path);
    SDL_AudioSpec spec_in; Uint8 *buf; Uint32 len;
    if (!is_song && SDL_LoadWAV(wav, &spec_in, &buf, &len)) {
        if (spec_in.format == AUDIO_S16LSB && spec_in.channels == 2 && spec_in.freq == TH_SR && len >= 4) {
            frames = len / 4;
            orig = malloc(frames * 2 * sizeof(float));
            if (orig) for (int i = 0; i < frames * 2; i++) orig[i] = ((Sint16 *)buf)[i] / 32768.f;
            else frames = 0;
        }
        SDL_FreeWAV(buf);
    }
    SDL_LockAudioDevice(dev);
    th_perf old = au.perf; float *old_orig = au.orig;
    au.perf = p; au.orig = orig; au.orig_frames = frames; au.pos = 0; au.use_orig = 0; au.playing = 1;
    SDL_UnlockAudioDevice(dev);
    th_perf_free(&old); free(old_orig);
    sel_perf = find(perfs, n_perfs, path);
    snprintf(status, sizeof status, "演奏：%s（%.1f 秒，loop）%s", path, p.n / (double)TH_PERF_HZ, orig ? "，有原音可對照" : "");
}

static void toggle_play(void) {
    SDL_LockAudioDevice(dev);
    if (au.perf.n > 1) au.playing = !au.playing;
    au.in_vol = 0;
    SDL_UnlockAudioDevice(dev);
}

static void toggle_record(void) {
    SDL_LockAudioDevice(dev);
    int was = au.recording;
    if (!was) { au.playing = 0; au.rec_n = au.rec_acc = 0; }
    au.recording = !was;
    SDL_UnlockAudioDevice(dev);
    if (!was) { snprintf(status, sizeof status, "錄製中：在左邊拉一句，再按一次結束"); return; }
    if (au.rec_n < 2) { snprintf(status, sizeof status, "沒錄到東西"); return; }
    char path[128]; time_t t = time(NULL);
    strftime(path, sizeof path, "perf/rec_%Y%m%d_%H%M%S.perf", localtime(&t));
    th_perf p = {au.rec_n, au.rec_f0, au.rec_amp};
    if (th_perf_save(path, &p)) { snprintf(status, sizeof status, "存不了：%s", path); return; }
    scan_perfs();
    load_perf(path);
}

static void save_preset(void) {
    char path[128]; time_t t = time(NULL);
    strftime(path, sizeof path, "presets/user_%Y%m%d_%H%M%S.preset", localtime(&t));
    if (th_preset_save(path, &cur)) { snprintf(status, sizeof status, "存不了：%s", path); return; }
    loaded = cur;
    n_presets = scan("presets", ".preset", presets);
    sel_preset = find(presets, n_presets, path);
    snprintf(status, sizeof status, "已存成 %s", path);
}

static void select_slot(int i) {
    slot[slot_i] = cur;
    slot_i = i;
    cur = slot[i];
    apply();
}

/* ---- widgets ---- */
typedef struct { float *v, lo, hi; int log, integer; const char *label, *unit; SDL_Rect r; int vertical, page; } slider;
typedef struct { float *v; SDL_Rect r; int page; } toggle;
typedef struct { const char *label; SDL_Rect r; int id; } button;
static slider sliders[64]; static int n_sliders;
static toggle toggles[8]; static int n_toggles;
static button buttons[8]; static int n_buttons;
enum { B_PLAY, B_ORIG, B_REC, B_A, B_B, B_SAVE };
static SDL_Rect formbox;
static int page; /* right panel: 0 = D-Lev-style modules, 1 = wuming polish */
static const SDL_Rect tabs[2] = {{900, 8, 236, 30}, {1144, 8, 236, 30}};
#define VISIBLE(p) ((p) < 0 || (p) == page)

static void add_slider(float *v, float lo, float hi, int lg, const char *label, const char *unit, int x, int y) {
    sliders[n_sliders++] = (slider){v, lo, hi, lg, 0, label, unit, {x, y, 480, 22}, 0, 0};
}

static void build_ui(void) {
    int x = 900, y = 46;
#define HEAD(field) toggles[n_toggles++] = (toggle){&cur.field, {x, y, 480, 22}, 0}; y += 25
#define S(f, lo, hi, lg, label, unit) add_slider(&cur.f, lo, hi, lg, label, unit, x, y); y += 24
    y += 0; /* first group needs no header: the tab names it */
    S(odd_db, -40, 18, 0, "奇次諧波", "dB");
    S(even_db, -40, 40, 0, "偶次諧波", "dB");
    S(tilt_db, -12, 6, 0, "亮度", "dB/階");
    S(vol_bright, -12, 12, 0, "音量→亮度", "");
    S(breath, 0, 1.5f, 0, "呼吸（越大聲越亮，D-Lev 的 vmod）", "");
    float *h[TH_NH] = {&cur.h2,&cur.h3,&cur.h4,&cur.h5,&cur.h6,&cur.h7,&cur.h8,&cur.h9,&cur.h10,&cur.h11,&cur.h12};
    static const char *hn[TH_NH] = {"2","3","4","5","6","7","8","9","10","11","12"};
    for (int i = 0; i < TH_NH; i++)
        sliders[n_sliders++] = (slider){h[i], -40, 40, 0, 0, hn[i], "dB", {x + i * 44, y + 4, 38, 72}, 1, 0};
    y += 98;
    HEAD(noise_on);
    S(noise_level, 0, 1, 0, "音量", "");
    S(noise_freq, 200, 8000, 1, "頻率", "Hz");
    y += 6;
    HEAD(form_on);
    formbox = (SDL_Rect){x, y, 480, 82}; y += 86;
    S(form_q, 1, 30, 1, "共鳴尖銳度", "");
    y += 6;
    HEAD(lp_on);
    S(lp_hz, 100, 16000, 1, "截止", "Hz");
    S(lp_q, 0.5f, 12, 1, "Q", "");
    y += 6;
    HEAD(echo_on);
    S(echo_time, 0.05f, 1.5f, 0, "時間", "s");
    S(echo_fb, 0, 0.9f, 0, "回授", "");
    S(echo_mix, 0, 1, 0, "音量", "");
    S(echo_tone, 500, 12000, 1, "亮度", "Hz");
    y += 6;
    HEAD(rev_on);
    S(rev_time, 0.1f, 4, 1, "長度", "s");
    S(rev_wet, 0, 1, 0, "濕度", "");
    y += 26; /* "樂器" header */
    S(wave, 0, 1, 0, "諧波基底 量測→鋸齒", "");
    S(vib_rate, 0, 10, 0, "vibrato 速度（歌）", "Hz");
    S(vib_depth, 0, 100, 0, "vibrato 深度（歌）", "cents");
    S(glide_ms, 5, 400, 1, "滑音時間（歌）", "ms");
    int first = n_sliders;
    y = 56;
    toggles[n_toggles++] = (toggle){&cur.polish_on, {x, y, 480, 22}, 1}; y += 40;
    S(center, 0, 1, 0, "置中（主音扎實，殘響變輕）", "");
    y += 8;
    S(tail_wet, 0, 0.3f, 0, "長尾巴", "");
    S(tail_time, 0.5f, 4, 0, "尾巴長度", "s");
    for (int i = first; i < n_sliders; i++) sliders[i].page = 1;
    add_slider(&cur.master, 0, 1, 0, "總音量", "", 20, 862);
    sliders[n_sliders - 1].r.w = 420; sliders[n_sliders - 1].page = -1;
    add_slider(&cur.octave, -3, 3, 0, "八度", "", 460, 862);
    sliders[n_sliders - 1].r.w = 420; sliders[n_sliders - 1].integer = 1; sliders[n_sliders - 1].page = -1;
    static const char *bl[] = {"播放/停止  Space", "原音對照  O", "錄製  R", "A", "B", "存成 template  S"};
    int bx = 20, bw[] = {170, 140, 100, 50, 50, 190};
    for (int i = 0; i < 6; i++) { buttons[n_buttons++] = (button){bl[i], {bx, 10, bw[i], 30}, i}; bx += bw[i] + 32; }
#undef HEAD
#undef S
}

static float to_unit(const slider *s, float v) {
    return s->log ? logf(v / s->lo) / logf(s->hi / s->lo) : (v - s->lo) / (s->hi - s->lo);
}
static float from_unit(const slider *s, float u) {
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    float v = s->log ? s->lo * powf(s->hi / s->lo, u) : s->lo + u * (s->hi - s->lo);
    return s->integer ? roundf(v) : v;
}

static float *form_hz(int i) { float *p[] = {&cur.f1_hz,&cur.f2_hz,&cur.f3_hz,&cur.f4_hz,&cur.f5_hz,&cur.f6_hz,&cur.f7_hz,&cur.f8_hz}; return p[i]; }
static float *form_amt(int i) { float *p[] = {&cur.f1_amt,&cur.f2_amt,&cur.f3_amt,&cur.f4_amt,&cur.f5_amt,&cur.f6_amt,&cur.f7_amt,&cur.f8_amt}; return p[i]; }
static SDL_Point form_pt(int i) {
    return (SDL_Point){formbox.x + logf(*form_hz(i) / 80) / logf(6000 / 80.f) * formbox.w,
                       formbox.y + formbox.h - *form_amt(i) / 4 * formbox.h};
}

/* ---- drawing ---- */
static void text(TTF_Font *f, int x, int y, Uint8 r, Uint8 g, Uint8 b, const char *s) {
    if (!*s) return;
    SDL_Surface *su = TTF_RenderUTF8_Blended(f, s, (SDL_Color){r, g, b, 255});
    if (!su) return;
    SDL_Texture *t = SDL_CreateTextureFromSurface(ren, su);
    SDL_Rect d = {x, y, su->w, su->h};
    SDL_RenderCopy(ren, t, NULL, &d);
    SDL_DestroyTexture(t); SDL_FreeSurface(su);
}
static void fill(SDL_Rect q, Uint8 r, Uint8 g, Uint8 b) {
    SDL_SetRenderDrawColor(ren, r, g, b, 255); SDL_RenderFillRect(ren, &q);
}

static void draw_spectrum(void) {
    static float re[FFTN], im[FFTN];
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < FFTN; i++) {
        re[i] = au.ring[(au.ring_pos + i) % FFTN] * (0.5f - 0.5f * cosf(2 * (float)M_PI * i / FFTN));
        im[i] = 0;
    }
    SDL_UnlockAudioDevice(dev);
    for (int i = 1, j = 0; i < FFTN; i++) {
        int bit = FFTN >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; }
    }
    for (int len = 2; len <= FFTN; len <<= 1) {
        float a = -2 * (float)M_PI / len, wr = cosf(a), wi = sinf(a);
        for (int i = 0; i < FFTN; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int p = i + k, q = p + len / 2;
                float vr = re[q] * cr - im[q] * ci, vi = re[q] * ci + im[q] * cr;
                re[q] = re[p] - vr; im[q] = im[p] - vi; re[p] += vr; im[p] += vi;
                float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
    fill(spec, 18, 20, 26);
    int bins = 6000 * FFTN / TH_SR;
    SDL_SetRenderDrawColor(ren, 90, 190, 170, 255);
    int px = spec.x, py = spec.y + spec.h - 1;
    for (int i = 1; i < bins; i++) {
        float db = 20 * log10f(hypotf(re[i], im[i]) * 4 / FFTN + 1e-9f);
        float u = (db + 100) / 100; u = u < 0 ? 0 : u > 1 ? 1 : u;
        int x = spec.x + i * spec.w / bins, y = spec.y + spec.h - 1 - u * (spec.h - 2);
        SDL_RenderDrawLine(ren, px, py, x, y);
        px = x; py = y;
    }
    for (int k = 1; k < 6; k++) {
        char l[16]; snprintf(l, sizeof l, "%dk", k);
        text(small, spec.x + k * spec.w / 6 - 8, spec.y + 2, 90, 96, 110, l);
    }
}

static void draw(void) {
    SDL_SetRenderDrawColor(ren, 28, 31, 39, 255);
    SDL_RenderClear(ren);
    SDL_LockAudioDevice(dev);
    double f0 = au.f0, amp = au.amp;
    int playing = au.playing, orig = au.use_orig, has_orig = au.orig != NULL, rec = au.recording;
    double pos = au.pos / TH_SR, dur = au.perf.n / (double)TH_PERF_HZ;
    SDL_UnlockAudioDevice(dev);

    fill(pad, 18, 20, 26);
    double span = log(F_HI / F_LO);
    for (int m = 36; m <= 96; m++) {
        int x = pad.x + log(440 * pow(2, (m - 69) / 12.0) / F_LO) / span * pad.w;
        int c = m % 12 == 0, black = (0x54A >> (m % 12)) & 1;
        Uint8 v = c ? 70 : black ? 27 : 38;
        SDL_SetRenderDrawColor(ren, v, v + 3, v + 10, 255);
        SDL_RenderDrawLine(ren, x, pad.y, x, pad.y + pad.h - 1);
        if (c) { char l[8]; snprintf(l, sizeof l, "C%d", m / 12 - 1); text(small, x + 3, pad.y + pad.h - 20, 120, 128, 145, l); }
    }
    text(small, pad.x + 6, pad.y + 4, 120, 128, 145, "按住拖拉：左右 = 音高，上下 = 音量");
    if (amp > 1e-3 && f0 > 0) {
        double u = log(f0 / F_LO) / span; u = u < 0 ? 0 : u > 1 ? 1 : u;
        int x = pad.x + u * (pad.w - 14), y = pad.y + (1 - sqrt(amp > 1 ? 1 : amp)) * (pad.h - 14);
        fill((SDL_Rect){x, y, 14, 14}, 255, 176, 84);
        static const char *nn[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        double midi = 69 + 12 * log2(f0 / 440); int k = lround(midi);
        char l[96]; snprintf(l, sizeof l, "%7.1f Hz   %s%d %+3.0f cents", f0, nn[(k % 12 + 12) % 12], k / 12 - 1, (midi - k) * 100);
        text(font, pad.x + pad.w - 290, pad.y + 6, 255, 176, 84, l);
    }
    if (playing && dur > 0) {
        fill((SDL_Rect){pad.x, pad.y + pad.h - 3, pad.w * pos / dur, 3}, orig ? 120 : 255, 176, orig ? 255 : 84);
        char l[96]; snprintf(l, sizeof l, "%s  %6.1f / %.1f s", orig ? "原音" : "合成", pos, dur);
        text(font, pad.x + 8, pad.y + 26, orig ? 120 : 190, 190, orig ? 255 : 190, l);
    }
    draw_spectrum();

    for (int i = 0; i < n_buttons; i++) {
        button *b = &buttons[i];
        int on = (b->id == B_PLAY && playing) || (b->id == B_ORIG && orig) || (b->id == B_REC && rec)
              || (b->id == B_A && slot_i == 0) || (b->id == B_B && slot_i == 1);
        if (b->id == B_REC && rec) fill(b->r, 190, 60, 60);
        else if (on) fill(b->r, 70, 110, 105);
        else fill(b->r, 48, 53, 66);
        Uint8 v = b->id == B_ORIG && !has_orig ? 105 : 225;
        text(small, b->r.x + 12, b->r.y + 6, v, v, v, b->label);
    }

    text(font, 20, 710, 150, 158, 175, "template（音色）");
    text(font, 460, 710, 150, 158, 175, "歌 / 演奏（也可以把 .song .perf 拖進視窗）");
    for (int col = 0; col < 2; col++) {
        int n = col ? n_perfs : n_presets;
        for (int i = 0; i < n && i < 6; i++) {
            int idx = first_row(col) + i;
            SDL_Rect r = {col ? 460 : 20, 736 + i * 20, 420, 19};
            int sel = idx == (col ? sel_perf : sel_preset);
            if (sel) fill(r, 70, 110, 105);
            const char *p = strchr(col ? perfs[idx] : presets[idx], '/');
            text(small, r.x + 8, r.y, 215, 220, 228, p ? p + 1 : "");
        }
    }

    static const char *tab_name[2] = {"音色（D-Lev 架構）", "wuming 效果器"};
    for (int i = 0; i < 2; i++) {
        if (i == page) fill(tabs[i], 70, 110, 105); else fill(tabs[i], 48, 53, 66);
        text(font, tabs[i].x + 14, tabs[i].y + 4, 225, 225, 225, tab_name[i]);
    }
    for (int i = 0; i < n_sliders; i++)
        if (sliders[i].v == &cur.wave && !page) text(font, 900, sliders[i].r.y - 24, 150, 158, 175, "樂器");
    static const char *tn[] = {"Noise", "Formant 共鳴峰（拖點：左右 = 頻率，上下 = 強度）", "Low-pass 濾波", "Echo", "殘響", "整組開 / 關"};
    for (int i = 0; i < n_toggles; i++) {
        if (!VISIBLE(toggles[i].page)) continue;
        int on = *toggles[i].v > .5f;
        SDL_Rect r = toggles[i].r;
        fill((SDL_Rect){r.x, r.y + 3, 30, 16}, on ? 70 : 48, on ? 150 : 53, on ? 135 : 66);
        fill((SDL_Rect){r.x + (on ? 16 : 2), r.y + 5, 12, 12}, 225, 225, 225);
        text(font, r.x + 40, r.y - 1, on ? 225 : 150, on ? 225 : 158, on ? 225 : 175, tn[i]);
    }
    if (!page) fill(formbox, 18, 20, 26);
    for (int i = 0; !page && i < TH_NF; i++) {
        SDL_Point p = form_pt(i);
        SDL_SetRenderDrawColor(ren, 70, 110, 105, 255);
        SDL_RenderDrawLine(ren, p.x, p.y, p.x, formbox.y + formbox.h);
        fill((SDL_Rect){p.x - 6, p.y - 6, 12, 12}, 90, 190, 170);
    }
    for (int i = 0; i < n_sliders; i++) {
        slider *s = &sliders[i];
        if (!VISIBLE(s->page)) continue;
        float u = to_unit(s, *s->v);
        fill(s->r, 40, 44, 55);
        char l[96];
        if (s->vertical) {
            int y = s->r.y + (1 - u) * s->r.h;
            int mid = s->r.y + s->r.h / 2;
            fill((SDL_Rect){s->r.x, y < mid ? y : mid, s->r.w, abs(y - mid) + 2}, 70, 110, 105);
            text(small, s->r.x + 12, s->r.y + s->r.h + 1, 150, 158, 175, s->label);
        } else {
            fill((SDL_Rect){s->r.x, s->r.y, u * s->r.w, s->r.h}, 56, 88, 86);
            snprintf(l, sizeof l, fabsf(*s->v) >= 1000 ? "%s   %.0f %s" : "%s   %.3g %s", s->label, *s->v, s->unit);
            text(small, s->r.x + 8, s->r.y + 1, 215, 220, 228, l);
        }
    }
    text(small, 460, 887 - 2, 110, 118, 135, status);
    text(small, 20, 885, 110, 118, 135, "右鍵參數 = 回到 template 的值");
}

/* ---- input ---- */
enum { DRAG_NONE, DRAG_PAD, DRAG_SLIDER, DRAG_FORM };
static int drag, drag_i, quit;

static void pad_input(int x, int y) {
    double u = (x - pad.x) / (double)pad.w, v = 1 - (y - pad.y) / (double)pad.h;
    u = u < 0 ? 0 : u > 1 ? 1 : u; v = v < 0 ? 0 : v > 1 ? 1 : v;
    SDL_LockAudioDevice(dev);
    au.in_f0 = F_LO * pow(F_HI / F_LO, u); au.in_vol = v;
    SDL_UnlockAudioDevice(dev);
}

static int slow_param(const float *v) { return v == &cur.rev_time || v == &cur.center || v == &cur.tail_time; }

static void drag_to(int x, int y) {
    if (drag == DRAG_PAD) pad_input(x, y);
    else if (drag == DRAG_SLIDER) {
        slider *s = &sliders[drag_i];
        *s->v = from_unit(s, s->vertical ? 1 - (y - s->r.y) / (float)s->r.h : (x - s->r.x) / (float)s->r.w);
        if (!slow_param(s->v)) apply(); /* IR rebuild is slow: done on release */
    } else if (drag == DRAG_FORM) {
        float u = (x - formbox.x) / (float)formbox.w, v = 1 - (y - formbox.y) / (float)formbox.h;
        u = u < 0 ? 0 : u > 1 ? 1 : u; v = v < 0 ? 0 : v > 1 ? 1 : v;
        *form_hz(drag_i) = 80 * powf(6000 / 80.f, u); *form_amt(drag_i) = v * 4;
        apply();
    }
}

static void press(int id) {
    switch (id) {
    case B_PLAY: toggle_play(); break;
    case B_ORIG:
        SDL_LockAudioDevice(dev);
        if (au.orig) au.use_orig = !au.use_orig;
        SDL_UnlockAudioDevice(dev);
        break;
    case B_REC: toggle_record(); break;
    case B_A: select_slot(0); break;
    case B_B: select_slot(1); break;
    case B_SAVE: save_preset(); break;
    }
}

static void handle(const SDL_Event *e) {
    SDL_Point m;
    switch (e->type) {
    case SDL_QUIT: quit = 1; break;
    case SDL_DROPFILE: {
        const char *f = e->drop.file, *dot = strrchr(f, '.');
        if (dot && !strcmp(dot, ".preset")) load_preset(f);
        else load_perf(f);
        SDL_free(e->drop.file);
        break;
    }
    case SDL_KEYDOWN:
        if (e->key.repeat) break;
        switch (e->key.keysym.sym) {
        case SDLK_SPACE: press(B_PLAY); break;
        case SDLK_o: press(B_ORIG); break;
        case SDLK_r: press(B_REC); break;
        case SDLK_s: press(B_SAVE); break;
        case SDLK_TAB: select_slot(!slot_i); break;
        case SDLK_ESCAPE: quit = 1; break;
        }
        break;
    case SDL_MOUSEBUTTONDOWN:
        m = (SDL_Point){e->button.x, e->button.y};
        if (e->button.button == SDL_BUTTON_RIGHT) {
            for (int i = 0; i < n_sliders; i++)
                if (VISIBLE(sliders[i].page) && SDL_PointInRect(&m, &sliders[i].r)) {
                    *sliders[i].v = *(float *)((char *)&loaded + ((char *)sliders[i].v - (char *)&cur));
                    apply();
                }
            break;
        }
        if (e->button.button != SDL_BUTTON_LEFT) break;
        for (int i = 0; i < 2; i++) if (SDL_PointInRect(&m, &tabs[i])) { page = i; return; }
        if (SDL_PointInRect(&m, &pad)) {
            SDL_LockAudioDevice(dev); au.playing = 0; SDL_UnlockAudioDevice(dev);
            drag = DRAG_PAD;
        }
        for (int i = 0; i < n_buttons; i++) if (SDL_PointInRect(&m, &buttons[i].r)) press(buttons[i].id);
        for (int i = 0; i < n_toggles; i++)
            if (VISIBLE(toggles[i].page) && SDL_PointInRect(&m, &toggles[i].r)) { *toggles[i].v = *toggles[i].v > .5f ? 0 : 1; apply(); }
        for (int i = 0; i < n_sliders; i++)
            if (VISIBLE(sliders[i].page) && SDL_PointInRect(&m, &sliders[i].r)) { drag = DRAG_SLIDER; drag_i = i; }
        if (!page && SDL_PointInRect(&m, &formbox)) {
            long best = 1L << 60;
            for (int i = 0; i < TH_NF; i++) {
                SDL_Point p = form_pt(i);
                long d = (long)(p.x - m.x) * (p.x - m.x) + (long)(p.y - m.y) * (p.y - m.y);
                if (d < best) { best = d; drag_i = i; }
            }
            drag = DRAG_FORM;
        }
        for (int col = 0; col < 2; col++) {
            int n = col ? n_perfs : n_presets;
            for (int i = 0; i < n && i < 6; i++) {
                SDL_Rect r = {col ? 460 : 20, 736 + i * 20, 420, 19};
                int idx = first_row(col) + i;
                if (SDL_PointInRect(&m, &r)) { if (col) load_perf(perfs[idx]); else load_preset(presets[idx]); }
            }
        }
        if (drag) drag_to(m.x, m.y);
        break;
    case SDL_MOUSEWHEEL: {
        int x, y; float lx, ly;
        SDL_GetMouseState(&x, &y);
        SDL_RenderWindowToLogical(ren, x, y, &lx, &ly);
        if (ly > 705 && lx < 890) scroll[lx > 450] -= e->wheel.y;
        break;
    }
    case SDL_MOUSEMOTION:
        if (drag) drag_to(e->motion.x, e->motion.y);
        break;
    case SDL_MOUSEBUTTONUP:
        if (e->button.button != SDL_BUTTON_LEFT) break;
        if (drag == DRAG_PAD) { SDL_LockAudioDevice(dev); au.in_vol = 0; SDL_UnlockAudioDevice(dev); }
        if (drag == DRAG_SLIDER && slow_param(sliders[drag_i].v)) apply();
        drag = DRAG_NONE;
        break;
    }
}

/* ---- self test: drive the real event handler with synthetic input ---- */
static int fails;
static void frames_for(int ms) {
    for (Uint32 t0 = SDL_GetTicks(); SDL_GetTicks() - t0 < (Uint32)ms;) {
        SDL_Event e; while (SDL_PollEvent(&e)) handle(&e);
        draw(); SDL_RenderPresent(ren); SDL_Delay(16);
    }
}
static void mouse(Uint32 type, int x, int y) {
    SDL_Event e = {0}; e.type = type;
    if (type == SDL_MOUSEMOTION) { e.motion.x = x; e.motion.y = y; }
    else { e.button.button = SDL_BUTTON_LEFT; e.button.x = x; e.button.y = y; }
    handle(&e);
}
static void expect(int ok, const char *what) { printf("%s %s\n", ok ? "  ok  " : " FAIL ", what); fails += !ok; }
static float peak_over(int ms) {
    SDL_LockAudioDevice(dev); au.peak = 0; SDL_UnlockAudioDevice(dev);
    frames_for(ms);
    SDL_LockAudioDevice(dev); float p = au.peak; SDL_UnlockAudioDevice(dev);
    return p;
}
static int selftest(const char *shot) {
    frames_for(300);
    expect(peak_over(300) < 1e-4, "silent at rest");
    mouse(SDL_MOUSEBUTTONDOWN, pad.x + 450, pad.y + 100);
    frames_for(500);
    expect(peak_over(400) > 0.02, "pressing the pad makes sound");
    mouse(SDL_MOUSEMOTION, pad.x + 600, pad.y + 100);
    frames_for(700);
    double want = F_LO * pow(F_HI / F_LO, 600.0 / pad.w);
    expect(fabs(au.f0 / want - 1) < 0.02, "dragging moves the pitch");
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    frames_for(2500);
    expect(peak_over(300) < 2e-3, "releasing fades to silence");

    slider *wet = NULL, *rt = NULL;
    for (int i = 0; i < n_sliders; i++) {
        if (sliders[i].v == &cur.rev_wet) wet = &sliders[i];
        if (sliders[i].v == &cur.rev_time) rt = &sliders[i];
    }
    mouse(SDL_MOUSEBUTTONDOWN, wet->r.x + wet->r.w / 4, wet->r.y + 5);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    expect(fabsf(cur.rev_wet - 0.25f) < 0.02f, "slider sets reverb wet");
    mouse(SDL_MOUSEBUTTONDOWN, rt->r.x + rt->r.w - 2, rt->r.y + 5);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    expect(cur.rev_time > 3.8f, "slider sets reverb length (IR rebuild on release)");
    float before = cur.echo_on;
    for (int i = 0; i < n_toggles; i++)
        if (toggles[i].v == &cur.echo_on) mouse(SDL_MOUSEBUTTONDOWN, toggles[i].r.x + 10, toggles[i].r.y + 10);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    expect(cur.echo_on != before, "module switch toggles echo");

    float a_wet = cur.rev_wet;
    select_slot(1); cur.rev_wet = 0.9f; apply(); select_slot(0);
    expect(cur.rev_wet == a_wet, "A/B keeps two independent settings");

    load_preset("presets/01_eyck_dlev.preset");
    expect(fabsf(cur.rev_time - 0.45f) < 1e-6f && cur.echo_on == 0, "template loads");
    th_params keep = cur;
    load_preset("Makefile");
    expect(!memcmp(&keep, &cur, sizeof cur), "a bad template leaves settings untouched");

    load_perf("perf/carol_of_the_bells.perf");
    frames_for(500);
    expect(peak_over(1500) > 0.02, "performance playback makes sound");
    expect(au.orig != NULL, "original audio found for A/B");
    press(B_ORIG);
    expect(peak_over(600) > 0.01 && au.use_orig, "original-audio A/B plays");
    press(B_ORIG);
    load_preset("presets/04_cello_ish.preset");
    frames_for(500);
    expect(au.playing, "switching template keeps the performance running");
    load_preset("presets/01_eyck_dlev.preset");
    mouse(SDL_MOUSEBUTTONDOWN, tabs[1].x + 20, tabs[1].y + 10);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    float was_on = cur.polish_on;
    for (int i = 0; i < n_toggles; i++)
        if (toggles[i].v == &cur.polish_on) mouse(SDL_MOUSEBUTTONDOWN, toggles[i].r.x + 10, toggles[i].r.y + 10);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    expect(page == 1 && was_on == 1 && cur.polish_on == 0, "polish group has its own tab and master switch");
    mouse(SDL_MOUSEBUTTONDOWN, tabs[0].x + 20, tabs[0].y + 10);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    load_preset("presets/07_clarinet.preset");
    load_perf("songs/02_swan.song");
    frames_for(500);
    expect(song.n > 100 && peak_over(1500) > 0.02, "a .song plays");
    int len_before = au.perf.n; double sum_before = 0, sum_after = 0;
    for (int i = 0; i < 2000; i++) sum_before += au.perf.f0[i];
    double pos_before = au.pos;
    load_preset("presets/08_musical_saw.preset");
    for (int i = 0; i < 2000; i++) sum_after += au.perf.f0[i];
    expect(au.perf.n == len_before && fabs(sum_after - sum_before) > 1 && au.pos >= pos_before,
           "switching instrument re-phrases the song without restarting it");
    load_perf("songs/07_shchedryk_arr.song");
    frames_for(500);
    expect(au.n_back == 3 && au.playing, "an arrangement loads its three accompaniment parts");
    load_perf("songs/04_going_home.song");
    expect(au.n_back == 0, "a solo song drops the accompaniment");
    press(B_REC);
    mouse(SDL_MOUSEBUTTONDOWN, pad.x + 300, pad.y + 150);
    frames_for(1200);
    mouse(SDL_MOUSEBUTTONUP, 0, 0);
    frames_for(400);
    press(B_REC);
    expect(sel_perf >= 0 && strstr(perfs[sel_perf], "/rec_") && au.perf.n > 80 && au.playing, "R records a drag, saves it and loops it");
    if (sel_perf >= 0 && strstr(perfs[sel_perf], "/rec_")) remove(perfs[sel_perf]);
    scan_perfs();
    cur.rev_wet = 0.61f;
    press(B_SAVE);
    th_params saved = {0};
    expect(sel_preset >= 0 && !th_preset_load(presets[sel_preset], &saved) && fabsf(saved.rev_wet - 0.61f) < 1e-5f, "S saves the current settings as a template");
    if (sel_preset >= 0 && strstr(presets[sel_preset], "/user_")) remove(presets[sel_preset]);
    n_presets = scan("presets", ".preset", presets);
    load_preset("presets/01_eyck_dlev.preset");
    load_perf("perf/carol_of_the_bells.perf");
    SDL_LockAudioDevice(dev); au.pos = 66.0 * TH_SR; SDL_UnlockAudioDevice(dev);
    frames_for(1500);
    if (shot) {
        draw();
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
        SDL_SaveBMP(s, shot); SDL_FreeSurface(s);
    }
    return fails != 0;
}

int main(int argc, char **argv) {
    const char *test = argc > 2 && !strcmp(argv[1], "--selftest") ? argv[2] : NULL;
    static char shot[1024];
    if (test) {
        if (test[0] == '/') snprintf(shot, sizeof shot, "%s", test);
        else { char cwd[512]; if (!getcwd(cwd, sizeof cwd)) return 1; snprintf(shot, sizeof shot, "%s/%s", cwd, test); }
    }
    char *base = SDL_GetBasePath(); /* .../build/ -> project root, so presets/ and perf/ resolve */
    if (base) {
        if (chdir(base) || chdir("..")) fprintf(stderr, "warning: cannot enter project dir\n");
        SDL_free(base);
    }
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_APP_NAME, "wuming");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) || TTF_Init()) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    const char *fp = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
    font = TTF_OpenFontIndex(fp, 15, 3);
    small = TTF_OpenFontIndex(fp, 13, 3);
    if (!font || !small) { fprintf(stderr, "cannot open font %s\n", fp); return 1; }
    SDL_Window *win = SDL_CreateWindow("wuming 嗚鳴", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_RESIZABLE);
    ren = win ? SDL_CreateRenderer(win, -1, test ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(ren, W, H);

    au.eng = th_new();
    if (!au.eng) return 1;
    for (int b = 0; b < TH_MAX_PARTS - 1; b++) if (!(au.back[b] = th_new())) return 1;
    au.in_f0 = au.f0 = 440;
    SDL_AudioSpec want = {.freq = TH_SR, .format = AUDIO_F32SYS, .channels = 2, .samples = 256, .callback = audio_cb};
    dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (!dev) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return 1; }

    th_defaults(&cur); loaded = slot[0] = slot[1] = cur;
    n_presets = scan("presets", ".preset", presets);
    scan_perfs();
    build_ui();
    load_preset("presets/01_eyck_dlev.preset");
    slot[1] = cur;
    SDL_PauseAudioDevice(dev, 0);

    int rc = 0;
    if (test) rc = selftest(shot);
    else while (!quit) {
        SDL_Event e; while (SDL_PollEvent(&e)) handle(&e);
        draw(); SDL_RenderPresent(ren);
        SDL_Delay(4);
    }
    SDL_CloseAudioDevice(dev);
    th_free(au.eng);
    TTF_Quit(); SDL_Quit();
    return rc;
}
