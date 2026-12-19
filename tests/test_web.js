// The web engine must match the C core: same oscillator output, same default parameters.
const fs = require('fs'), vm = require('vm');
const ctx = vm.createContext({});
vm.runInContext(fs.readFileSync('web/worklet.js', 'utf8') + '\n;globalThis.api = { DEFAULTS, oscSample };', ctx);
const { DEFAULTS, oscSample } = ctx.api;
let fails = 0;
const check = (ok, msg) => { console.log((ok ? '  ok   ' : ' FAIL  ') + msg); fails += !ok; };
const b = fs.readFileSync('build/golden.f64'), d = new Float64Array(b.buffer, b.byteOffset, b.length / 8);
const st = { phase: 0 };
let worst = 0;
for (let i = 0; i < d.length; i += 3) worst = Math.max(worst, Math.abs(oscSample(DEFAULTS, st, d[i], d[i + 1], 48000) - d[i + 2]));
check(d.length === 288000 && worst < 1e-3, `golden_dry: max |JS - python| = ${worst}`);
const hdr = fs.readFileSync('core/theremin.h', 'utf8');
const c = {};
for (const m of hdr.matchAll(/X\((\w+),\s*[-\d.f]+,\s*[-\d.f]+,\s*([-\d.]+)f?\)/g)) c[m[1]] = +m[2];
const bad = Object.keys({ ...c, ...DEFAULTS }).filter(k => c[k] !== DEFAULTS[k]);
check(Object.keys(c).length > 40 && !bad.length, `defaults match theremin.h (${Object.keys(c).length} params) ${bad}`);
const bb = fs.readFileSync('build/breath_c.f64'), bc = new Float64Array(bb.buffer, bb.byteOffset, bb.length / 8);
const sb = { phase: 0 }, pb = { ...DEFAULTS, breath: 1 };
let worstBreath = 0;
for (let i = 0; i < bc.length; i++) worstBreath = Math.max(worstBreath, Math.abs(oscSample(pb, sb, d[i * 3], d[i * 3 + 1], 48000) - bc[i]));
check(bc.length === 96000 && worstBreath < 1e-6, `breath matches C: max diff ${worstBreath}`);
// realtime path: gains computed once per 128-sample block must stay close to the per-sample reference
vm.runInContext('globalThis.api3 = { harmonicGains, oscTick };', ctx);
const { harmonicGains, oscTick } = ctx.api3;
const s2 = { phase: 0 }, g0 = new Float64Array(11), g1 = new Float64Array(11);
let worstBlock = 0;
for (let b0 = 0; b0 < d.length / 3; b0 += 128) {
  const n = Math.min(128, d.length / 3 - b0), e = b0 + n - 1;
  harmonicGains(DEFAULTS, d[b0 * 3], d[b0 * 3 + 1], 48000, g0);
  harmonicGains(DEFAULTS, d[e * 3], d[e * 3 + 1], 48000, g1);
  for (let j = 0; j < n; j++) { const i = (b0 + j) * 3; worstBlock = Math.max(worstBlock, Math.abs(oscTick(s2, d[i], d[i + 1], 48000, g0, g1, j / (n - 1 || 1)) - d[i + 2])); }
}
check(worstBlock < 2e-3, `block-rate gains: max |JS - python| = ${worstBlock}`);
vm.runInContext(fs.readFileSync('web/song.js', 'utf8') + '\n;globalThis.api2 = { parseSong, renderSong };', ctx);
const { parseSong, renderSong } = ctx.api2;
const js = renderSong(parseSong(fs.readFileSync('songs/04_going_home.song', 'utf8')), 0, DEFAULTS);
const cp = fs.readFileSync('build/song_c.perf', 'utf8').trim().split('\n').slice(1).map(l => l.split(' ').map(Number));
let df = 0, da = 0;
cp.forEach(([f, a], i) => { df = Math.max(df, Math.abs(f - js.f0[i])); da = Math.max(da, Math.abs(a - js.amp[i])); });
check(js.f0.length === cp.length && df < .01 && da < .001, `song curve matches C: ${cp.length} frames, max df ${df.toFixed(4)} Hz`);
const arr = parseSong(fs.readFileSync('songs/07_shchedryk_arr.song', 'utf8'));
const ab = fs.readFileSync('build/arr_c.f64'), ac = new Float64Array(ab.buffer, ab.byteOffset, ab.length / 8);
let pf = 0, pa = 0, at = 0;
for (let k = 0; k < arr.parts.length; k++) {
  const r = renderSong(arr, k, DEFAULTS);
  for (let i = 0; i < r.f0.length; i++, at += 2) { pf = Math.max(pf, Math.abs(r.f0[i] - ac[at])); pa = Math.max(pa, Math.abs(r.amp[i] - ac[at + 1])); }
}
check(at === ac.length && pf < .01 && pa < .001, `expressive 4-part song matches C: max df ${pf.toFixed(5)} Hz, max da ${pa.toFixed(6)}`);
const { gateCurve } = require('../web/link.js');
const gf = Array(300).fill(330), ga = Array(300).fill(.4);
for (let i = 100; i < 200; i++) { gf[i] = 70 + i; ga[i] = .01; }   // quiet stretch with a garbage pitch
for (let i = 200; i < 300; i++) gf[i] = 495;
gf[50] = 90;                                                        // one-frame glitch in a loud note
for (let i = 250; i < 256; i++) ga[i] = .01;                        // short dip inside a note
const gated = gateCurve(gf, ga, .03);
check(gated.amp.slice(100, 200).every(a => a === 0), 'gate: quiet stretch becomes silence');
check(gated.f0.every(f => f === 330 || f === 495), 'gate: no garbage pitch survives, including a one-frame glitch');
check(gated.f0[199] === 495 && gated.f0[100] === 330, 'gate: pitch changes during the silence, so the next note does not slide in');
check(gated.amp.slice(250, 256).every(a => a === .01), 'gate: a short dip inside a note is kept');
check(gateCurve(gf, ga, 0).f0[150] === gf[150], 'gate: 0 keeps every frame');
const of0 = Array(300).fill(494);
for (let i = 140; i < 160; i++) of0[i] = 247;
check(gateCurve(of0, Array(300).fill(.4), .03).f0.every(f => f === 494), 'gate: a short octave misread is folded back');
const leap = Array.from({ length: 400 }, (_, i) => i < 200 ? 247 : 494);
check(gateCurve(leap, Array(400).fill(.4), .03).f0[100] === 247, 'gate: a real octave leap between long notes is left alone');
const { pickLang, TEXT } = require('../web/i18n.js');
check(pickLang(['zh-TW'], null) === 'zh-Hant' && pickLang(['zh-HK'], null) === 'zh-Hant' && pickLang(['zh-Hant-TW'], null) === 'zh-Hant', 'i18n: Traditional Chinese locales');
check(pickLang(['zh-CN'], null) === 'zh-Hans' && pickLang(['zh'], null) === 'zh-Hans' && pickLang(['zh-Hans-SG'], null) === 'zh-Hans', 'i18n: Simplified Chinese locales');
check(pickLang(['fr', 'en-US'], null) === 'en' && pickLang([], null) === 'en' && pickLang(['ja', 'zh-TW'], null) === 'zh-Hant', 'i18n: unknown languages are skipped, then English');
check(pickLang(['zh-TW'], 'en') === 'en' && pickLang(['en'], 'bogus') === 'en', 'i18n: a saved choice wins, a bogus one is ignored');
check(Object.keys(TEXT.en).every(k => k in TEXT['zh-Hant'] && k in TEXT['zh-Hans']), 'i18n: every key exists in all three languages');
process.exit(fails ? 1 : 0);
