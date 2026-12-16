#!/usr/bin/env python3
"""Extract a performance (pitch + volume curve) from a recording of one melodic line.

usage: .venv/bin/python tools/extract.py input.(mp4|wav|mp3...) perf/name [--lo 230] [--hi 900]
writes perf/name.perf and perf/name.wav (the original audio, for A/B in the app).
--lo/--hi bound the melody in Hz; raise --lo to keep the tracker off a bass accompaniment.
"""
import argparse, subprocess, numpy as np
from scipy.io import wavfile
from scipy import signal as sg
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('input'); ap.add_argument('out')
ap.add_argument('--lo', type=float, default=230); ap.add_argument('--hi', type=float, default=900)
a = ap.parse_args()
wav = a.out + '.wav'
subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', a.input, '-vn', '-ac', '2', '-ar', '48000', '-c:a', 'pcm_s16le', wav], check=True)
sr, x = wavfile.read(wav); m = x.astype(float).mean(1) / 32768
H, NF = 480, 16384
nfr = len(m) // H
bins = np.arange(NF // 2 + 1) * sr / NF
def spectra(N):
    w = sg.get_window('hann', N); pad = np.pad(m, (N // 2, N // 2))
    for i in range(nfr):
        yield i, np.abs(np.fft.rfft(pad[i*H:i*H+N] * w, NF)) / w.sum() * 2
cands = a.lo * 2 ** (np.arange(int(np.log2(a.hi / a.lo) * 120)) / 120)
S = np.zeros((nfr, len(cands)), np.float32)
for i, X in spectra(4096):
    L = np.clip(20 * np.log10(X + 1e-9) + 75, 0, None)
    at = lambda k: np.interp(k * cands, bins, L)
    S[i] = at(1) + .5 * at(2) + .3 * at(3) - .5 * at(1.5)
idx = np.arange(len(cands))
C = np.minimum(np.abs(idx[:, None] - idx[None]) * .25, 14)
D = S[0].copy(); B = np.zeros(S.shape, np.int16)
for i in range(1, nfr):
    M = D[None] - C; B[i] = M.argmax(1); D = S[i] + M[idx, B[i]]
p = np.zeros(nfr, int); p[-1] = D.argmax()
for i in range(nfr - 1, 0, -1): p[i-1] = B[i, p[i]]
f0 = cands[p].copy(); amp = np.zeros(nfr)
for i, X in spectra(2048):          # shorter window, so vibrato survives
    k = int(round(f0[i] * NF / sr)); j = k - 10 + X[k-10:k+11].argmax()
    l, c, r = np.log(X[j-1:j+2] + 1e-12); den = l - 2*c + r
    f0[i] = (j + (.5 * (l - r) / den if den else 0)) * sr / NF; amp[i] = X[j]
f0 = sg.medfilt(f0, 3); amp = sg.medfilt(amp, 5)
amp /= max(amp.max(), 1e-9)
amp[amp < 10 ** (-45 / 20)] = 0
with open(a.out + '.perf', 'w') as f:
    f.write('theremin-perf 1 100\n')
    for h, v in zip(f0, amp): f.write(f'{h:.3f} {v:.5f}\n')
print(f'{a.out}.perf: {nfr/100:.1f} s')
