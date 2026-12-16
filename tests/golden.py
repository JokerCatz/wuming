"""Reference dry output, same formula as the auditioned resynthesis (docs/research/spike/resynth.py)."""
import sys, numpy as np
sr = 48000; n = sr * 2; t = np.arange(n) / sr
F = 150 * 2 ** (t * 1.8) * 2 ** (0.02 * np.sin(2 * np.pi * 5.5 * t))
amp = 0.5 + 0.45 * np.sin(2 * np.pi * 0.7 * t)
fk = [320, 395, 495]
db = np.array([[-44,-20,-56,-26,-66,-32,-78,-38,-72,-46,-70],
               [-32,-18,-48,-25,-69,-30,-62,-38,-62,-46,-78],
               [-30,-16,-57,-23,-61,-31,-60,-40,-74,-48,-98]], float)
ph = 2 * np.pi * np.cumsum(F) / sr
y = np.sin(ph)
for h in range(2, 13):
    g = 10 ** (np.interp(F, fk, db[:, h-2]) / 20) * np.clip((16000 - F*h) / 2000, 0, 1)
    y += g * np.sin(h * ph)
np.stack([F, amp, y * amp], 1).astype('<f8').tofile(sys.argv[1])
