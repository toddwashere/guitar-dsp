# Streaming simulation: run Basic Pitch every HOP samples on the last 2 s of
# audio ("now" at the window's end) and keep, for each allowed delay L, only the
# frames the model could have produced by then. Notes start when an onset peaks.
import os, sys, json, time, numpy as np, soundfile as sf, onnxruntime as ort
from scipy.signal import resample_poly
from basic_pitch import ICASSP_2022_MODEL_PATH
import basic_pitch.constants as C
P=os.path.join(os.path.dirname(str(ICASSP_2022_MODEL_PATH)),'nmp.onnx')
S=ort.InferenceSession(P, providers=['CPUExecutionProvider']); IN=S.get_inputs()[0].name
names=[o.name for o in S.get_outputs()]   # :2 note, :1 onset, :0 contour (order varies) -> identify by shape/name
NW=C.AUDIO_N_SAMPLES; FPS=C.ANNOTATIONS_FPS; HOPF=2; HOP=HOPF*C.FFT_HOP   # 2 frames = 23 ms
LATS=[0,1,2,4,8]
def run(x22):
    n=len(x22); T=int(n/C.FFT_HOP)+1
    onset={L:np.zeros((T,88),np.float32) for L in LATS}; note={L:np.zeros((T,88),np.float32) for L in LATS}
    buf=np.concatenate([np.zeros(NW,np.float32),x22.astype(np.float32)])
    for end in range(HOP, n+1, HOP):
        w=buf[end:end+NW][None,:,None]   # x[end-NW .. end): the last 2 s up to "now"
        out=S.run(None,{IN:w}); d={nm:o[0] for nm,o in zip(names,out)}
        on=d['StatefulPartitionedCall:2']; nt=d['StatefulPartitionedCall:1']
        last=int(end/C.FFT_HOP)          # frame index of "now"
        nf=on.shape[0]                    # 172 frames cover the window; frame nf-1 ~ now
        for L in LATS:
            for k in range(HOPF):         # frames newly committable at this step
                f=last-L-k; src=nf-1-L-k
                if 0<=f<T and 0<=src<nf: onset[L][f]=on[src]; note[L][f]=nt[src]
    return onset,note
def notes_from(onset,note,L,thr=0.5,nthr=0.3):
    ev=[]; T=onset.shape[0]
    for f in range(1,T-1):
        for p in range(88):
            o=onset[f,p]
            if o>thr and o>=onset[f-1,p] and o>onset[f+1,p] and note[f,p]>nthr:
                midi=p+21
                if 40<=midi<=88: ev.append(((f+1+L)/FPS + HOP/C.AUDIO_SAMPLE_RATE, midi))   # decided after peak frame + delay
    return sorted(ev)
if __name__=='__main__':
    takes=sys.argv[1:] or ['one_ringing','final_countdown_chords','fast_fingerpicking_bm','nothing_else_matters','karma_police']
    res={}
    for f in takes:
        x,sr=sf.read(f+'.wav'); x=resample_poly(x,147,320)   # 48k -> 22.05k
        t0=time.time(); on,nt=run(x); el=time.time()-t0
        res[f]={str(L):notes_from(on[L],nt[L],L) for L in LATS}
        np.savez_compressed('bpraw_'+f+'.npz',**{'on%d'%L:on[L] for L in LATS},**{'nt%d'%L:nt[L] for L in LATS})
        print('%-24s %.0fs audio, %d model runs in %.0fs'%(f,len(x)/22050,len(x)//HOP,el),flush=True)
    json.dump(res,open('bp_stream_'+'_'.join(t[:4] for t in takes)+'.json','w'))
