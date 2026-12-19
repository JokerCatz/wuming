# wuming 嗚鳴

[English](README.md) · **繁體中文** · [简体中文](README.zh-Hans.md)

**線上試玩（手機可用）：https://jokercatz.github.io/wuming/** — 網頁會依瀏覽器語言切換（English / 繁體中文 / 简体中文），標題列也有選單。

兩軸（音高 / 音量）+ 一組設定值 → PCM 的 theremin 合成器。C11 核心 + SDL2 介面，另有 Web Audio 版。
預設音色的諧波比例量自 Carolina Eyck 演奏 D-Lev 的一段錄音，以耳朵比對定案。
本專案與 Carolina Eyck、D-Lev、Moog 均無關聯；repo 不含其錄音、影片或文件。

## 跑起來
```sh
make run          # 需要 SDL2、SDL2_ttf、Noto Sans CJK
make test         # 核心測試（含與試聽版逐 sample 比對，需要下面的 venv）
```
Python 只有測試和抽取演奏會用到：`python3 -m venv .venv && .venv/bin/pip install numpy scipy`（另需 ffmpeg）。

（`./build/wuming --selftest shot.bmp` 會用到本機從錄音抽出的 `perf/carol_of_the_bells.*`，該檔不在 repo 內。）

## 操作
| | |
|---|---|
| 左邊大區塊按住拖拉 | 演奏：左右 = 音高，上下 = 音量，放開收音 |
| 點 template / 演奏清單 | 換音色 / 換曲子，兩者互不影響（超過 6 個用滾輪捲） |
| `Space` | 播放 / 停止目前的演奏（loop） |
| `O` | 播放中切換「原音 / 合成」對照 |
| `R` | 錄下你的拖拉，再按一次存成 `perf/rec_*.perf` 並開始 loop |
| `S` | 目前設定存成 `presets/user_*.preset` |
| `A` `B` 或 `Tab` | 兩組設定快速對照 |
| 右鍵點參數 | 回到 template 的值 |

## 音色與效果器
參數分兩組。音色那組是 D-Lev 那一類架構（含「呼吸」，對應 D-Lev 的 `vmod`）；
「wuming 效果器」是我們自己加的置中殘響與長尾巴，可整組開關。`01` 預設全開，`10` 是沒有這些的原版。

## 編曲與演法
`.song` 除了音符還可以寫：`style expressive`（樂句強弱、長音才長出來的 vibrato、依音程調整滑音）、
`dyn 0.7`（下一個音的力度，標記之間線性漸變）、`part 04_cello_ish 0.42`（開一個伴奏聲部，指定 template 與音量）。
範例：

- `07_shchedryk_arr`：旋律為 Leontovych 原作（公版），演法與編曲是本專案自己寫的。
- `08_ave_verum`：Mozart K.618，四部取自 Klaus Rettinghaus 為 [Mutopia Project](https://www.mutopiaproject.org) 排版的譜（Reinecke 改編），
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)；本專案轉成 `.song` 並加上約略的力度。這個檔案不在 MIT 範圍內，依 CC BY 4.0 使用。

- `09_bang_chhun_hong` 望春風、`10_u_ia_hue` 雨夜花：旋律為鄧雨賢原作（公版），各以兩份公開譜交叉核對，和聲與力度是本專案自己寫的。

網頁版的觸控區支援多指，最多五個聲部。網址加 `#` 可以直接開某首歌，例如
[#bang-chhun-hong](https://jokercatz.github.io/wuming/#bang-chhun-hong)、[#u-ia-hue](https://jokercatz.github.io/wuming/#u-ia-hue)。

## 把歌放在網址裡
整首譜或一段演奏可以壓進網址的 `#` 後面，不用上傳、不用放進 repo（`#` 之後的內容瀏覽器不會送給伺服器）。

```sh
node tools/link.js songs/10_u_ia_hue.song                 # #s= 音符與休止符，約幾百字元
node tools/link.js perf/某段.perf --start 0 --seconds 20   # #c= 演奏曲線，20 秒約 1000 字元
```
曲線編碼前會先清理：音量低於 `--gate`（預設 0.03）的段落視為休止，因為沒聲音時追蹤器會亂猜音高；短暫掉八度的誤判也會修回來。

## 三種檔案
- `songs/*.song`：只有音符（`G4 1.5` = 音名 拍數，`R` 休止）。vibrato 和滑音由當下的 template 決定。
- `presets/*.preset`：template = 樂器：音色 + 效果 + 演法。純文字 `key = value`，沒寫的 key 用預設值。
  `01`–`03` 來自實測；`04` 以後是參數調出來的近似。
- `perf/*.perf`：演奏 = 每秒 100 筆 `基頻Hz 音量`。同名 `.wav` 存在時可以按 `O` 對照原音。

## 加一首新歌
從 MIDI 的單旋律軌（`pip install mido`）：
```sh
tools/midi2song.py 曲子.mid songs/05_名字.song --track 1 --title 名字 --tempo 72
```
網頁版另外要在 `web/index.html` 的 `SONGS` 加一行（並在 `web/i18n.js` 加 `g_…` 的名稱）。

或從錄音抽演奏：
```sh
.venv/bin/python tools/extract.py 某影片.mp4 perf/歌名
# 旋律範圍不同或追到伴奏時：--lo 150 --hi 1200
```
重開 app 就會出現在清單（或直接把 `.perf` 拖進視窗）。主旋律越單純越準。

不開介面直接輸出 WAV：
```sh
make build/render
./build/render perf/carol_of_the_bells.perf presets/01_eyck_dlev.preset out.wav
```

## 結構
- `core/` 純 C11 + libm 的引擎，**不依賴 SDL**，移植搬這個資料夾。入口是
  `th_process(engine, f0_hz, amp, out, frames)`；接 MIDI 或感測器就是換誰來給 `f0` 和 `amp`。
- `app/` SDL2 介面　`web/` 網頁版（AudioWorklet，引擎是 `core/` 的移植，`make test` 會比對兩邊）
- `tools/` render 與抽取　`docs/` 設計文件與分析腳本

## 參考資料
- [D-Lev](https://d-lev.com/)（Eric Wallin，手冊與原始碼公開）
- [Open.Theremin](https://www.gaudi.ch/OpenTheremin/)

## 授權
MIT，見 [LICENSE](LICENSE)。模組架構與部分 template 的起始參數參考 [D-Lev](https://d-lev.com/)
（MIT，Copyright © 2023 Eric David Wallin）；程式碼為本專案自行撰寫。
