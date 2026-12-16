import re, sys
src = open(sys.argv[1]).read()
blk = src.split('var preParams = []param_t {')[1].split('\n}')[0]
P = [(int(t,16), l.strip()) for t,l in re.findall(r'\{0x([0-9a-f]+), "(....)"', blk)]
def dec(name):
    b = []
    for w in open(f'{sys.argv[2]}/{name}.dlp').read().split():
        b += list(int(w,16).to_bytes(4,'little'))
    out = []
    for i,(t,l) in enumerate(P[:81]):
        v = b[i]
        if t >> 4 in (0xa,0xc,0xd,0xf) and v > 127: v -= 256
        if t in (0x70,0x71): v = round(27.5*2**(v/24))
        out.append(v)
    return out
for n in sys.argv[3].split(','):
    p = dec(n)
    g = lambda a,b: ' '.join(f'{P[i][1]}={p[i]}' for i in range(a,b))
    print(f'== {n}\n osc  ', g(0,21), '\n noise', g(21,34), '\n reson', g(34,41))
    F = [(41,42),(43,44),(45,46),(55,56),(57,58),(59,60),(62,63),(64,65)]
    print(' form ', '  '.join(f'{p[a]}Hz@{p[b]}' for a,b in F), ' reso', [p[i] for i in (53,54,61,68)])
