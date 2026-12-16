import sys, numpy as np, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy.io import wavfile
from scipy import signal as sg
d=sys.argv[1]
sr,x=wavfile.read(d+'/a.wav'); x=x.astype(float)/32768; m=x.mean(1)
N=4096; H=480; NF=16384
pad=np.pad(m,(N//2,N//2)); nfr=len(m)//H
w=sg.get_window('hann',N)
cands=230*2**(np.arange(0,int(np.log2(900/230)*120))/120)
S=np.zeros((nfr,len(cands)),np.float32); E=np.zeros(nfr)
bins=np.arange(NF//2+1)*sr/NF
for i in range(nfr):
    X=np.abs(np.fft.rfft(pad[i*H:i*H+N]*w,NF))/w.sum()*2
    L=np.clip(20*np.log10(X+1e-9)+75,0,None)
    s=np.interp(cands,bins,L)+.5*np.interp(2*cands,bins,L)+.3*np.interp(3*cands,bins,L)-.5*np.interp(1.5*cands,bins,L)
    S[i]=s
# viterbi
pen=.25; D=S[0].copy(); B=np.zeros(S.shape,np.int16); idx=np.arange(len(cands))
C=np.minimum(np.abs(idx[:,None]-idx[None])*pen,14)
for i in range(1,nfr):
    M=D[None]-C; B[i]=M.argmax(1); D=S[i]+M[idx,B[i]]
p=np.zeros(nfr,int); p[-1]=D.argmax()
for i in range(nfr-1,0,-1): p[i-1]=B[i,p[i]]
f0=cands[p].copy(); A=np.zeros(nfr)
for i in range(nfr):
    X=np.abs(np.fft.rfft(pad[i*H:i*H+N]*w,NF))/w.sum()*2
    k=int(round(f0[i]*NF/sr)); r=slice(k-8,k+9); j=k-8+X[r].argmax()
    a,b,c=np.log(X[j-1:j+2]+1e-12); dl=.5*(a-c)/(a-2*b+c)
    f0[i]=(j+dl)*sr/NF; A[i]=X[j]
np.savez(d+'/track.npz',f0=f0,A=A,hop=H/sr)
t=np.arange(nfr)*H/sr
fig,ax=plt.subplots(2,1,figsize=(18,7),sharex=True)
f,tt,Z=sg.spectrogram(m,sr,nperseg=4096,noverlap=3072)
k=f<1200; ax[0].pcolormesh(tt,f[k],10*np.log10(Z[k]+1e-14),vmin=-110,cmap='gray_r')
ax[0].plot(t,f0,'r',lw=.6); ax[1].plot(t,20*np.log10(A+1e-9)); ax[1].set_ylim(-60,0)
plt.tight_layout(); plt.savefig(d+'/track.png',dpi=90)
