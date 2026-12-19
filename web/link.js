// A whole song or performance inside a URL fragment. Both payloads are deflate-raw + base64url.
//   #s=1.<...>  notes and rests: .song text
//   #c=1.<...>  a performance curve: pitch at 50 Hz in 5-cent steps, volume at 20 Hz in 32 levels, both as deltas
// The "1." is the format version: links already shared must keep opening, so a new format gets a new number.
const LINK_MAX_BYTES = 512 * 1024, LINK_MAX_FRAMES = 100 * 600;

// A pitch tracker only guesses when there is almost no sound, so a measured performance is cleaned before encoding:
// below the gate it becomes silence, with the pitch parked where the neighbouring notes need it.
function gateCurve(f0, amp, gate) {
  const n = f0.length, on = [], F = f0.slice(), A = amp.slice();
  if (!(gate > 0)) return { f0: F, amp: A };
  for (let i = 0, open = false; i < n; i++) on.push(open = f0[i] > 0 && amp[i] >= (open ? gate : gate * 1.6));
  const runs = [];
  for (let i = 0; i < n;) {
    if (!on[i]) { i++; continue; }
    let j = i;
    while (j < n && on[j]) j++;
    const prev = runs[runs.length - 1];
    if (prev && i - prev[1] < 12) prev[1] = j; // a short dip inside a note is still that note
    else runs.push([i, j]);
    i = j;
  }
  const notes = runs.filter(([a, b]) => b - a >= 8); // shorter than 80 ms: a blip, not a note
  if (!notes.length) return { f0: F.fill(440), amp: A.fill(0) };
  // the other classic tracker error: a loud note read exactly an octave off for a moment
  const src = f0.slice(), voiced = [];
  for (const [a, b] of notes) for (let i = a; i < b; i++) if (on[i]) voiced.push(i);
  voiced.forEach((i, v) => {
    const around = voiced.slice(Math.max(0, v - 35), v + 36).map(m => f0[m]).sort((x, y) => x - y);
    const off = Math.log2(f0[i] / around[around.length >> 1]);
    if (Math.abs(off) > .75 && Math.abs(off) < 1.25) src[i] = f0[i] * (off < 0 ? 2 : .5);
  });
  const good = i => on[i] ? src[i] : 0;
  let at = 0;
  notes.forEach(([a, b], k) => {
    for (let i = a; i < b; i++) {
      const near = [];
      for (let m = Math.max(a, i - 2); m < Math.min(b, i + 3); m++) if (good(m)) near.push(src[m]);
      F[i] = near.length ? near.sort((x, y) => x - y)[near.length >> 1] : F[i - 1]; // 50 ms median: drops one-frame glitches
    }
    const before = k ? F[notes[k - 1][1] - 1] : F[a], mid = k ? (at + a) >> 1 : 0;
    for (let i = at; i < a; i++) { F[i] = i < mid ? before : F[a]; A[i] = 0; }
    at = b;
  });
  for (let i = at; i < n; i++) { F[i] = F[at - 1]; A[i] = 0; }
  return { f0: F, amp: A };
}

function encodeCurve(f0, amp) {
  const out = [];
  const put = v => { for (; v > 127; v >>>= 7) out.push(v & 127 | 128); out.push(v); };
  const series = xs => { put(xs.length); let prev = 0; for (const x of xs) { const d = x - prev; put(d < 0 ? -2 * d - 1 : 2 * d); prev = x; } };
  const pitch = [], vol = [];
  let last = 0;
  for (let i = 0; i < f0.length; i += 2) pitch.push(last = f0[i] > 0 ? Math.round(240 * Math.log2(f0[i] / 55)) : last);
  for (let i = 0; i < amp.length; i += 5) vol.push(Math.round(Math.sqrt(Math.min(1, Math.max(0, amp[i]))) * 31));
  series(pitch); series(vol);
  return Uint8Array.from(out);
}

function decodeCurve(bytes) {
  let at = 0;
  const get = () => {
    for (let v = 0, s = 0; s < 28; s += 7) {
      if (at >= bytes.length) break;
      const b = bytes[at++]; v |= (b & 127) << s;
      if (!(b & 128)) return v;
    }
    throw new Error('bad curve data');
  };
  const series = max => {
    const n = get();
    if (!n || n > max) throw new Error('bad curve length');
    let x = 0;
    return Array.from({ length: n }, () => { const u = get(); return x += u & 1 ? -(u + 1) / 2 : u / 2; });
  };
  const pitch = series(LINK_MAX_FRAMES / 2), vol = series(LINK_MAX_FRAMES / 5);
  const lerp = (xs, t) => { const i = Math.min(Math.floor(t), xs.length - 1), j = Math.min(i + 1, xs.length - 1); return xs[i] + (t - i) * (xs[j] - xs[i]); };
  const n = pitch.length * 2, f0 = [], out = [];
  for (let i = 0; i < n; i++) {
    f0.push(55 * 2 ** (Math.min(2400, Math.max(-480, lerp(pitch, i / 2))) / 240));
    const a = Math.min(31, Math.max(0, lerp(vol, i / 5))) / 31;
    out.push(a * a * Math.min(1, (n - i) / 25)); // a cut-out excerpt must not end with a click
  }
  for (let i = 0; i < 100; i++) { f0.push(f0[n - 1]); out.push(0); } // a breath before it loops
  return { f0, amp: out };
}

async function inflateLink(payload) {
  if (!payload.startsWith('1.')) throw new Error(typeof t === "function" ? t('errNewer') : 'This link is newer than this page, or incomplete');
  const raw = atob(payload.slice(2).replace(/-/g, '+').replace(/_/g, '/'));
  const stream = new Blob([Uint8Array.from(raw, c => c.charCodeAt(0))]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
  const chunks = []; let size = 0;
  for (const reader = stream.getReader();;) {
    const { done, value } = await reader.read();
    if (done) break;
    if ((size += value.length) > LINK_MAX_BYTES) { reader.cancel(); throw new Error(typeof t === "function" ? t('errBig') : 'The link carries too much data'); }
    chunks.push(value);
  }
  return new Uint8Array(await new Blob(chunks).arrayBuffer());
}

if (typeof module !== 'undefined') module.exports = { gateCurve, encodeCurve, decodeCurve };
