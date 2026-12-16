# Theremin Synth Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 可即時演奏、可調參數的 theremin 合成器（C 核心 + SDL2）。
**Architecture:** `core/` 為無 SDL 的 C11 引擎；`tools/` 與 `app/` 都只是它的呼叫者。
**Tech Stack:** C11, make, SDL2 2.32, SDL2_ttf, Python venv (numpy/scipy，只給 extract 與 golden)。
**Spec:** `docs/superpowers/specs/2026-12-17-theremin-synth-design.md`

## Global Constraints
- 48 kHz，float，單聲道 osc、立體聲效果輸出。
- `core/` 不 include SDL。audio callback 內不配置記憶體。
- 預設 template `eyck_dlev`：諧波表 = 試聽量測值（320/395/495 Hz 三組 × H2..H12），RT 0.45 s，wet 0.38，echo off。
- 不 commit（使用者未要求）。

## Review Focus
- 音量 0 / 極高音 / 極低音：無 NaN、無 aliasing 諧波（>16 kHz 淡出）。
- 播放中切換 template 或改 reverb 長度：不 crash（IR 重建需鎖 audio device）。
- 損壞或空的 `.perf` / `.preset`：回錯誤，保留目前狀態。
- 放開滑鼠：平滑收音，無 click。
- 未知或超界的 preset key/value：忽略或 clamp。

### Task 1: 振盪器 + golden test
**Files:** `core/theremin.h`, `core/theremin.c`, `tests/test_core.c`, `tests/golden.py`, `Makefile`
**Produces:** `th_params`, `void th_defaults(th_params*)`, `float th_osc_sample(const th_params*, double *phase, double f0, float amp)`
- [ ] golden.py 以試聽版公式產生逐 sample `(F, amp, y)` float64
- [ ] test `golden_dry`: `max|c - py| < 1e-3`；先看它 fail，再實作到 pass

### Task 2: template 與 performance 檔
**Files:** `core/files.h`, `core/files.c`, `presets/*.preset`
**Produces:** `int th_preset_load/save(const char*, th_params*)`, `int th_perf_load/save(const char*, th_perf*)`（0 = ok）
- [ ] tests: roundtrip 相等；垃圾檔回非 0 且目標未被改動；超界值被 clamp

### Task 3: 完整引擎與效果
**Files:** `core/theremin.c`, `core/reverb.c`, `tools/render.c`
**Produces:** `th_engine *th_new(void)`, `int th_apply(th_engine*, const th_params*)`, `void th_process(th_engine*, double f0, float amp, float *stereo_out, int frames)`
- [ ] tests: 分段卷積 == 直接卷積（< 1e-4）；極端參數輸出全 finite；amp→0 後輸出在 RT+echo 時間後 < -60 dB
- [ ] `tools/render in.perf in.preset out.wav`

### Task 4: 從錄音抽 performance
**Files:** `tools/extract.py`, `perf/carol_of_the_bells.perf`, `perf/carol_of_the_bells.wav`
- [ ] 把 spike 的 Viterbi 追蹤 + 短窗 refine 整理成 `extract.py in.mp4 out_prefix`
- [ ] 驗證：對參考影片跑出 ~110 s，67–69 s 的中位 f0 在 500–540 Hz

### Task 5: SDL2 app
**Files:** `app/main.c`
- [ ] XY pad、參數 slider、模組開關、template 列、A/B、錄製/loop、drop `.perf`、原音對照、f0 + 頻譜
- [ ] `--screenshot out.bmp` 於 dummy video/audio driver 跑完數百 frame 後存圖並 exit 0；看截圖確認版面
- [ ] `README.md`：build、操作、加新歌的方法
