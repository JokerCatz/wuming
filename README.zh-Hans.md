# wuming 嗚鳴

[English](README.md) · [繁體中文](README.zh-Hant.md) · **简体中文**

**在线试玩（手机可用）：https://jokercatz.github.io/wuming/** — 网页会按浏览器语言切换（English / 繁體中文 / 简体中文），标题栏也有选单。

两轴（音高 / 音量）+ 一组设定值 → PCM 的 theremin 合成器。C11 核心 + SDL2 界面，另有 Web Audio 版。
默认音色的谐波比例量自 Carolina Eyck 演奏 D-Lev 的一段录音，以耳朵比对定案。
本项目与 Carolina Eyck、D-Lev、Moog 均无关联；repo 不含其录音、视频或文件。

## 跑起来
```sh
make run          # 需要 SDL2、SDL2_ttf、Noto Sans CJK
make test         # 核心测试（含与试听版逐 sample 比对，需要下面的 venv）
```
Python 只有测试和提取演奏会用到：`python3 -m venv .venv && .venv/bin/pip install numpy scipy`（另需 ffmpeg）。

（`./build/wuming --selftest shot.bmp` 会用到本机从录音提取出的 `perf/carol_of_the_bells.*`，该文件不在 repo 内。）

## 操作
| | |
|---|---|
| 左边大区块按住拖拽 | 演奏：左右 = 音高，上下 = 音量，松开收音 |
| 点 template / 演奏清单 | 换音色 / 换曲子，两者互不影响（超过 6 个用滚轮滚动） |
| `Space` | 播放 / 停止当前的演奏（loop） |
| `O` | 播放中切换「原音 / 合成」对照 |
| `R` | 录下你的拖拽，再按一次存成 `perf/rec_*.perf` 并开始 loop |
| `S` | 当前设定存成 `presets/user_*.preset` |
| `A` `B` 或 `Tab` | 两组设定快速对照 |
| 右键点参数 | 回到 template 的值 |

## 音色与效果器
参数分两组。音色那组是 D-Lev 那一类架构（含「呼吸」，对应 D-Lev 的 `vmod`）；
「wuming 效果器」是我们自己加的置中混响与长尾巴，可整组开关。`01` 默认全开，`10` 是没有这些的原版。

## 编曲与演法
`.song` 除了音符还可以写：`style expressive`（乐句强弱、长音才长出来的 vibrato、依音程调整滑音）、
`dyn 0.7`（下一个音的力度，标记之间线性渐变）、`part 04_cello_ish 0.42`（开一个伴奏声部，指定 template 与音量）。
范例：

- `07_shchedryk_arr`：旋律为 Leontovych 原作（公版），演法与编曲是本项目自己写的。
- `08_ave_verum`：Mozart K.618，四部取自 Klaus Rettinghaus 为 [Mutopia Project](https://www.mutopiaproject.org) 排版的谱（Reinecke 改编），
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)；本项目转成 `.song` 并加上大致的力度。这个文件不在 MIT 范围内，依 CC BY 4.0 使用。
- `09_bang_chhun_hong` 望春风、`10_u_ia_hue` 雨夜花：旋律为邓雨贤原作（公版），各以两份公开谱交叉核对，和声与力度是本项目自己写的。

网页版的触控区支持多指，最多五个声部。网址加 `#` 可以直接打开某首歌，例如
[#bang-chhun-hong](https://jokercatz.github.io/wuming/#bang-chhun-hong)、[#u-ia-hue](https://jokercatz.github.io/wuming/#u-ia-hue)。

## 把歌放在网址里
整首谱或一段演奏可以压进网址的 `#` 后面，不用上传、不用放进 repo（`#` 之后的内容浏览器不会发给服务器）。

```sh
node tools/link.js songs/10_u_ia_hue.song                 # #s= 音符与休止符，约几百字符
node tools/link.js perf/某段.perf --start 0 --seconds 20   # #c= 演奏曲线，20 秒约 1000 字符
```
曲线编码前会先清理：音量低于 `--gate`（默认 0.03）的段落视为休止，因为没声音时追踪器会乱猜音高；短暂掉八度的误判也会修回来。

## 三种文件
- `songs/*.song`：只有音符（`G4 1.5` = 音名 拍数，`R` 休止）。vibrato 和滑音由当下的 template 决定。
- `presets/*.preset`：template = 乐器：音色 + 效果 + 演法。纯文本 `key = value`，没写的 key 用默认值。
  `01`–`03` 来自实测；`04` 以后是参数调出来的近似。
- `perf/*.perf`：演奏 = 每秒 100 笔 `基频Hz 音量`。同名 `.wav` 存在时可以按 `O` 对照原音。

## 加一首新歌
从 MIDI 的单旋律轨（`pip install mido`）：
```sh
tools/midi2song.py 曲子.mid songs/05_名字.song --track 1 --title 名字 --tempo 72
```
网页版另外要在 `web/index.html` 的 `SONGS` 加一行（并在 `web/i18n.js` 加 `g_…` 的名称）。

或从录音提取演奏：
```sh
.venv/bin/python tools/extract.py 某视频.mp4 perf/歌名
# 旋律范围不同或追到伴奏时：--lo 150 --hi 1200
```
重开 app 就会出现在清单（或直接把 `.perf` 拖进窗口）。主旋律越单纯越准。

不开界面直接输出 WAV：
```sh
make build/render
./build/render perf/carol_of_the_bells.perf presets/01_eyck_dlev.preset out.wav
```

## 结构
- `core/` 纯 C11 + libm 的引擎，**不依赖 SDL**，移植搬这个文件夹。入口是
  `th_process(engine, f0_hz, amp, out, frames)`；接 MIDI 或传感器就是换谁来给 `f0` 和 `amp`。
- `app/` SDL2 界面　`web/` 网页版（AudioWorklet，引擎是 `core/` 的移植，`make test` 会比对两边）
- `tools/` render 与提取　`docs/` 设计文档与分析脚本

## 参考资料
- [D-Lev](https://d-lev.com/)（Eric Wallin，手册与源码公开）
- [Open.Theremin](https://www.gaudi.ch/OpenTheremin/)

## 授权
MIT，见 [LICENSE](LICENSE)。模块架构与部分 template 的起始参数参考 [D-Lev](https://d-lev.com/)
（MIT，Copyright © 2023 Eric David Wallin）；代码为本项目自行编写。
