"""Fast-lane reference (chord + single note), tuned on Todd's test takes 2026-12-02.
Expected on those takes: slow + fast takes follow Bm → G → D → A (with brief Em
blips while changing chords: open strings ring); 00.09.32 reads Mary Had a Little
Lamb as G#4 F#4 E4 F#4 G#4 G#4 G#4 …

Reference implementation of the fast lane, mirrored 1:1 by the Swift code.
Chord: 8192-pt Hann FFT every 2048 samples (48 kHz) → 12-bin chroma (70–1600 Hz,
sqrt magnitude) + bass chroma (70–260 Hz) → smoothed (alpha) → cosine vs
overtone-aware major/minor templates (+ beta * bass[root]) → margin + hold.
Gate: frame RMS within 30 dB of the recent loudest frame and above -75 dBFS.
Note: YIN on a 4096 window (≥ 70 Hz), confidence threshold."""
import numpy as np
from scipy.io import wavfile
import warnings; warnings.filterwarnings('ignore')
NOTES=['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
P=dict(n_fft=8192,hop=2048,alpha=0.4,hold=2,thresh=0.45,beta=0.25,margin=0.04,harm=6,decay=0.7,rootb=0.5,
       gate_rel_db=30.0,gate_abs_db=-75.0,peak_decay_db_per_s=6.0)

def templates():
    names,T=[],[]
    for root in range(12):
        for suf,ivs in (('',[0,4,7]),('m',[0,3,7])):
            v=np.zeros(12)
            for iv in ivs:
                for h in range(1,P['harm']+1):
                    v[(root+iv+int(round(12*np.log2(h))))%12]+=P['decay']**(h-1)
            v[root]+=P['rootb']; names.append(NOTES[root]+suf); T.append(v)
    T=np.array(T); T-=T.mean(1,keepdims=True); T/=np.linalg.norm(T,axis=1,keepdims=True)
    return names,T

def chord_stream(x,sr):
    n,hop=P['n_fft'],P['hop']; win=np.hanning(n); f=np.fft.rfftfreq(n,1/sr)
    full=(f>=70)&(f<=1600); bass=(f>=70)&(f<=260)
    pcf=np.mod(np.round(69+12*np.log2(f[full]/440)).astype(int),12)
    pcb=np.mod(np.round(69+12*np.log2(f[bass]/440)).astype(int),12)
    names,T=templates(); roots=np.array([NOTES.index(k.rstrip('m')) for k in names])
    sm=np.zeros(12); sb=np.zeros(12); cur=None; cand=None; cn=0; peak_db=-120; out=[]
    dt=hop/sr
    for s in range(0,len(x)-n,hop):
        seg=x[s:s+n]; m=np.abs(np.fft.rfft(seg*win))
        a=P['alpha']
        sm=(1-a)*sm+a*np.bincount(pcf,weights=np.sqrt(m[full]),minlength=12)
        sb=(1-a)*sb+a*np.bincount(pcb,weights=m[bass],minlength=12)
        rms_db=10*np.log10(np.mean(seg[-hop:]**2)+1e-12)
        peak_db=max(rms_db, peak_db-P['peak_decay_db_per_s']*dt)
        lab=None
        if rms_db>P['gate_abs_db'] and rms_db>peak_db-P['gate_rel_db']:
            v=sm-sm.mean(); v/=np.linalg.norm(v)+1e-9; b=sb/(sb.max()+1e-12)
            sc=T@v+P['beta']*b[roots]; j=int(np.argmax(sc))
            if sc[j]>=P['thresh']:
                lab=names[j]
                if cur is not None and lab!=cur and sc[j]-sc[names.index(cur)]<P['margin']: lab=cur
        if lab is None or lab==cur: cand,cn=None,0
        elif lab==cand:
            cn+=1
            if cn>=P['hold']: cur,cand,cn=lab,None,0
        else: cand,cn=lab,1
        out.append(((s+n)/sr,cur))   # time = end of the analysis window
    return out

def yin(seg,sr,fmin=70,fmax=1200,thr=0.15):
    W=len(seg)//2; tmax=int(sr/fmin); tmin=int(sr/fmax)
    d=np.array([np.sum((seg[:W]-seg[t:t+W])**2) for t in range(tmax+1)])
    cmnd=np.ones_like(d); cs=np.cumsum(d[1:]); cmnd[1:]=d[1:]*np.arange(1,len(d))/np.maximum(cs,1e-12)
    for t in range(tmin,tmax):
        if cmnd[t]<thr:
            while t+1<tmax and cmnd[t+1]<cmnd[t]: t+=1
            a,b,c=cmnd[t-1],cmnd[t],cmnd[t+1]; den=a-2*b+c
            tt=t+(0.5*(a-c)/den if den!=0 else 0)
            return sr/tt, 1-b
    return None,0

def yin_best(seg,sr,fmin=70,fmax=1200):
    """Best (lowest) YIN dip anywhere in range: (frequency, cmnd). Used as a last resort."""
    W=len(seg)//2; tmax=int(sr/fmin); tmin=int(sr/fmax)
    d=np.array([np.sum((seg[:W]-seg[t:t+W])**2) for t in range(tmax+1)])
    c=np.ones_like(d); cs=np.cumsum(d[1:]); c[1:]=d[1:]*np.arange(1,len(d))/np.maximum(cs,1e-12)
    j=tmin+int(np.argmin(c[tmin:tmax])); return sr/j, c[j]

def note_name(f):
    m=69+12*np.log2(f/440); r=int(round(m)); return f"{NOTES[r%12]}{r//12-1}", (m-r)*100

# ---------------------------------------------------------------------------
# Tab: note onsets + fingering (mirrors FastLane.trackOnset and Fretboard.place)
# Onset = spectral-flux PEAK on the newest 2048 samples (Hann, log1p(100*|X|),
# 70–5000 Hz), > 2 × median(last 16) + 10, ≥ 2 frames after the previous onset,
# decided one frame late. A pending onset becomes a note at the first confident
# YIN pitch within 3 frames. Expected on 00.09.32: G#4 F#4 E4 F#4 G#4 G#4 G#4 …
def note_events(x, sr, k=2.0, floor=10.0, min_gap=2, window=16, with_brightness=False):
    n,hop=P['n_fft'],P['hop']; sw=np.hanning(2048); f=np.fft.rfftfreq(2048,1/sr); band=(f>=70)&(f<=5000)
    prev=None; fl=[]; times=[]; gates=[]; lv=[]; hl=[]; last=-99; pending=None; peak=-120; events=[]
    W8=np.hanning(n); f8=np.fft.rfftfreq(n,1/sr); lo_band=(f8>70)&(f8<500); hi_band=(f8>1000)&(f8<5000)
    last_midi=None; last_t=-1e9; recent=[]
    for i,s in enumerate(range(0,len(x)-n,hop)):
        seg=x[s:s+n]; short=seg[-2048:]
        m=np.log1p(100*np.abs(np.fft.rfft(short*sw))[band])
        lvl=10*np.log10(np.mean(short**2)+1e-12); lv.append(lvl); peak=max(lvl,peak-P['peak_decay_db_per_s']*hop/sr)
        sp=np.abs(np.fft.rfft(seg*W8)); hl.append(sp[hi_band].sum()/(sp[lo_band].sum()+1e-9))   # brightness
        gate=lvl>P['gate_abs_db'] and lvl>peak-P['gate_rel_db']
        fl.append(0.0 if prev is None else float(np.sum(np.maximum(0,m-prev)))); prev=m
        times.append((s+n)/sr); gates.append(gate)
        if i>=2:
            c=fl[i-1]; med=np.median(fl[max(0,i-1-window):i-1])
            if gates[i-1] and c>fl[i-2] and c>=fl[i] and c>med*k+floor and (i-1)-last>=min_gap:
                j=i-1; last=j; quiet=lv[max(0,j-3):j]
                rise=max(lv[j],lv[i])-min(quiet) if quiet else 99   # attack vs quietest of 3 frames before
                pending=(j,times[j],rise,c/(med+1e-9),hl[j])
        midi=None
        if gate:
            fq,_=yin(seg[-4096:].astype(np.float64),sr)
            # Fast picking: the 4096 window may still hold the previous note; for a
            # pending onset, also try the newest 2048 samples.
            if fq is None and pending: fq,_=yin(seg[-2048:].astype(np.float64),sr)
            # Low strings: a new low note picked while the last one still rings is two
            # pitches at once, so YIN rarely gets under 0.15 (the 0D81 low riff lost 10
            # picks). On the pick's last chance, take the best YIN dip if it's a new low
            # note (< 250 Hz, cmnd < 0.5) from a dark, strong, rising attack. Strums are
            # bright (high/low band ratio 3–22 vs 0.8–2.8 for a single low pick).
            if fq is None and pending and i-pending[0]>=3 and pending[4]<3 and pending[2]>=4 and pending[3]>=13:
                fb,cb=yin_best(seg[-4096:].astype(np.float64),sr)
                if cb<0.5 and fb<250 and int(round(69+12*np.log2(fb/440)))!=last_midi: fq=fb
            if fq: midi=int(round(69+12*np.log2(fq/440)))
        if pending:
            if midi is not None:
                # A real pick makes the level jump; a 2nd flux bump from one pluck doesn't.
                # Mary take: real notes rose >= 5.9 dB, phantom repeats <= 2.7 dB.
                rep_=midi==last_midi
                ok=(pending[2]>=4.0 and pending[1]-last_t>=0.15) if rep_ else pending[2]>=0.0
                if ok: events.append((pending[1],midi,pending[4]) if with_brightness else (pending[1],midi)); last_midi=midi; last_t=pending[1]; recent.append(midi)
                pending=None
            elif i-pending[0]>3: pending=None
    return events

OPEN=[40,45,50,55,59,64]   # standard tuning, low E -> high e
class Fretboard:
    """Stay in a 4-fret hand window; open strings free in open position; small cost for
    string jumps; tie-break toward low frets. Mirrors Fretboard.place in ChordShapes.swift."""
    def __init__(s): s.hand=0; s.last=None
    def place(s,midi):
        best=None; lo=max(1,s.hand); hi=lo+3
        for st in range(6):
            f=midi-OPEN[st]
            if f<0 or f>17: continue
            c=(0 if s.hand<=2 else 1.5) if f==0 else max(0,lo-f)+max(0,f-hi)
            if s.last is not None: c+=0.3*abs(st-s.last)
            c+=0.02*f
            if best is None or c<best[2]: best=(st,f,c)
        if best is None: return None
        st,f,_=best
        if f>0:
            if f<lo: s.hand=f
            elif f>hi: s.hand=f-3
        s.last=st; return st,f

def chord_styles(chords, notes, end, window=1.0, need=3, held=1.5, rate=1.0, lead=0.45):
    """How the tab shows each committed chord [(name, start)] given note events [(t, midi)]:
    'shape' (strummed), 'name' (held ≥ 1.5 s under picking) or 'hidden' (a picked note's
    overtones, not a chord). Mirrors TabStaffView.chordStyles."""
    nt=np.array([n[0] for n in notes]); out=[]
    count=lambda a,b: int(((nt>=a)&(nt<=b)).sum()) if len(nt) else 0
    for i,(name,t) in enumerate(chords):
        nxt=chords[i+1][1] if i+1<len(chords) else end
        busy=count(t-window, min(nxt,t+window))>=need
        span=nxt-t+lead
        picked=count(t-lead, nxt)>=max(2, int(np.ceil(rate*span)))
        out.append('shape' if not (busy or picked) else ('name' if nxt-t>=held else 'hidden'))
    return out

def fix_octave_slips(events):
    """YIN slips by octaves now and then (an E3 inside a 12th-fret riff). A slip is a
    lone note far (10+ semitones) from BOTH neighbours while those neighbours are close
    to each other; it moves by octaves toward them. A real move down the neck is followed
    by more low notes, so it's left alone. End notes need a 12+ leap from their one
    neighbour. Mirrors Take.fixingOctaveSlips; runs on finished takes (it needs the
    next note)."""
    out=list(events)
    for i,(t,m) in enumerate(out):
        nb=[out[k][1] for k in (i-1,i+1) if 0<=k<len(out)]
        if not nb: continue
        if len(nb)==2 and abs(nb[0]-nb[1])>9: continue
        far=all(abs(m-n)>=(10 if len(nb)==2 else 12) for n in nb)
        if not far: continue
        target=sum(nb)/len(nb)
        best=min((m+12*k for k in (-2,-1,1,2)), key=lambda c: abs(c-target))
        if abs(best-target)<=7: out[i]=(t,best)
    return out

# Whole-take fingering (mirrors Fretboard.bestFingering in ChordShapes.swift): used for
# saved takes, where the next notes are known too.
def best_fingering(notes):
    """notes: [(time, midi)] -> [(string, fret)] minimising hand movement over the whole take.
    State = (string, fret, anchor): anchor is the hand position (last fretted fret)."""
    layers=[]  # list of dict state->(cost, backptr)
    prev=None
    for i,(t,m) in enumerate(notes):
        opts=[(st,m-o) for st,o in enumerate(OPEN) if 0<=m-o<=17]; cur={}
        if not opts: layers.append({}); continue
        dt=notes[i][0]-notes[i-1][0] if i else 9
        for s,f in opts:
            unary=0.005*f+0.1*max(0,f-15)
            if prev is None or not prev:
                anchor=f if f>0 else 0
                cur[(s,f,anchor)]=(unary+0.05*f,None); continue   # start low if nothing says otherwise
            for (ps,pf,pa),(pc,_) in prev.items():
                if f==0:
                    # open string: easy in open position, awkward high up the neck
                    move=0.05 if pa<=4 else 1.2; anchor=pa
                else:
                    lo=pa if pa>0 else 1
                    d=0 if lo<=f<=lo+3 else (lo-f if f<lo else f-(lo+3))
                    move=((0.02*abs(f-pf) if pf>0 else 0)+0.015*(f-lo)) if d==0 else 1.0+0.4*d   # inside the window: the step from the last note, plus a little for stretching from the window start
                    if d and dt>1.5: move*=0.6     # shifting is easier with time to do it
                    # shifting down: the note becomes the bottom of the window;
                    # shifting up: the note becomes the top (the live Fretboard does the same)
                    anchor=pa if d==0 else (f if f<lo else f-3)
                cost=pc+unary+move+0.12*abs(s-ps)
                key=(s,f,anchor)
                if key not in cur or cost<cur[key][0]: cur[key]=(cost,(ps,pf,pa))
        layers.append(cur); prev=cur
    # backtrack
    out=[None]*len(notes); state=None
    for i in range(len(layers)-1,-1,-1):
        L=layers[i]
        if not L: continue
        if state is None or state not in L: state=min(L,key=lambda k:L[k][0])
        out[i]=(state[0],state[1]); state=L[state][1]
    return out

def ascii_tab(notes, limit=24):
    names=['E','A','D','G','B','e']; fb=Fretboard(); cols=[fb.place(p) for _,p in notes[:limit]]
    return '\n'.join(names[st]+'|'+''.join((f"{c[1]:-<3}" if c and c[0]==st else '---') for c in cols) for st in range(5,-1,-1))

def segs(stream):
    out=[]
    for t,l in stream:
        if not out or out[-1][0]!=l: out.append([l,t])
    return ' | '.join(f"{l or '-'} {t:.1f}" for l,t in out)

if __name__=='__main__':
    import os, sys
    # Usage: python3 fastlane_reference.py [folder-with-takes]
    # Defaults to apps/ios/test-results/Recordings (Todd's 2026-12-02 test takes).
    here=os.path.dirname(os.path.abspath(__file__))
    folder=sys.argv[1] if len(sys.argv)>1 else os.path.join(here,'..','test-results','Recordings')
    D=os.path.join(folder,"Take 2026-12-02 ")
    for f,l in [("00.06.40.wav","slow"),("00.08.22.wav","fast"),("00.11.06.wav","sing")]:
        sr,x=wavfile.read(D+f); x=x.astype(np.float32)/32768   # RAW level, no boost
        print(f"{l}: peak {20*np.log10(np.abs(x).max()):.1f} dBFS")
        print("   ",segs(chord_stream(x,sr)))
    sr,x=wavfile.read(D+"00.09.32.wav"); x=x.astype(np.float32)/32768
    notes=[]; hop=1024
    for s in range(0,len(x)-4096,hop):
        seg=x[s:s+4096]
        if 10*np.log10(np.mean(seg**2)+1e-12) < 20*np.log10(np.abs(x).max())-35: notes.append(None); continue
        fq,conf=yin(seg.astype(np.float64),sr)
        notes.append(note_name(fq)[0] if fq else None)
    # collapse, keep notes lasting >= 4 hops (~85 ms)
    out=[]; 
    for i,nn in enumerate(notes):
        if not out or out[-1][0]!=nn: out.append([nn,i,i])
        out[-1][2]=i
    print("riff:", ' '.join(f"{nn}" for nn,a,b in out if nn and b-a>=3))
    ev=note_events(x,sr)
    print(f"riff note onsets ({len(ev)}):", ' '.join(note_name(440*2**((p-69)/12))[0] for _,p in ev))
    print(ascii_tab(ev))
