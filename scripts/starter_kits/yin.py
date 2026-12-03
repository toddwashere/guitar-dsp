import json, numpy as np, soundfile as sf
from math import log2
SR=48000; OUT='/mnt/user-data/outputs/kits_src'
def yin(x, fmin=40, fmax=1500, W=2048):
    n=len(x); est=[]
    for s in range(int(0.15*SR), min(n-2*W, int(1.5*SR)), W//2):
        f=x[s:s+2*W]
        if np.sqrt(np.mean(f**2))<0.01: continue
        tmax=int(SR/fmin); tmin=int(SR/fmax)
        d=np.array([np.sum((f[:W]-f[t:t+W])**2) for t in range(tmax+1)])
        cm=d.copy(); cm[1:]=d[1:]*np.arange(1,tmax+1)/np.maximum(np.cumsum(d[1:]),1e-12); cm[0]=1
        t=None
        for k in range(tmin,tmax):
            if cm[k]<0.15:
                while k+1<tmax and cm[k+1]<cm[k]: k+=1
                t=k; break
        if t is None: t=tmin+np.argmin(cm[tmin:tmax])
        # parabolic
        if 0<t<tmax:
            a,b,c=cm[t-1],cm[t],cm[t+1]; t=t+0.5*(a-c)/(a-2*b+c+1e-12)
        est.append(69+12*log2(SR/t/440))
    return float(np.median(est)) if est else None
