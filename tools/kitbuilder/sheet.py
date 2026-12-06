import os, subprocess, sys, numpy as np, matplotlib
matplotlib.use("Agg"); import matplotlib.pyplot as plt
from scipy import signal
from gs_kits.paths import OUT as _OUT, TMP as _TMP
D=os.path.join(_OUT, "demos"); files=sorted(f for f in os.listdir(D) if f.endswith(".mp3"))
sel=[f for f in files if (sys.argv[1] if len(sys.argv)>1 else "") in f]
part=int(sys.argv[2]) if len(sys.argv)>2 else 0
sel=sel[part*21:(part+1)*21]
fig,axs=plt.subplots(7,3,figsize=(15,16))
for ax,f in zip(axs.flat,sel):
    raw=subprocess.run(["ffmpeg","-loglevel","error","-i",os.path.join(D,f),"-f","f32le","-ac","1","-ar","22050","-"],capture_output=True).stdout
    x=np.frombuffer(raw,np.float32)
    fq,t,S=signal.spectrogram(x,22050,nperseg=1024,noverlap=768)
    ax.pcolormesh(t,fq,10*np.log10(S+1e-10),vmin=-100,vmax=-20,shading="auto",cmap="magma")
    ax.set_ylim(0,8000); ax.set_title(f[:-4],fontsize=9); ax.tick_params(labelsize=6)
    env=np.sqrt(np.convolve(x**2,np.ones(441)/441,"same"))
    ax2=ax.twinx(); ax2.plot(np.arange(len(x))/22050,20*np.log10(env+1e-6),color="cyan",lw=0.5); ax2.set_ylim(-80,0); ax2.tick_params(labelsize=5)
for ax in axs.flat[len(sel):]: ax.axis("off")
plt.tight_layout(); out=os.path.join(_TMP, f"sheet{part}.png"); plt.savefig(out,dpi=60); print(out)
