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
};

const KNOT_HZ = [320, 395, 495];
const KNOT_DB = [
  [-44, -20, -56, -26, -66, -32, -78, -38, -72, -46, -70],
  [-32, -18, -48, -25, -69, -30, -62, -38, -62, -46, -78],
  [-30, -16, -57, -23, -61, -31, -60, -40, -74, -48, -98],
];

function oscSample(p, st, f0, amp, sr) {
  st.phase += f0 / sr;
  st.phase -= Math.floor(st.phase);
  const w = 2 * Math.PI * st.phase;
  let y = Math.sin(w);
  const k = f0 < KNOT_HZ[1] ? 0 : 1;
  const t = Math.min(1, Math.max(0, (f0 - KNOT_HZ[k]) / (KNOT_HZ[k + 1] - KNOT_HZ[k])));
  const nyq = Math.min(16000, sr * .45);
  for (let i = 0, h = 2; i < 11; i++, h++) {
    let fade = (nyq - f0 * h) / 2000;
    if (fade <= 0) break;
    if (fade > 1) fade = 1;
    let db = KNOT_DB[k][i] + t * (KNOT_DB[k + 1][i] - KNOT_DB[k][i]) + p['h' + h]
      + (h & 1 ? p.odd_db : p.even_db) + (h - 1) * (p.tilt_db + p.vol_bright * (amp - .7) / 2);
    if (db > 0) db = 0;
    y += Math.pow(10, db / 20) * fade * Math.sin(h * w);
  }
  return y * amp;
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

if (typeof registerProcessor === 'function') {
  class Wuming extends AudioWorkletProcessor {
    constructor() {
      super();
      this.st = { phase: 0 };
      this.f0 = this.inF0 = 440; this.amp = this.inVol = 0;
      this.perf = null; this.pos = 0; this.blocks = 0;
      this.noise = new Biquad(); this.lp = new Biquad();
      this.form = Array.from({ length: 8 }, () => new Biquad());
      this.echo = [new Float32Array(2 * sampleRate), new Float32Array(2 * sampleRate)];
      this.echoLp = [0, 0]; this.echoPos = 0;
      this.apply(DEFAULTS);
      this.port.onmessage = ({ data: m }) => {
        if (m.params) this.apply(m.params);
        if (m.input) { this.inF0 = m.input.f0; this.inVol = m.input.vol; }
        if ('perf' in m) { this.perf = m.perf; this.pos = 0; this.inVol = 0; }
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
      const [L, R] = outputs[0], n = L.length, p = this.p;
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
      for (let s = 0; s < n; s++) {
        const t = (s + 1) / n, a = this.amp + (amp - this.amp) * t;
        let y = oscSample(p, this.st, (this.f0 + (f0 - this.f0) * t) * oct, a, sampleRate);
        if (p.noise_on > .5) y += this.noise.tick(Math.random() * 2 - 1) * p.noise_level * a;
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
        L[s] = y + p.echo_mix * lpS[0];
        if (R) R[s] = y + p.echo_mix * lpS[1];
      }
      this.f0 = f0; this.amp = amp;
      if (++this.blocks % 8 === 0) this.port.postMessage({ f0, amp });
      return true;
    }
  }
  registerProcessor('wuming', Wuming);
}
