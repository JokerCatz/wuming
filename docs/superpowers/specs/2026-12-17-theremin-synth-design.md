# Theremin 合成器：設計（短版）

## 目的
仿出 Carolina Eyck 在 `docs/research/eyck_carol_of_the_bells.mp4` 中 D-Lev 的音色，做成
輸入兩軸（音高 / 音量）+ 設定值、輸出 PCM 的引擎，並有 Linux 上的 SDL2 介面可以邊彈邊調。

## 已確認（試聽定案）
- 音色本體：奇次諧波主導、無 noise（試聽 `1-dry`，「非常準」）。
- 殘響：RT 0.45 s、wet 38%（試聽後「0.4 或 0.45 即可」，整體「命中 99.5%」）。
- Echo：預設關閉。

## 核心概念：兩種獨立的檔案
- **template**（`presets/*.preset`）：音色 + 效果的全部設定值。像 GM 的 program。
- **performance**（`perf/*.perf`）：100 Hz 的 `(f0 Hz, amp 0..1)` 曲線。來自錄音或滑鼠錄製。
任一 performance 可配任一 template。即時輸入（滑鼠，之後 MIDI / 感測器）走同一個核心入口。

## 做法比較
- A. 移植 D-Lev 組語引擎：可直載 250 組 preset，但工程大、繼承 FPGA 限制。
- **B. 自寫 float 引擎，沿用 D-Lev 模組架構（選定）**：無資源限制、易調、易移植。
- C. Etherwave 電路模擬：原味高但可調範圍窄；日後可作為一種振盪器加入。

## 架構
- `core/`：純 C11，只依賴 libc/libm，不 include SDL。
  osc（諧波表加法合成）→ noise → formant ×8 → low-pass → echo → reverb（分段 FFT 卷積，
  與試聽版同一種指數衰減 noise IR）。
- `tools/render`：CLI，performance + template → WAV。
- `tools/extract.py`：影片 / 音檔 → `.perf`（numpy/scipy）。
- `app/`：SDL2。XY pad、模組開關與參數、template 選擇、A/B、錄製與 loop、拖放 `.perf`、
  原音對照、基頻與頻譜顯示。

## 驗收
1. C 引擎吃同一條控制曲線，乾聲輸出與試聽版 Python 合成逐 sample 一致（誤差 < 1e-3）。
2. 滑鼠在 XY pad 可即時演奏；播放 performance 時可即時轉參數。
3. 換 template 不動 performance，換 performance 不動 template。

## 不做（第一版）
MIDI / 感測器輸入、從錄音自動擬合新 template、D-Lev preset 匯入、複音。

## 已知未量測
280–560 Hz 以外的音色、音色隨音量的變化、起音行為。第一版給旋鈕，由耳朵調。
