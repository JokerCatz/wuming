# wuming 嗚鳴

**English** · [繁體中文](README.zh-Hant.md) · [简体中文](README.zh-Hans.md)

**Try it online (works on phones): https://jokercatz.github.io/wuming/** — the page follows your browser language (English / 繁體中文 / 简体中文); there is a selector in its header.

A theremin synthesizer: two axes (pitch / volume) + a set of parameters → PCM. C11 core + SDL2 app, plus a Web Audio version.
The default timbre's harmonic balance was measured from a recording of Carolina Eyck playing a D-Lev, then settled by ear.
This project is not affiliated with Carolina Eyck, D-Lev or Moog; the repo contains none of her recordings, videos or documents.

## Run it
```sh
make run          # needs SDL2, SDL2_ttf, Noto Sans CJK
make test         # core tests (includes a sample-by-sample comparison with the listening build; needs the venv below)
```
Python is only used by the tests and by performance extraction: `python3 -m venv .venv && .venv/bin/pip install numpy scipy` (ffmpeg too).

(`./build/wuming --selftest shot.bmp` uses `perf/carol_of_the_bells.*`, extracted locally from a recording; that file is not in the repo.)

## Controls
| | |
|---|---|
| Hold and drag the big area on the left | Play: left–right = pitch, up–down = volume, release to stop |
| Click a template / performance | Change timbre / change piece; independent of each other (scroll past 6) |
| `Space` | Play / stop the current performance (looped) |
| `O` | While playing, toggle original / synthesized for comparison |
| `R` | Record your drag; press again to save as `perf/rec_*.perf` and loop it |
| `S` | Save the current settings as `presets/user_*.preset` |
| `A` `B` or `Tab` | Quickly compare two sets of settings |
| Right-click a parameter | Reset to the template's value |

## Timbre and effects
Parameters come in two groups. The timbre group follows the D-Lev architecture (including "breath", which corresponds to the D-Lev's `vmod`);
the "wuming effects" group is our own centred reverb and long tail, switchable as a whole. `01` has everything on; `10` is the original without them.

## Arrangement and playing style
Besides notes, `.song` accepts: `style expressive` (phrase dynamics, vibrato that grows only on long notes, glide scaled by interval),
`dyn 0.7` (velocity of the next note, interpolated linearly between marks), `part 04_cello_ish 0.42` (add an accompaniment part with a template and a level).
Examples:

- `07_shchedryk_arr`: the melody is Leontovych's original (public domain); the playing style and arrangement are this project's own.
- `08_ave_verum`: Mozart K.618, four parts from the score typeset by Klaus Rettinghaus for the [Mutopia Project](https://www.mutopiaproject.org) (Reinecke's arrangement),
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); converted to `.song` here with approximate dynamics. This file is outside the MIT licence and used under CC BY 4.0.
- `09_bang_chhun_hong` (望春風) and `10_u_ia_hue` (雨夜花): melodies by Teng Yu-hsien (public domain), each cross-checked against two public scores; harmony and dynamics are this project's own.

The web touch pad is multi-touch, up to five voices. Add `#` to the address to open a song directly, e.g.
[#bang-chhun-hong](https://jokercatz.github.io/wuming/#bang-chhun-hong), [#u-ia-hue](https://jokercatz.github.io/wuming/#u-ia-hue).

## Put a song in the address
A whole score or a performance can be packed after the `#` of the address, with nothing uploaded and nothing in the repo (browsers do not send what follows `#` to the server).

```sh
node tools/link.js songs/10_u_ia_hue.song                       # #s= notes and rests, a few hundred characters
node tools/link.js perf/some.perf --start 0 --seconds 20       # #c= performance curve, about 1,000 characters for 20 s
```
Curves are cleaned before encoding: stretches quieter than `--gate` (default 0.03) become silence, because the pitch tracker guesses wildly when there is nothing to measure; short octave misreads are folded back.

## Three kinds of file
- `songs/*.song`: notes only (`G4 1.5` = pitch name, beats; `R` = rest). Vibrato and glide come from the current template.
- `presets/*.preset`: template = instrument: timbre + effects + playing style. Plain `key = value` text; missing keys take the defaults.
  `01`–`03` come from measurement; `04` onward are parameter-tuned approximations.
- `perf/*.perf`: a performance = 100 lines per second of `pitch_Hz volume`. If a `.wav` of the same name exists, press `O` to compare with the original.

## Adding a song
From a single-melody MIDI track (`pip install mido`):
```sh
tools/midi2song.py piece.mid songs/05_name.song --track 1 --title Name --tempo 72
```
For the web version also add a line to `SONGS` in `web/index.html` (and a `g_…` label to `web/i18n.js`).

Or extract a performance from a recording:
```sh
.venv/bin/python tools/extract.py some_video.mp4 perf/name
# if the melody range differs or it tracks the accompaniment: --lo 150 --hi 1200
```
Restart the app and it shows up in the list (or drag the `.perf` into the window). The simpler the main melody, the better it tracks.

Render a WAV without the UI:
```sh
make build/render
./build/render perf/carol_of_the_bells.perf presets/01_eyck_dlev.preset out.wav
```

## Layout
- `core/` the engine in pure C11 + libm, **no SDL dependency**; to port, take this folder. Entry point:
  `th_process(engine, f0_hz, amp, out, frames)`; for MIDI or sensors, change who supplies `f0` and `amp`.
- `app/` the SDL2 UI　`web/` the web version (AudioWorklet; the engine is a port of `core/`, and `make test` compares the two)
- `tools/` render and extraction　`docs/` design notes and analysis scripts

## References
- [D-Lev](https://d-lev.com/) (Eric Wallin; manual and source are public)
- [Open.Theremin](https://www.gaudi.ch/OpenTheremin/)

## Licence
MIT, see [LICENSE](LICENSE). The module architecture and some template starting values follow the [D-Lev](https://d-lev.com/)
(MIT, Copyright © 2023 Eric David Wallin); the code is this project's own.
