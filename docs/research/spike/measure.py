import sys, numpy as np
from scipy.io import wavfile
from scipy import signal as sg
d=sys.argv[1]
sr,x=wavfile.read(d+'/a.wav'); x=x.astype(float)/32768; m=x.mean(1)
z=np.load(d+'/track.npz'); f0,A=z['f0'],z['A']; H=480
N=4096; NF=16384; w=sg.get_window('hann',N); pad=np.pad(m,(N//2,N//2))
rows=[];env=[]
for i in range(len(f0)):
    if 20*np.log10(A[i]+1e-9)<-16: continue
    seg=f0[max(i-6,0):i+7]
    if seg.max()/seg.min()>1.03: continue
    X=np.abs(np.fft.rfft(pad[i*H:i*H+N]*w,NF))/w.sum()*2
    r=[]
    for h in range(1,21):
        k=int(round(f0[i]*h*NF/sr)); v=X[k-3-h//2:k+4+h//2].max()
        r.append(20*np.log10(v/A[i]+1e-9)); env.append((f0[i]*h,r[-1]))
    rows.append([f0[i]]+r)
R=np.array(rows); print('frames',len(R))
for lo,hi in [(280,360),(360,430),(430,560)]:
    s=R[(R[:,0]>=lo)&(R[:,0]<hi)]
    print(f'f0 {lo}-{hi} n={len(s)}  H2..H12 dB:',np.round(np.median(s[:,2:13],0)).astype(int))
env=np.array(env)
e=np.geomspace(280,9000,26)
for a,b in zip(e,e[1:]):
    s=env[(env[:,0]>=a)&(env[:,0]<b),1]
    if len(s)>15: print(f'{np.sqrt(a*b):6.0f}Hz {np.median(s):6.1f} dB')
print('vibrato')
for a,b in [(66.8,69.3),(70.6,73.3),(53.0,54.1),(105.0,106.0),(106.6,108.2)]:
    s=1200*np.log2(f0[int(a*100):int(b*100)]); t=np.arange(len(s)); s=s-np.polyval(np.polyfit(t,s,2),t)
    F=np.abs(np.fft.rfft(s*np.hanning(len(s)),2048)); fr=np.fft.rfftfreq(2048,.01); k=(fr>3.5)&(fr<9)
    rate=fr[k][F[k].argmax()]; u=np.pi*rate*N/sr; att=abs(np.sinc(u/np.pi)/(1-(u/np.pi)**2))
    print(f'  {a}-{b}s rate {rate:.1f}Hz  depth +-{np.sqrt(2)*s.std()/att:.0f} cents (window-corrected, approx)')
print('tail')
for t0 in np.arange(107.6,110.5,.15):
    s=m[int(t0*sr):int((t0+.15)*sr)]
    if len(s): print(f'  {t0:.2f}s {10*np.log10((s**2).mean()+1e-12):6.1f}')
b,a=sg.butter(4,[350,3000],'band',fs=sr)
for t0,t1 in [(67,69),(71,73)]:
    L,Rr=[sg.lfilter(b,a,x[int(t0*sr):int(t1*sr),c]) for c in (0,1)]
    S=L-Rr;M=L+Rr
    print(f'stereo {t0}-{t1}: corr {np.corrcoef(L,Rr)[0,1]:.3f}  side/mid {10*np.log10((S**2).mean()/(M**2).mean()):.1f} dB')
