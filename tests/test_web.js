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
process.exit(fails ? 1 : 0);
