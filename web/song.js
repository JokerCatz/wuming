// .song parsing and rendering; keep in step with core/song.c
function parseSong(text) {
  const song = { title: '', tempo: 90, notes: [] }, base = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
  for (const line of text.split('\n')) {
    if (!line.trim() || line.startsWith('#')) continue;
    let m;
    if ((m = line.match(/^title (.+)/))) { song.title = m[1]; continue; }
    if ((m = line.match(/^tempo ([\d.]+)/))) { song.tempo = +m[1]; continue; }
    m = line.match(/^(?:R|([A-G])([#b]?)(\d))\s+([\d.]+)\s*$/);
    if (!m || !(+m[4] > 0)) throw new Error('bad song line: ' + line);
    const midi = m[1] ? base[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + 12 * (+m[3] + 1) : -1;
    song.notes.push([midi, Math.fround(+m[4])]);
  }
  return song;
}

function renderSong(song, p) {
  const f0 = [], amp = [], glide = 1 - Math.exp(-10 / p.glide_ms);
  let pitch = 69, vol = 0, vib = 0, fresh = true;
  song.notes.forEach(([midi, beats], k) => {
    const n = Math.floor(beats * 60 / song.tempo * 100 + .5), rest = midi < 0;
    if (!rest && fresh) { pitch = midi; fresh = false; }
    for (let i = 0; i < n; i++) {
      if (!rest) pitch += (midi - pitch) * glide;
      const ramp = Math.min(1, Math.max(.25, (i - 10) / 30));
      vib += 2 * Math.PI * p.vib_rate / 100;
      const target = rest ? 0 : k === song.notes.length - 1 ? .75 * Math.max(0, 1 - i / (n * .85))
        : .6 + .25 * Math.sin(Math.PI * i / n);
      vol += (target - vol) * .12;
      f0.push(440 * 2 ** ((pitch + p.vib_depth / 100 * ramp * Math.sin(vib) - 69) / 12));
      amp.push(vol);
    }
    if (rest) fresh = true;
  });
  for (let i = 0; i < 120; i++) { f0.push(f0.length ? f0[f0.length - 1] : 440); amp.push(0); }
  return { f0, amp };
}
