import sys, subprocess, os, numpy as np
from scipy.io import wavfile
from scipy import signal as sg
d=sys.argv[1]; T0,T1=48.5,74.6
sr,x=wavfile.read(d+'/a.wav'); x=x.astype(float)/32768; m=x.mean(1)
z=np.load(d+'/track.npz'); c0=z['f0']; H=480
i0,i1=int(T0*100),int(T1*100)
# refine f0/level with a shorter window so vibrato survives
N=2048; NF=16384; w=sg.get_window('hann',N); pad=np.pad(m,(N//2,N//2))
f0=[];A=[]
for i in range(i0,i1):
    X=np.abs(np.fft.rfft(pad[i*H:i*H+N]*w,NF))/w.sum()*2
    k=int(round(c0[i]*NF/sr)); j=k-10+X[k-10:k+11].argmax()
    a,b,c=np.log(X[j-1:j+2]+1e-12); f0.append((j+.5*(a-c)/(a-2*b+c))*sr/NF); A.append(X[j])
f0=sg.medfilt(f0,3); A=sg.medfilt(A,5)
n=(i1-i0)*H; t=np.arange(n)/sr; tf=np.arange(i1-i0)*H/sr
F=np.interp(t,tf,f0); amp=np.interp(t,tf,A)
b,a=sg.butter(2,25,fs=sr); amp=np.maximum(sg.filtfilt(b,a,amp),0)
amp*=np.clip(t/.05,0,1)*np.clip((t[-1]-t)/.6,0,1)
# measured harmonic levels (dB re fundamental), three pitch bands
fk=[320,395,495]
db=np.array([[-44,-20,-56,-26,-66,-32,-78,-38,-72,-46,-70],
             [-32,-18,-48,-25,-69,-30,-62,-38,-62,-46,-78],
             [-30,-16,-57,-23,-61,-31,-60,-40,-74,-48,-98]],float)
ph=2*np.pi*np.cumsum(F)/sr
y=np.sin(ph)
for h in range(2,13):
    g=10**(np.interp(F,fk,db[:,h-2])/20)*np.clip((16000-F*h)/2000,0,1)
    y+=g*np.sin(h*ph)
y*=amp
dry=np.stack([y,y],1)
tail=np.zeros((int(2.5*sr),2)); dry=np.concatenate([dry,tail])
def reverb(s,rt=1.9,wet=.38):
    L=int(rt*sr); rng=np.random.default_rng(7)
    ir=rng.standard_normal((L,2))*np.exp(-6.9*np.arange(L)/L)[:,None]
    bb,aa=sg.butter(2,[200,4500],'band',fs=sr); ir=sg.lfilter(bb,aa,ir,axis=0)
    ir=np.concatenate([np.zeros((int(.028*sr),2)),ir]); ir/=np.sqrt((ir**2).sum(0))
    r=np.stack([sg.fftconvolve(s[:,c],ir[:,c])[:len(s)] for c in (0,1)],1)
    return s*(1-wet)+r*wet
def echo(s,dt=.36,fb=.34,mix=.28):
    D=int(dt*sr); out=s.copy(); tap=s.copy(); bb,aa=sg.butter(1,2600,fs=sr)
    for k in range(1,7):
        tap=sg.lfilter(bb,aa,tap,axis=0)[:, ::-1] if k>1 else sg.lfilter(bb,aa,tap,axis=0)
        g=mix*fb**(k-1); p=np.zeros_like(s); p[k*D:]=tap[:-k*D]
        p[:,k%2]*=.45; out+=g*p
    return out
os.makedirs(d+'/out',exist_ok=True)
def save(name,s):
    tmp=d+'/out/tmp.wav'; wavfile.write(tmp,sr,(s/np.abs(s).max()*.7*32767).astype(np.int16))
    subprocess.run(['ffmpeg','-loglevel','error','-y','-i',tmp,'-af','loudnorm=I=-20:TP=-2','-ar','48000',f'{d}/out/{name}.wav'],check=True); os.remove(tmp)
save('0-original',x[int(T0*sr):int(T1*sr)])
save('1-dry',dry)
save('2-reverb',reverb(dry))
save('3-echo-reverb',reverb(echo(dry)))
