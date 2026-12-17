#!/usr/bin/env node
// Make a link that carries a song or a performance in its #fragment. Nothing is uploaded.
//   node tools/link.js songs/10_u_ia_hue.song
//   node tools/link.js perf/take.perf --start 0 --seconds 20 [--gate 0.03]
// --gate: volume below which a performance counts as silence (0 keeps every frame).
const fs = require('fs'), zlib = require('zlib'), { gateCurve, encodeCurve } = require('../web/link.js');
const args = process.argv.slice(2);
const opt = (name, fallback) => { const i = args.indexOf(name); return i < 0 ? fallback : args.splice(i, 2)[1]; };
const start = +opt('--start', 0), seconds = +opt('--seconds', 600), base = opt('--base', 'https://jokercatz.github.io/wuming/');
const gate = +opt('--gate', .03);
const file = args[0];
if (!file || !/\.(song|perf)$/.test(file) || !(start >= 0) || !(seconds > 0) || !(gate >= 0)) {
  console.error('usage: node tools/link.js file.song | file.perf [--start s] [--seconds s] [--gate v] [--base url]');
  process.exit(2);
}
const text = fs.readFileSync(file, 'utf8');
let kind, data;
if (file.endsWith('.song')) {
  kind = 's'; data = text.split('\n').filter(l => l.trim() && !l.startsWith('#')).join('\n');
} else {
  const rows = text.split('\n').map(l => l.trim().split(/\s+/).map(Number)).filter(r => r.length >= 2 && r.every(Number.isFinite))
    .slice(Math.round(start * 100), Math.round((start + seconds) * 100));
  if (!rows.length) { console.error('no frames in that range'); process.exit(1); }
  const clean = gateCurve(rows.map(r => r[0]), rows.map(r => r[1]), gate);
  kind = 'c'; data = encodeCurve(clean.f0, clean.amp);
}
console.log(`${base}#${kind}=1.${zlib.deflateRawSync(data, { level: 9 }).toString('base64url')}`);
