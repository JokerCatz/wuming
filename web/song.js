// .song parsing and rendering; keep in step with core/song.c
function parseSong(text) {
  const base = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
  const song = { title: '', tempo: 90, expressive: false, parts: [{ preset: null, gain: 1, notes: [] }] };
  let part = song.parts[0], mark = -1;
  for (const line of text.split('\n')) {
    if (!line.trim() || line.startsWith('#')) continue;
    let m;
    if ((m = line.match(/^title (.+)/))) { song.title = m[1]; continue; }
    if (line.startsWith('style expressive')) { song.expressive = true; continue; }
    if ((m = line.match(/^tempo ([\d.]+)/))) { song.tempo = +m[1]; continue; }
    if ((m = line.match(/^dyn ([\d.]+)/))) { mark = Math.fround(+m[1]); continue; }
    if ((m = line.match(/^part (\w+) ([\d.]+)/))) { part = { preset: m[1], gain: +m[2], notes: [] }; song.parts.push(part); mark = -1; continue; }
    m = line.match(/^(?:R|([A-G])([#b]?)(\d))\s+([\d.]+)\s*$/);
    if (!m || !(+m[4] > 0)) throw new Error('bad song line: ' + line);
    const midi = m[1] ? base[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) + 12 * (+m[3] + 1) : -1;
    part.notes.push({ midi, beats: Math.fround(+m[4]), dyn: mark });
    mark = -1;
  }
  for (const { notes } of song.parts) fillDyn(notes);
  return song;
}

// marked notes carry a value, the rest are -1: fill the gaps, linear in beats
function fillDyn(notes) {
  let last = -1, lastBeat = 0, beat = 0;
  notes.forEach((note, i) => {
    if (note.dyn >= 0) {
      if (last < 0) for (let j = 0; j < i; j++) notes[j].dyn = note.dyn;
      else {
        let b = lastBeat;
        for (let j = last + 1; j < i; j++) {
          b += notes[j - 1].beats;
          notes[j].dyn = Math.fround(notes[last].dyn + (note.dyn - notes[last].dyn) * (b - lastBeat) / (beat - lastBeat));
        }
      }
      last = i; lastBeat = beat;
    }
    beat += note.beats;
  });
  for (let j = last < 0 ? 0 : last + 1; j < notes.length; j++) notes[j].dyn = last < 0 ? .75 : notes[last].dyn;
}

function renderSong(song, index, p) {
  const frames = note => Math.floor(note.beats * 60 / song.tempo * 100 + .5);
  const total = 120 + Math.max(...song.parts.map(pt => pt.notes.reduce((s, n) => s + frames(n), 0)));
  const notes = song.parts[index].notes, f0 = [], amp = [], clamp = (x, lo, hi) => Math.min(hi, Math.max(lo, x));
  let pitch = 69, vol = 0, vib = 0, fresh = true, glide = 1 - Math.exp(-10 / p.glide_ms);
  notes.forEach((note, k) => {
    const n = frames(note), midi = note.midi, rest = midi < 0, last = k === notes.length - 1;
    const ends = last || notes[k + 1].midi < 0;
    let same = false;
    if (song.expressive && !rest && !fresh) {
      const step = Math.abs(midi - notes[k - 1].midi);
      glide = 1 - Math.exp(-10 / (p.glide_ms * (.6 + .1 * Math.min(step, 12))));
      same = step === 0;
    }
    if (!rest && fresh) { pitch = midi; fresh = false; }
    const d0 = note.dyn, d1 = last ? d0 : notes[k + 1].dyn;
    for (let i = 0; i < n; i++) {
      if (!rest) pitch += (midi - pitch) * glide;
      let depth, target;
      if (song.expressive) {
        depth = clamp((i / 100 - .22) / .5, .06, 1);
        vib += 2 * Math.PI * p.vib_rate * (.94 + .12 * depth) / 100;
        target = rest ? 0 : (d0 + (d1 - d0) * i / n) * (.82 + .18 * Math.sin(Math.PI * i / n));
        if (same && i < 7) target *= .45;
        if (!rest && ends) {
          const rel = last ? n * .7 : Math.min(Math.floor(n / 2), 30);
          target *= clamp((n - i) / Math.max(rel, 1), 0, 1);
        }
        vol += (target - vol) * .18;
      } else {
        depth = clamp((i - 10) / 30, .25, 1);
        vib += 2 * Math.PI * p.vib_rate / 100;
        target = rest ? 0 : last ? .75 * Math.max(0, 1 - i / (n * .85)) : .6 + .25 * Math.sin(Math.PI * i / n);
        vol += (target - vol) * .12;
      }
      f0.push(440 * 2 ** ((pitch + p.vib_depth / 100 * depth * Math.sin(vib) - 69) / 12));
      amp.push(vol);
    }
    if (rest) fresh = true;
  });
  while (f0.length < total) { f0.push(f0.length ? f0[f0.length - 1] : 440); amp.push(0); }
  return { f0, amp };
}
