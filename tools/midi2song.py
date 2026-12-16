#!/usr/bin/env python3
"""Convert one monophonic MIDI track to a .song file.  Needs: pip install mido

usage: midi2song.py in.mid out.song --track 1 --title 天鵝 --tempo 67 [--from BEAT] [--to BEAT]
"""
import argparse, mido
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('input'); ap.add_argument('output')
ap.add_argument('--track', type=int, required=True)
ap.add_argument('--title', required=True); ap.add_argument('--tempo', type=float, required=True)
ap.add_argument('--from', dest='start', type=float, default=0)
ap.add_argument('--to', dest='end', type=float, default=1e9)
a = ap.parse_args()
m = mido.MidiFile(a.input, clip=True)
t, on, notes = 0, {}, []
for e in m.tracks[a.track]:
    t += e.time
    if e.type == 'note_on' and e.velocity:
        on[e.note] = t
    elif e.type in ('note_off', 'note_on') and e.note in on:
        s = on.pop(e.note); notes.append((s / m.ticks_per_beat, t / m.ticks_per_beat, e.note))
notes = sorted(n for n in notes if a.start <= n[0] < a.end)
names = 'C C# D D# E F F# G G# A A# B'.split()
out = [f'title {a.title}', f'tempo {a.tempo:g}']
for i, (s, e, k) in enumerate(notes):
    nxt = notes[i + 1][0] if i + 1 < len(notes) else e
    gap = nxt - e
    dur = (nxt - s) if gap < 0.2 else e - s      # short gaps are articulation: play legato
    out.append(f'{names[k % 12]}{k // 12 - 1} {dur:.3g}')
    if gap >= 0.2:
        out.append(f'R {gap:.3g}')
open(a.output, 'w').write('\n'.join(out) + '\n')
print(f'{a.output}: {len(notes)} notes')
