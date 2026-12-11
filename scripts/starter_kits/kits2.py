# Seven more starter kits: 8-bit Arcade, Sci-Fi / UFO, Cartoon Foley, Horror
# Stingers, Music Box, Kalimba, Sports Arena. Synthesised here (ours) or from
# VCSL / VSCO 2 CE (CC0) and BigSoundBank (CC0). All melodies are original
# (the stadium "Charge!" is a traditional US Army bugle call, public domain).
import json, os, subprocess, numpy as np, soundfile as sf
from scipy.signal import resample_poly, butter, sosfilt
from math import gcd, log2
from yin import yin
SR=48000; OUT='/mnt/user-data/outputs/kits_src'
HERE=os.path.dirname(os.path.abspath(__file__))
REPO={'vsco':'/home/claude/sgossner/vsco-2-ce','vcsl':'/home/claude/sgossner/vcsl'}
rng=np.random.default_rng(11)
def fetch(repo,path,trim=True):
    b=subprocess.run(['git','-C',REPO[repo],'show','HEAD:'+path],capture_output=True,timeout=300).stdout
    open('/tmp/k2.wav','wb').write(b); x,sr=sf.read('/tmp/k2.wav',always_2d=True); x=x.mean(1)
    if sr!=SR: g=gcd(SR,sr); x=resample_poly(x,SR//g,sr//g)
    if trim:
        a=np.argmax(np.abs(x)>np.max(np.abs(x))*0.03); x=x[max(0,a-int(0.003*SR)):]
    return x
def ls(repo,prefix):
    return [n for n in subprocess.run(['git','-C',REPO[repo],'ls-tree','-r','--name-only','HEAD','--',prefix],capture_output=True,text=True).stdout.split('\n') if n]
def norm(y,peak=0.89,maxs=None,fade=0.05):
    y=np.asarray(y,float)
    if maxs: y=y[:int(maxs*SR)]
    y=y/(np.max(np.abs(y))+1e-12)*peak; fo=max(1,min(len(y)//3,int(fade*SR))); y[-fo:]*=np.linspace(1,0,fo); return y.astype(np.float32)
def mix(parts,length):
    y=np.zeros(int(length*SR))
    for t,x,g in parts:
        i=int(t*SR); n=min(len(x),len(y)-i)
        if n>0: y[i:i+n]+=np.asarray(x[:n])*g
    return y
T=lambda d: np.arange(int(d*SR))/SR
hz=lambda m: 440*2**((m-69)/12)
def env(d,a=0.003,r=0.02,decay=None):
    t=T(d); e=np.minimum(1,t/max(a,1e-4))*np.minimum(1,(d-t)/max(r,1e-4))
    if decay: e*=np.exp(-t*decay)
    return np.clip(e,0,1)
def osc(f,d,kind='square',duty=0.5):
    t=T(d); f=np.broadcast_to(np.asarray(f,float),t.shape) if np.ndim(f) else np.full(t.shape,float(f))
    ph=np.cumsum(f)/SR
    if kind=='square': return np.where((ph%1)<duty,1.0,-1.0)
    if kind=='tri': return 2*np.abs(2*(ph%1)-1)-1
    if kind=='saw': return 2*(ph%1)-1
    return np.sin(2*np.pi*ph)
def lp(x,fc,order=2): return sosfilt(butter(order,fc,fs=SR,output='sos'),x)
def hp(x,fc,order=2): return sosfilt(butter(order,fc,'highpass',fs=SR,output='sos'),x)
def bp(x,lo,hi,order=2): return sosfilt(butter(order,[lo,hi],'bandpass',fs=SR,output='sos'),x)
def noise(d): return rng.standard_normal(int(d*SR))
def svf(x,fc,mode='lp',k=1.0):
    # TPT state-variable filter with a per-sample cutoff (sweeps).
    x=np.asarray(x,float); fc=np.broadcast_to(np.asarray(fc,float),x.shape); y=np.zeros_like(x); ic1=ic2=0.0
    g=np.tan(np.pi*np.clip(fc,20,SR*0.45)/SR)
    for i in range(len(x)):
        gi=g[i]; a1=1/(1+gi*(gi+k)); a2=gi*a1; a3=gi*a2
        v3=x[i]-ic2; v1=a1*ic1+a2*v3; v2=ic2+a2*ic1+a3*v3; ic1=2*v1-ic1; ic2=2*v2-ic2
        y[i]=v2 if mode=='lp' else v1
    return y
def crush(x,levels=16,hold=4):
    y=np.round(x*levels)/levels; return np.repeat(y[::hold],hold)[:len(x)]
def notes(seq,kind='square',duty=0.5,gap=0.0,dec=6):
    out=[]; t=0
    for m,d in seq:
        if m: out.append((t,osc(hz(m),d,kind,duty)*env(d,0.002,0.01,dec),1))
        t+=d+gap
    return mix(out,t+0.05)
def room(y,amt=0.12,tail=0.8):
    ir=rng.standard_normal(int(tail*SR))*np.exp(-np.arange(int(tail*SR))/SR*(6/tail))
    w=np.convolve(y,ir)[:len(y)+int(tail*SR)]; w=w/np.max(np.abs(w))*np.max(np.abs(y))
    out=np.zeros(len(w)); out[:len(y)]=y; return out+amt*w
def shift(x,semis): r=2**(semis/12); return np.interp(np.arange(0,len(x)-1,r),np.arange(len(x)),x)
KITS={}
def kit(name,author,url,unmapped=0,**kw): KITS[name]=dict(name=name,author=author,licence='guitar-speech-content-1',sourceLicence='CC0',sourceUrl=url,unmapped=unmapped,tone=kw.get('tone',1.0),wah=0.0,_sounds=[],**{k:v for k,v in kw.items() if k!='tone'})
def fx(kitname,name,y,src='synthesised',maxs=None,fade=0.05,gain=0.8):
    k=KITS[kitname]; n=40+len([s for s in k['_sounds'] if not s['follow']])
    k['_sounds'].append(dict(name=name,y=norm(y,maxs=maxs,fade=fade),lo=n,hi=n,root=n,follow=False,source=src,gain=gain))
def pitched(kitname,items,lo,hi,src,gain=0.8,label=None):
    # items: list of (root_midi_as_played, samples); ranges split at midpoints over lo..hi
    k=KITS[kitname]; items=sorted(items,key=lambda i:i[0])
    for i,(r,y) in enumerate(items):
        a=lo if i==0 else (items[i-1][0]+r)//2+1; b=hi if i==len(items)-1 else (r+items[i+1][0])//2
        nm=(label or kitname)+' '+['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][r%12]+str(r//12-1)
        k['_sounds'].append(dict(name=nm,y=norm(y,fade=0.1),lo=a,hi=b,root=r,follow=True,source=src,gain=gain))

# ---------------- 8-bit Arcade ----------------
kit('8-bit Arcade','Guitar Speech (synthesised)','')
A='8-bit Arcade'
fx(A,'Coin', mix([(0,osc(hz(81),0.07)*0.6,1),(0.07,osc(hz(88),0.5)*env(0.5,0.001,0.05,7)*0.6,1)],0.6))
fx(A,'Jump', osc(np.linspace(hz(62),hz(79),int(0.18*SR)),0.18,'square',0.25)*env(0.18,0.002,0.03))
fx(A,'Power-up', notes([(m,0.045) for m in (60,64,67,72,76,79,84,88,91,96)],'square',0.25,dec=2))
fx(A,'Laser', osc(np.geomspace(1800,180,int(0.25*SR)),0.25,'square',0.5)*env(0.25,0.001,0.03))
fx(A,'Explosion', crush(lp(noise(1.0),2500)*np.exp(-T(1.0)*4.5),12,6))
fx(A,'Ouch', mix([(0,osc(np.geomspace(500,120,int(0.3*SR)),0.3,'square')*env(0.3,0.001,0.03),0.7),(0,crush(noise(0.12)*np.exp(-T(0.12)*25),8,8),0.5)],0.35))
fx(A,'Extra life', notes([(76,0.08),(79,0.08),(83,0.08),(88,0.08),(86,0.08),(91,0.22)],'square',0.5,dec=4))
fx(A,'Game over', notes([(79,0.16),(76,0.16),(72,0.16),(71,0.14),(70,0.14),(69,0.5)],'tri',dec=2.5))
fx(A,'Select', mix([(0,osc(hz(84),0.05,'square',0.25)*env(0.05),1),(0.06,osc(hz(91),0.06,'square',0.25)*env(0.06),1)],0.13))
fx(A,'Level clear', notes([(72,0.1),(76,0.1),(79,0.1),(84,0.2),(None,0.05),(79,0.1),(84,0.5)],'square',0.5,dec=2))
# chiptune lead: pulse wave with delayed vibrato, one root (A4), played across the rest of the neck
lead_t=T(3.0); vib=1+0.006*np.sin(2*np.pi*6*lead_t)*np.clip((lead_t-0.25)/0.3,0,1)
lead=osc(hz(69)*vib,3.0,'square',0.25)*env(3.0,0.004,0.06)*(0.85+0.15*np.exp(-lead_t*3))
pitched(A,[(69-12,lead)],50,88,'synthesised pulse wave',gain=0.55,label='Chip lead')   # root labelled an octave down: plays an octave above the guitar

# ---------------- Sci-Fi / UFO ----------------
kit('Sci-Fi UFO','Guitar Speech (synthesised)','')
S='Sci-Fi UFO'
t=T(2.5); fx(S,'UFO warble', room(np.sin(2*np.pi*np.cumsum(600+250*np.sin(2*np.pi*7*t)+120*np.sin(2*np.pi*0.7*t))/SR)*env(2.5,0.2,0.4)))
t=T(2.2); f=np.geomspace(200,2400,len(t)); sh=sum(np.sin(2*np.pi*np.cumsum(f*k)/SR)/k for k in (1,1.5,2.01))
fx(S,'Beam me up', room(sh*(0.6+0.4*np.sin(2*np.pi*12*t))*env(2.2,0.1,0.3)+0.2*bp(noise(2.2),3000,9000)*env(2.2,0.3,0.3)))
fx(S,'Pew', np.sin(2*np.pi*np.cumsum(np.geomspace(2600,300,int(0.22*SR)))/SR)*env(0.22,0.001,0.04))
fx(S,'Pew pew', mix([(0,np.sin(2*np.pi*np.cumsum(np.geomspace(2600,300,int(0.18*SR)))/SR)*env(0.18,0.001,0.04),1),(0.2,np.sin(2*np.pi*np.cumsum(np.geomspace(2900,350,int(0.18*SR)))/SR)*env(0.18,0.001,0.04),1)],0.42))
tp=[]
for i,m in enumerate((72,76,79,83,86,91,95,98)): tp.append((i*0.06,np.sin(2*np.pi*hz(m)*T(0.5))*env(0.5,0.002,0.05,6),0.6))
fx(S,'Teleport', room(mix(tp+[(0,bp(noise(1.0),4000,12000)*env(1.0,0.4,0.4),0.3)],1.1)))
blips=[]; tt=0
for i in range(9):
    d=rng.choice([0.06,0.09,0.12]); m=rng.choice([72,76,79,81,84,88]); blips.append((tt,np.sin(2*np.pi*hz(m)*T(d))*env(d,0.003,0.01),0.8)); tt+=d+0.03
fx(S,'Robot talk', mix(blips,tt+0.05))
t=T(2.5); hum=sum(np.sin(2*np.pi*f0*t)*g for f0,g in ((60,1),(120,0.6),(180,0.3),(240,0.2)))
fx(S,'Force field', room((hum*(0.7+0.3*np.sin(2*np.pi*3*t))+0.15*bp(noise(2.5),800,2400)*(0.5+0.5*np.sin(2*np.pi*9*t)))*env(2.5,0.15,0.4),0.08))
t=T(2.8); f=np.geomspace(1500,70,len(t)); land=np.sin(2*np.pi*np.cumsum(f*(1+0.02*np.sin(2*np.pi*9*t)))/SR)
fx(S,'Landing', room(land*env(2.8,0.05,0.6)+0.6*lp(noise(2.8),150)*np.clip((t-1.6)/0.4,0,1)*env(2.8,0.01,0.6)))
t=T(1.6); fx(S,'Alarm', np.sign(np.sin(2*np.pi*np.cumsum(700+300*(np.sin(2*np.pi*2.5*t)>0))/SR))*0.6*env(1.6,0.01,0.05))

# ---------------- Cartoon Foley ----------------
kit('Cartoon Foley','Guitar Speech; VCSL (Versilian)','https://github.com/sgossner/VCSL')
C='Cartoon Foley'; VC='Idiophones/Struck Idiophones/'
t=T(0.9); f=220*(1+0.6*np.exp(-t*6)*np.sin(2*np.pi*14*t))*(1+0.8*np.exp(-t*12)); ph=2*np.pi*np.cumsum(f)/SR
fx(C,'Boing',(np.sin(ph)+0.3*np.sin(2*ph))*np.exp(-t*3.5)*np.minimum(1,t/0.004))
fx(C,'Zip', bp(noise(0.28),1,2,1)*0 + np.concatenate([bp(noise(0.035),400+300*i,1200+700*i)*np.hanning(int(0.035*SR)) for i in range(8)]))
wb=fetch('vcsl',VC+'Woodblock/wood_click_ff.wav')
fx(C,'Bonk', mix([(0,shift(wb,-9),1.0),(0,np.sin(2*np.pi*np.cumsum(np.geomspace(180,60,int(0.25*SR)))/SR)*np.exp(-T(0.25)*14),0.8)],0.5), 'VCSL woodblock + synth')
n=noise(0.5); fx(C,'Splat', mix([(0,lp(n,900)*np.exp(-T(0.5)*9),1),(0.03,bp(noise(0.3),1500,5000)*np.exp(-T(0.3)*18),0.5)],0.6))
tip=[(i*0.16, shift(wb,[0,4,0,7,0,4,9,12][i])*0.5,1) for i in range(8)]
fx(C,'Tiptoe', mix(tip,1.4), 'VCSL woodblock')
t=T(0.8); fx(C,'Slide up', np.sin(2*np.pi*np.cumsum(700*(3)**(t/0.8))/SR)*env(0.8,0.03,0.08))
t=T(0.9); fx(C,'Slide down', np.sin(2*np.pi*np.cumsum(2100*(1/3.5)**(t/0.9))/SR)*env(0.9,0.03,0.08))
fx(C,'Pop', mix([(0,np.sin(2*np.pi*np.cumsum(np.geomspace(1400,350,int(0.06*SR)))/SR)*env(0.06,0.0005,0.02),1),(0,hp(noise(0.01),3000),0.5)],0.12))
t=T(0.5); honk=sum(np.sign(np.sin(2*np.pi*f0*t))*g for f0,g in ((392,1),(415,0.7)))
fx(C,'Honk honk', mix([(0,lp(honk[:int(0.22*SR)],2500)*env(0.22,0.01,0.03),1),(0.3,lp(honk[:int(0.3*SR)],2500)*env(0.3,0.01,0.05),1)],0.65))
fx(C,'Swish', bp(noise(0.35),800,3500)*np.sin(np.pi*T(0.35)/0.35)**2)
runs=[(i*0.07, shift(wb,(i%2)*5)*0.6,1) for i in range(12)]
fx(C,'Run away', mix(runs+[(0.85,np.sin(2*np.pi*np.cumsum(700*(3)**(T(0.6)/0.6))/SR)*env(0.6,0.02,0.08),0.7)],1.5), 'VCSL woodblock + synth')
fx(C,'Wobble', fetch('vcsl',VC+'Flexatone/flexatone_fast.wav'), 'VCSL flexatone', maxs=1.8)

# ---------------- Horror Stingers ----------------
kit('Horror Stingers','Guitar Speech; VCSL and VSCO 2 CE (Versilian)','https://github.com/sgossner/VCSL')
H='Horror Stingers'
fx(H,'Bowed cymbal', fetch('vcsl',VC+'Suspended Cymbal 1/susCymb1_bow_17.wav'), 'VCSL bowed cymbal', maxs=4.0, fade=0.6)
fx(H,'Gong scrape', fetch('vcsl',VC+'Gong 1/gong_scrape_mf.wav'), 'VCSL gong scrape', maxs=4.0, fade=0.6)
piano=lambda n: fetch('vsco','Keys/Upright Nr1/'+n)
pf=[n.split('/')[-1] for n in ls('vsco','Keys/Upright Nr1') if n.endswith('.wav') and '_f_' in n]
low=[n for n in pf if n.startswith('UR1_C1_') or n.startswith('UR1_D#1_') or n.startswith('UR1_F#1_')][:3]
stab=[(0,piano(n),0.8) for n in low]+[(0,fetch('vcsl','Idiophones/Struck Idiophones/Clash Cymbals 1/cymbal_crash1_ff2.wav'),0.5)]
fx(H,'Stinger', room(mix(stab,3.0),0.25,1.5), 'VSCO upright piano cluster + VCSL crash', maxs=3.5, fade=0.8)
t=T(4.0); drone=sum(osc(f0*(1+0.003*np.sin(2*np.pi*0.2*t+k)),4.0,'saw') for k,f0 in enumerate((55,55.4,82.6,110.7)))
fx(H,'Drone', svf(drone,300+250*np.sin(2*np.pi*0.25*T(4.0))**2,'lp',0.7)*env(4.0,0.8,1.0), maxs=4.0)
beat=[]
for i in range(4):
    for o,g in ((0,1),(0.22,0.7)):
        tt=i*0.85+o; beat.append((tt,np.sin(2*np.pi*np.cumsum(np.geomspace(70,40,int(0.18*SR)))/SR)*np.exp(-T(0.18)*20),g))
fx(H,'Heartbeat', mix(beat,3.6))
# creak: friction pulses through resonances, irregular rate
pulses=np.zeros(int(1.8*SR)); pos=0.0; t0=0
while pos<1.7:
    rate=35+30*np.sin(pos*3)+10*rng.standard_normal(); pulses[int(pos*SR)]=1+0.3*rng.standard_normal(); pos+=1/max(rate,8)
cr=sum(bp(pulses,f0*0.97,f0*1.03) for f0 in (420,980,1630))
fx(H,'Creak', cr*env(1.8,0.1,0.3))
gl=lambda n: fetch('vcsl','Idiophones/Struck Idiophones/Glockenspiel/'+n)
mb=[(i*0.42, shift(gl('glock_soft_C6_01.wav'),s)*0.6*(1-i*0.06),1) for i,s in enumerate((0,-1,3,-2,0,-6))]
y=mix(mb,3.4); y=np.interp(np.arange(0,len(y)-1,0.94+0.03*np.sin(np.arange(0,len(y)-1)/SR*1.3)) if False else np.arange(0,len(y)-1),np.arange(len(y)),y)
fx(H,'Creepy music box', room(shift(y,-0.4),0.3,1.2), 'VCSL glockenspiel, detuned', maxs=3.8, fade=0.6)
t=T(3.0); fx(H,'Wind whisper', svf(noise(3.0),700+900*np.sin(2*np.pi*0.35*t)**2,'bp',0.25)*env(3.0,0.8,0.8))
t=T(1.2); scream=osc(hz(81)*(1+0.03*np.sin(2*np.pi*7*t))*np.geomspace(1,1.3,len(t)),1.2,'saw')
fx(H,'Violin shriek', room(hp(lp(scream,5000),900)*env(1.2,0.01,0.2),0.2,0.8))

# ---------------- Music Box (glockenspiel, two octaves up) ----------------
kit('Music Box','VCSL glockenspiel (Versilian)','https://github.com/sgossner/VCSL',unmapped=1,letRing=True)
items=[]
for n in ('glock_medium_G4_01.wav','glock_medium_C5_01.wav','glock_medium_G5_01.wav','glock_medium_C6_01.wav','glock_medium_G6_01.wav','glock_medium_C7_01.wav'):
    x=fetch('vcsl','Idiophones/Struck Idiophones/Glockenspiel/'+n)[:int(2.5*SR)]
    nm=n.split('_')[2]; base={'C':0,'G':7}[nm[0]]; m=(int(nm[1])+1)*12+base+12   # C3 = middle C naming -> +12
    items.append((m-24,x))   # plays two octaves above the guitar
pitched('Music Box',items,40,88,'VCSL glockenspiel',label='Bell')

# ---------------- Kalimba (real sample on almost every note) ----------------
kit('Kalimba','VCSL Kenyan kalimba / mbira (Versilian)','https://github.com/sgossner/VCSL',unmapped=1,letRing=True)
NOTE={'C':0,'C#':1,'D':2,'D#':3,'E':4,'F':5,'F#':6,'G':7,'G#':8,'A':9,'A#':10,'B':11}
seen={}
for n in ls('vcsl','Idiophones/Plucked Idiophones/Kalimba, Kenya') if ls('vcsl','Idiophones/Plucked Idiophones/Kalimba, Kenya') else [x for x in ls('vcsl','Idiophones') if 'Kalimba, Kenya' in x]:
    f=n.split('/')[-1]
    if not f.endswith('vl3_rr2.wav'): continue
    p=f.split('_')[3]; m=(int(p[-1])+1)*12+NOTE[p[:-1]]+12
    if m not in seen: seen[m]=n
items=[(m,fetch('vcsl',n)[:int(2.5*SR)]) for m,n in sorted(seen.items())]
pitched('Kalimba',items,40,88,'VCSL kalimba')

# ---------------- Sports Arena ----------------
kit('Sports Arena','Guitar Speech; VSCO 2 CE organ (Simon Dalzell / Versilian); VCSL; BigSoundBank','https://github.com/sgossner/VSCO-2-CE')
P='Sports Arena'
org={}
for n in ls('vsco','Keys/Organ/Loud'):
    f=n.split('/')[-1]
    if f.startswith('Rode_Man3Open_'): org[int(f.split('_')[-1][:2])]=n
organ=[]
for k,n in sorted(org.items()):
    x=fetch('vsco',n)[:int(3.0*SR)]; d=yin(x); organ.append((d,x,k))
off=35   # manual key 1 = C2 (checked by spectrum: key 25 = 261 Hz); YIN octave-jumps on these pipes
O={k+off:x for d,x,k in organ}
def org_note(m,d):
    r=min(O,key=lambda r:abs(r-m)); x=shift(O[r],m-r)[:int(d*SR)]; e=np.ones(len(x)); f=min(len(x)//2,int(0.04*SR)); e[-f:]=np.linspace(1,0,f); return x*e
charge=[(67,0.13),(72,0.13),(76,0.13),(79,0.32),(76,0.13),(79,0.7)]   # traditional bugle call
tt=0; parts=[]
for m,d in charge: parts.append((tt,org_note(m,d*0.92),1)); parts.append((tt,org_note(m-12,d*0.92),0.5)); tt+=d
fx(P,'Charge!', room(mix(parts,tt+0.1),0.1,1.0), 'VSCO organ, traditional bugle call', fade=0.3)
t=T(1.6); horn=sum(osc(f0*(1+0.004*k),1.6,'saw') for k,f0 in enumerate((233.1,293.7,349.2,466.2)))
fx(P,'Air horn', lp(horn,3200)*env(1.6,0.02,0.15)*(1+0.05*np.sin(2*np.pi*5*t)))
t=T(2.0); buzz=sum(osc(f0,2.0,'square') for f0 in (110,138.6,164.8))
fx(P,'End buzzer', lp(buzz,2800)*env(2.0,0.01,0.05))
fx(P,'Ref whistle', fetch('vcsl','Aerophones/Edge-blown Aerophones/Ball Whistle/Main_BallWhistle_Long-001.wav'), 'VCSL ball whistle', maxs=1.6)
ap,sr0=sf.read(os.path.join(HERE,'sources','bigsoundbank','applause_2479.wav'),always_2d=True); ap=ap.mean(1)
fx(P,'Crowd cheer', ap, 'BigSoundBank #2479 (CC0)', maxs=5.0, fade=0.8)
clap=fetch('vcsl','Idiophones/Struck Idiophones/Claps/Clap_rr1.wav'); cl2=fetch('vcsl','Idiophones/Struck Idiophones/Claps/Clap_rr2.wav') if any('Clap_rr2' in n for n in ls('vcsl','Idiophones/Struck Idiophones/Claps')) else clap
pat=[0,0.3,0.75,0.95,1.15]   # clap clap, clap-clap-clap
fx(P,'Clap clap', mix([(p,(clap if i%2==0 else cl2),1) for i,p in enumerate(pat)],1.6), 'VCSL claps')
sn=[n for n in ls('vcsl','Membranophones/Struck Membranophones/Snare Drum, Modern 1') if 'HitSN_v5_rr1' in n][0]
bd=[n for n in ls('vcsl','Membranophones') if ('Bass Drum' in n or 'Kick' in n) and n.endswith('.wav')]
s=fetch('vcsl',sn); kick=fetch('vcsl',bd[len(bd)//2]) if bd else np.sin(2*np.pi*np.cumsum(np.geomspace(120,45,int(0.4*SR)))/SR)*np.exp(-T(0.4)*8)
dl=[(0,kick,1),(0.25,s,0.8),(0.5,kick,1),(0.625,s,0.6),(0.75,s,0.8),(1.0,kick,1),(1.0,s,0.9)]
fx(P,'Drumline', mix(dl,1.8), 'VCSL drums')
t=T(2.4); dd=[(i*0.4,org_note(m,0.33),1) for i,m in enumerate((72,72,72,74,76))]
fx(P,'Da-da-da-dum', room(mix(dd,2.4),0.1,1.0), 'VSCO organ', fade=0.3)
pitched(P,[(m,O[m][:int(3.0*SR)]) for m in sorted(O) if 50<=m<=88],50,88,'VSCO 2 CE organ',gain=0.6,label='Organ')

# ---------------- write ----------------
spec=json.load(open(OUT+'/spec.json'))
spec=[k for k in spec if k['name'] not in KITS]
for name,k in KITS.items():
    d=OUT+'/'+name.replace(' ','_').replace('/','_'); os.makedirs(d,exist_ok=True)
    out=[]
    for i,s in enumerate(k.pop('_sounds')):
        f='%s/%02d.wav'%(d,i); sf.write(f,s.pop('y'),SR,subtype='FLOAT'); s['file']=os.path.relpath(f,OUT); out.append(s)
    k['sounds']=out; spec.append(k)
    print('%-16s %2d sounds  fx %s'%(name,len(out),', '.join(s['name'] for s in out if not s['follow'])))
json.dump(spec,open(OUT+'/spec.json','w'),indent=1)
