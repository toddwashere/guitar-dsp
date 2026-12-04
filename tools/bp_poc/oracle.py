import librosa, numpy as np, soundfile as sf, sys, json
def onsets(x,sr):
    o=librosa.onset.onset_strength(y=x,sr=sr,hop_length=256,aggregate=np.median,fmax=8000,lag=2,max_size=3)
    t=librosa.onset.onset_detect(onset_envelope=o,sr=sr,hop_length=256,units='time',backtrack=True,delta=0.12,wait=4)
    return t
NOTE=['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
def new_note(x,sr,t):
    # CQT: 3 bins per semitone from E1; compare mean magnitude 150..20 ms before vs 30..180 ms after
    i=int(t*sr); a=x[max(0,i-int(0.25*sr)):i+int(0.25*sr)]
    C=np.abs(librosa.cqt(a,sr=sr,hop_length=256,fmin=librosa.midi_to_hz(28),n_bins=68*3,bins_per_octave=36))
    fr=librosa.frames_to_time(np.arange(C.shape[1]),sr=sr,hop_length=256)-0.25
    B=C[:,(fr>-0.15)&(fr<-0.02)].mean(1); A=C[:,(fr>0.03)&(fr<0.18)].mean(1)
    D=np.maximum(0,A-B); D=D.reshape(-1,3).max(1)        # per semitone, midi 28..95
    sal=np.zeros(len(D))
    for n in range(len(D)):
        s=0
        for h,st in enumerate([0,12,19,24,28,31,34,36]):  # harmonics 1..8 in semitones
            if n+st<len(D): s+=0.85**h*D[n+st]
        sal[n]=s
    lo=40-28; hi=88-28
    best=lo+np.argmax(sal[lo:hi+1])
    # octave: prefer lower if its odd harmonics (1,3,5) grew too
    if best-12>=lo:
        n=best-12; odd=D[n]+(D[n+19] if n+19<len(D) else 0)+(D[n+28] if n+28<len(D) else 0)
        if odd>0.5*D[best] and sal[n]>0.6*sal[best]: best=n
    return best+28, float(D.sum()/(A.sum()+1e-9))
if __name__=='__main__':
    out={}
    for f in ('one_ringing','final_countdown_chords','fast_fingerpicking_bm','nothing_else_matters','karma_police'):
        x,sr=sf.read(f+'.wav'); t=onsets(x,sr)
        notes=[(float(tt),int(new_note(x,sr,tt)[0]),float(new_note(x,sr,tt)[1])) for tt in t]
        out[f]=notes
        print(f, len(t),'plucks;', 'notes:', ' '.join(NOTE[n%12]+str(n//12-1) for _,n,_ in notes[:40]))
    json.dump(out,open('oracle.json','w'))
