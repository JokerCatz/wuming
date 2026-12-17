// wuming engine for AudioWorklet: a port of core/theremin.c (reverb is a ConvolverNode, see index.html).
const DEFAULTS = {
  master: .35, octave: 0, odd_db: 0, even_db: 0, tilt_db: 0, vol_bright: 0,
  h2: 0, h3: 0, h4: 0, h5: 0, h6: 0, h7: 0, h8: 0, h9: 0, h10: 0, h11: 0, h12: 0,
  noise_on: 0, noise_level: .08, noise_freq: 2500,
  form_on: 0, form_q: 6,
  f1_hz: 200, f1_amt: 1, f2_hz: 290, f2_amt: 1, f3_hz: 415, f3_amt: 1, f4_hz: 520, f4_amt: 1,
  f5_hz: 810, f5_amt: 1, f6_hz: 1020, f6_amt: 1, f7_hz: 1400, f7_amt: 0, f8_hz: 1710, f8_amt: 0,
  lp_on: 0, lp_hz: 4000, lp_q: .707,
  echo_on: 0, echo_time: .36, echo_fb: .34, echo_mix: .28, echo_tone: 2600,
  rev_on: 1, rev_time: .45, rev_wet: .38,
  wave: 0, vib_rate: 5.5, vib_depth: 28, glide_ms: 40,
  polish_on: 0, breath: 0, center: 1, tail_wet: .06, tail_time: 2.6,
};

const KNOT_HZ = [320, 395, 495];
const KNOT_DB = [
  [-44, -20, -56, -26, -66, -32, -78, -38, -72, -46, -70],
  [-32, -18, -48, -25, -69, -30, -62, -38, -62, -46, -78],
  [-30, -16, -57, -23, -61, -31, -60, -40, -74, -48, -98],
];

// Harmonic gains for H2..H12 at (f0, amp). Costs 11 pow(), so the worklet calls it per block, not per sample.
const HKEYS = Array.from({ length: 11 }, (_, i) => 'h' + (i + 2));
function harmonicGains(p, f0, amp, sr, out) {
  const k = f0 < KNOT_HZ[1] ? 0 : 1;
  const t = Math.min(1, Math.max(0, (f0 - KNOT_HZ[k]) / (KNOT_HZ[k + 1] - KNOT_HZ[k])));
  const nyq = Math.min(16000, sr * .45);
  // partials grow with playing level, more so the higher they are (measured; D-Lev's vmod)
  const breath = p.breath > 0 ? p.breath * .42 * Math.min(3, Math.max(-28, 20 * Math.log10(amp + 1e-6) + 9)) : 0;
  for (let i = 0, h = 2; i < 11; i++, h++) {
    const fade = Math.min(1, (nyq - f0 * h) / 2000);
    if (fade <= 0) { out[i] = 0; continue; }
    let base = KNOT_DB[k][i] + t * (KNOT_DB[k + 1][i] - KNOT_DB[k][i]);
    if (p.wave > 0) base += p.wave * (-20 * Math.log10(h) - base); // towards a sawtooth
    const db = base + p[HKEYS[i]] + (h & 1 ? p.odd_db : p.even_db) + (h - 1) * (p.tilt_db + p.vol_bright * (amp - .7) / 2 + breath);
    out[i] = Math.pow(10, Math.min(0, db) / 20) * fade;
  }
  return out;
}

// One sample, with gains interpolated from g0 to g1 by t. sin(h*w) comes from the Chebyshev recurrence.
function oscTick(st, f0, amp, sr, g0, g1, t) {
  st.phase += f0 / sr;
  st.phase -= Math.floor(st.phase);
  const w = 2 * Math.PI * st.phase, c2 = 2 * Math.cos(w);
  let prev = 0, cur = Math.sin(w), y = cur;
  for (let i = 0; i < 11; i++) {
    const next = c2 * cur - prev;
    prev = cur; cur = next;
    y += (g0[i] + (g1[i] - g0[i]) * t) * cur;
  }
  return y * amp;
}

const scratch = new Float64Array(11);
function oscSample(p, st, f0, amp, sr) {
  harmonicGains(p, f0, amp, sr, scratch);
  return oscTick(st, f0, amp, sr, scratch, scratch, 0);
}

class Biquad {
  constructor() { this.b0 = 1; this.b1 = this.b2 = this.a1 = this.a2 = this.z1 = this.z2 = 0; }
  set(lowpass, hz, q, sr) {
    const w = 2 * Math.PI * Math.min(hz, sr * .45) / sr, cs = Math.cos(w), al = Math.sin(w) / (2 * q), a0 = 1 + al;
    if (lowpass) { this.b0 = this.b2 = (1 - cs) / 2 / a0; this.b1 = (1 - cs) / a0; }
    else { this.b0 = al / a0; this.b1 = 0; this.b2 = -al / a0; }
    this.a1 = -2 * cs / a0; this.a2 = (1 - al) / a0;
  }
  tick(x) {
    const y = this.b0 * x + this.z1;
    this.z1 = this.b1 * x - this.a1 * y + this.z2;
    this.z2 = this.b2 * x - this.a2 * y;
    return y;
  }
}

// One accompaniment part of a .song: its own template, played from a rendered curve.
class Backing {
  constructor({ perf, params: p, gain }, sr) {
    this.perf = perf; this.p = p; this.gain = gain; this.sr = sr;
    this.st = { phase: 0 }; this.f0 = perf.f0[0]; this.amp = 0;
    this.g0 = new Float64Array(11); this.g1 = new Float64Array(11);
    this.noise = new Biquad(); this.noise.set(false, p.noise_freq, 1.2, sr);
    this.lp = new Biquad(); this.lp.set(true, p.lp_hz, p.lp_q, sr);
    this.form = Array.from({ length: 8 }, (_, i) => { const b = new Biquad(); b.set(false, p[`f${i + 1}_hz`], p.form_q, sr); return b; });
    this.amt = this.form.map((_, i) => p[`f${i + 1}_amt`]);
  }
  add(L, R, pos, level) {
    const n = L.length, p = this.p, sr = this.sr, q = this.perf, last = q.f0.length - 1;
    const x = pos * 100 / sr, i = Math.min(Math.floor(x), last), j = Math.min(i + 1, last), u = x - i;
    const f1 = q.f0[i] + u * (q.f0[j] - q.f0[i]), a1 = (q.amp[i] + u * (q.amp[j] - q.amp[i])) * (level > 0 ? 1 : 0);
    const oct = Math.pow(2, Math.round(p.octave)), k = this.gain * p.master * level;
    const g0 = harmonicGains(p, this.f0 * oct, this.amp, sr, this.g0), g1 = harmonicGains(p, f1 * oct, a1, sr, this.g1);
    for (let s = 0; s < n; s++) {
      const t = (s + 1) / n, a = this.amp + (a1 - this.amp) * t;
      let y = oscTick(this.st, (this.f0 + (f1 - this.f0) * t) * oct, a, sr, g0, g1, t);
      if (p.noise_on > .5) y += this.noise.tick(Math.random() * 2 - 1) * p.noise_level * a;
      if (p.form_on > .5) {
        let fs = 0;
        for (let m = 0; m < 8; m++) fs += this.amt[m] * this.form[m].tick(y);
        y = .35 * y + fs;
      }
      if (p.lp_on > .5) y = this.lp.tick(y);
      L[s] += y * k;
      if (R) R[s] += y * k;
    }
    this.f0 = f1; this.amp = a1;
  }
}

// An extra finger on the pad. Same template as the main voice; summed in before the shared filters and echo.
class Finger {
  constructor() {
    this.st = { phase: 0 };
    this.f0 = this.inF0 = 440; this.amp = this.inVol = this.amp1 = this.f1 = 0;
    this.g0 = new Float64Array(11); this.g1 = new Float64Array(11);
  }
  begin(p, n, sr, oct) {
    const target = this.inVol * this.inVol;
    if (this.amp < 1e-3 && target > 0) this.f0 = this.inF0;
    this.f1 = this.f0 * Math.pow(this.inF0 / this.f0, 1 - Math.exp(-n / (.025 * sr)));
    this.amp1 = this.amp + (target - this.amp) * (1 - Math.exp(-n / (.045 * sr)));
    if (this.amp1 < 1e-6) this.amp1 = 0;
    if (!this.amp && !this.amp1) return false;
    harmonicGains(p, this.f0 * oct, this.amp, sr, this.g0); harmonicGains(p, this.f1 * oct, this.amp1, sr, this.g1);
    return true;
  }
  tick(t, sr, oct) {
    return oscTick(this.st, (this.f0 + (this.f1 - this.f0) * t) * oct, this.amp + (this.amp1 - this.amp) * t, sr, this.g0, this.g1, t);
  }
  end() { this.f0 = this.f1; this.amp = this.amp1; }
}

if (typeof registerProcessor === 'function') {
  class Wuming extends AudioWorkletProcessor {
    constructor() {
      super();
      this.st = { phase: 0 };
      this.f0 = this.inF0 = 440; this.amp = this.inVol = 0;
      this.perf = null; this.pos = 0; this.blocks = 0;
      this.g0 = new Float64Array(11); this.g1 = new Float64Array(11);
      this.pending = null; this.duck = 1; this.backing = [];
      this.fingers = Array.from({ length: 4 }, () => new Finger()); this.comp = 1;
      this.noise = new Biquad(); this.lp = new Biquad();
      this.form = Array.from({ length: 8 }, () => new Biquad());
      this.echo = [new Float32Array(2 * sampleRate), new Float32Array(2 * sampleRate)];
      this.echoLp = [0, 0]; this.echoPos = 0;
      this.apply(DEFAULTS);
      this.port.onmessage = ({ data: m }) => {
        // a template change can flip filters on/off: do it at the bottom of a short fade
        if (m.params) { if (m.swap && this.amp > 1e-3) this.pending = m.params; else if (this.pending) this.pending = m.params; else this.apply(m.params); }
        if (m.input) {
          const f = m.input.slot ? this.fingers[m.input.slot - 1] : null;
          if (f) { f.inF0 = m.input.f0; f.inVol = m.input.vol; }
          else { this.inF0 = m.input.f0; this.inVol = m.input.vol; }
        }
        if ('perf' in m) {
          this.perf = m.perf; this.inVol = 0;
          for (const f of this.fingers) f.inVol = 0;
          if (!m.keep) { this.pos = 0; this.backing = (m.backing || []).map(b => new Backing(b, sampleRate)); }
        }
      };
    }
    apply(p) {
      this.p = { ...p };
      this.noise.set(false, p.noise_freq, 1.2, sampleRate);
      this.lp.set(true, p.lp_hz, p.lp_q, sampleRate);
      this.form.forEach((b, i) => b.set(false, p[`f${i + 1}_hz`], p.form_q, sampleRate));
      this.amt = this.form.map((_, i) => p[`f${i + 1}_amt`]);
    }
    process(_, outputs) {
      if (this.pending && this.duck === 0) { this.apply(this.pending); this.pending = null; }
      const [L, R] = outputs[0], n = L.length, p = this.p;
      const duck0 = this.duck, duck1 = Math.min(1, Math.max(0, duck0 + (this.pending ? -1 : 1) * n / (.008 * sampleRate)));
      let f0 = this.f0, amp;
      if (this.perf) {
        const total = this.perf.f0.length * sampleRate / 100;
        this.pos = (this.pos + n) % total;
        const x = this.pos * 100 / sampleRate, i = Math.floor(x), j = Math.min(i + 1, this.perf.f0.length - 1), t = x - i;
        f0 = this.perf.f0[i] + t * (this.perf.f0[j] - this.perf.f0[i]);
        amp = this.perf.amp[i] + t * (this.perf.amp[j] - this.perf.amp[i]);
      } else {
        const target = this.inVol * this.inVol;
        if (this.amp < 1e-3 && target > 0) f0 = this.inF0;
        else f0 *= Math.pow(this.inF0 / f0, 1 - Math.exp(-n / (.025 * sampleRate)));
        amp = this.amp + (target - this.amp) * (1 - Math.exp(-n / (.045 * sampleRate)));
        if (amp < 1e-6) amp = 0;
      }
      const oct = Math.pow(2, Math.round(p.octave)), size = this.echo[0].length;
      const delay = Math.floor(p.echo_time * sampleRate), tone = 1 - Math.exp(-2 * Math.PI * p.echo_tone / sampleRate);
      const [eL, eR] = this.echo, lpS = this.echoLp;
      const g0 = harmonicGains(p, this.f0 * oct, this.amp, sampleRate, this.g0), g1 = harmonicGains(p, f0 * oct, amp, sampleRate, this.g1);
      const extra = this.fingers.filter(f => f.begin(p, n, sampleRate, oct));
      // several voices at once get turned down so chords don't slam into the limiter
      let load = Math.min(1, amp * 4), extraAmp = 0;
      for (const f of extra) { load += Math.min(1, f.amp1 * 4); extraAmp += f.amp1; }
      const comp0 = this.comp, comp1 = comp0 + (1 / Math.sqrt(Math.max(1, load)) - comp0) * .05;
      for (let s = 0; s < n; s++) {
        const t = (s + 1) / n, a = this.amp + (amp - this.amp) * t;
        let y = oscTick(this.st, (this.f0 + (f0 - this.f0) * t) * oct, a, sampleRate, g0, g1, t);
        for (const f of extra) y += f.tick(t, sampleRate, oct);
        y *= comp0 + (comp1 - comp0) * t;
        if (p.noise_on > .5) y += this.noise.tick(Math.random() * 2 - 1) * p.noise_level * (a + extraAmp);
        if (p.form_on > .5) {
          let fs = 0;
          for (let i = 0; i < 8; i++) fs += this.amt[i] * this.form[i].tick(y);
          y = .35 * y + fs;
        }
        if (p.lp_on > .5) y = this.lp.tick(y);
        const rd = (this.echoPos - delay + size) % size;
        lpS[0] += tone * (eL[rd] - lpS[0]);
        lpS[1] += tone * (eR[rd] - lpS[1]);
        eL[this.echoPos] = (p.echo_on > .5 ? y : 0) + lpS[1] * p.echo_fb + 1e-20;
        eR[this.echoPos] = lpS[0] * p.echo_fb + 1e-20;
        this.echoPos = (this.echoPos + 1) % size;
        const d = duck0 + (duck1 - duck0) * t;
        L[s] = (y + p.echo_mix * lpS[0]) * d;
        if (R) R[s] = (y + p.echo_mix * lpS[1]) * d;
      }
      if (this.backing.length) {
        // the node's output is scaled by the melody's master later on, so divide it back out
        const level = this.perf ? duck1 / Math.max(p.master, .01) : 0;
        for (const b of this.backing) b.add(L, R, this.pos, level);
        if (!this.perf && this.backing.every(b => b.amp === 0)) this.backing = [];
      }
      this.f0 = f0; this.amp = amp; this.duck = duck1; this.comp = comp1;
      for (const f of extra) f.end();
      if (++this.blocks % 8 === 0) {
        // voices: [sounding Hz, level] per colour slot (fingers, or the parts of a song)
        const voices = [[f0 * oct, amp], ...(this.backing.length
          ? this.backing.map(b => [b.f0 * Math.pow(2, Math.round(b.p.octave)), b.amp])
          : this.fingers.map(f => [f.f0 * oct, f.amp]))];
        this.port.postMessage({ f0, amp, voices });
      }
      return true;
    }
  }
  registerProcessor('wuming', Wuming);
}
