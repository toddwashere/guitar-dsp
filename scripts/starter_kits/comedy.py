# Comedy Tour + Slide Whistle starter kits. VCSL/VSCO (CC0) one-shots plus
# sounds synthesised here (ours outright). Appends to kits_src/spec.json.
import json, os, subprocess, numpy as np, soundfile as sf
from scipy.signal import resample_poly, butter, sosfilt
from math import gcd
SR=48000; OUT='/mnt/user-data/outputs/kits_src'
REPO={'vsco':'/home/claude/sgossner/vsco-2-ce','vcsl':'/home/claude/sgossner/vcsl'}
rng=np.random.default_rng(7)
def fetch(repo,path):
    b=subprocess.run(['git','-C',REPO[repo],'show','HEAD:'+path],capture_output=True,timeout=300).stdout
    open('/tmp/c.wav','wb').write(b); x,sr=sf.read('/tmp/c.wav',always_2d=True); x=x.mean(1)
    if sr!=SR: g=gcd(SR,sr); x=resample_poly(x,SR//g,sr//g)
    a=np.argmax(np.abs(x)>np.max(np.abs(x))*0.03); return x[max(0,a-int(0.003*SR)):]
def norm(y,peak=0.89,maxs=None,fade=0.05):
    if maxs: y=y[:int(maxs*SR)]
    y=y/np.max(np.abs(y))*peak; fo=min(len(y)//3,int(fade*SR)); y[-fo:]*=np.linspace(1,0,fo); return y.astype(np.float32)
def mix(parts,length):
    y=np.zeros(int(length*SR))
    for t,x,g in parts:
        i=int(t*SR); n=min(len(x),len(y)-i); y[i:i+n]+=x[:n]*g
    return y
VC='Idiophones/Struck Idiophones/'; MB='Membranophones/Struck Membranophones/'
def whistle(f0,f1,dur,curve='log',vib=0.0):
    n=int(dur*SR); t=np.arange(n)/SR
    if curve=='log': f=f0*(f1/f0)**(t/dur)
    else: f=np.full(n,f0)
    f=f*(1+vib*np.sin(2*np.pi*5.5*t))
    ph=2*np.pi*np.cumsum(f)/SR
    tone=np.sin(ph)+0.06*np.sin(2*ph)+0.02*np.sin(3*ph)
    noise=rng.standard_normal(n); sos=butter(2,[1500,6000],'bandpass',fs=SR,output='sos')
    y=tone+0.05*sosfilt(sos,noise)
    env=np.minimum(1,t/0.03)*np.minimum(1,(dur-t)/0.08); return y*env
def boing(dur=0.9):
    n=int(dur*SR); t=np.arange(n)/SR
    f=220*(1+0.6*np.exp(-t*6)*np.sin(2*np.pi*14*t))*(1+0.8*np.exp(-t*12))
    ph=2*np.pi*np.cumsum(f)/SR
    return (np.sin(ph)+0.3*np.sin(2*ph))*np.exp(-t*3.5)*np.minimum(1,t/0.004)
def sad_trombone():
    # Four falling notes from one VSCO tenor trombone sustain; the last one wobbles.
    x=fetch('vsco','Brass/Tenor Trombone/sus/tenortbn_sus_F3_v2_1.wav')   # sounds F4 (C3=middle C naming)
    out=[]; t=0
    for semis,dur in ((-7,0.42),(-8,0.42),(-9,0.42),(-10,1.4)):
        r=2**(semis/12); idx=np.arange(0,len(x)-2,r); seg=np.interp(idx,np.arange(len(x)),x)[:int(dur*SR)]
        if semis==-10:   # wobbly last note: vibrato by varying the read rate
            n=len(seg); tt=np.arange(n)/SR; rate=r*(1+0.025*np.sin(2*np.pi*6*tt)*np.minimum(1,tt/0.3))
            pos=np.cumsum(rate); pos=pos[pos<len(x)-2]; seg=np.interp(pos,np.arange(len(x)),x)
        # plunger wah per note: low-pass opens then closes
        n=len(seg); tt=np.arange(n)/SR; env=np.sin(np.pi*np.minimum(1,tt/(n/SR)))**0.6
        y=np.zeros(n); ic1=ic2=0.0; k=0.6
        for i in range(n):   # TPT state-variable low-pass, cutoff swept per sample (plunger)
            g=np.tan(np.pi*(350+2600*env[i])/SR); a1=1/(1+g*(g+k)); a2=g*a1; a3=g*a2
            v3=seg[i]-ic2; v1=a1*ic1+a2*v3; v2=ic2+a2*ic1+a3*v3; ic1=2*v1-ic1; ic2=2*v2-ic2; y[i]=v2
        f=int(0.03*SR); y[:f]*=np.linspace(0,1,f); y[-f:]*=np.linspace(1,0,f)
        out.append((t,y,1.0)); t+=dur*0.97
    return mix(out,t+0.1)
SND=[]   # (name, note, samples, source)
def add(name,y,src,maxs=None): SND.append((name,norm(y,maxs=maxs),src))
add('Ba-dum-tss', mix([(0,fetch('vcsl',MB+'Snare Drum, Modern 1/Snare2_HitSN_v5_rr1_Mid.wav'),0.8),
                      (0.16,fetch('vcsl',MB+'Tom 1/Stick/TomH_HitS_v3_rr1_Mid.wav'),0.9),
                      (0.42,fetch('vcsl',VC+'Suspended Cymbal 1/susCymb1_hit_f1.wav'),0.8)],2.2), 'VCSL snare + tom + suspended cymbal')
add('Drumroll + crash', mix([(0,fetch('vcsl',MB+'Snare Drum, Modern 1/Snare2_rollSN_v4_rr1_Mid.wav')[:int(1.6*SR)],0.7),
                            (1.6,fetch('vcsl',VC+'Clash Cymbals 1/cymbal_crash1_ff2.wav'),1.0)],3.6), 'VCSL snare roll + clash cymbals')
add('Sad trombone', sad_trombone(), 'VSCO 2 CE tenor trombone, reshaped')
add('Slide up', whistle(700,2100,0.7), 'synthesised')
add('Slide down', whistle(2100,600,0.9), 'synthesised')
add('Boing', boing(), 'synthesised')
add('Wobble', fetch('vcsl',VC+'Flexatone/flexatone_fast.wav'), 'VCSL flexatone', maxs=2.0)
add('Slap', fetch('vcsl',VC+'Slapstick/slapstick_rr1.wav'), 'VCSL slapstick', maxs=1.0)
add('Gong', fetch('vcsl',VC+'Gong 1/gong_f.wav'), 'VCSL gong', maxs=3.0)
add('Crash', fetch('vcsl',VC+'Clash Cymbals 1/cymbal_crash1_ff2.wav'), 'VCSL clash cymbals', maxs=2.5)
add('Knock knock', mix([(0,fetch('vcsl',VC+'Woodblock/wood_click_f_rr1.wav'),1),(0.22,fetch('vcsl',VC+'Woodblock/wood_click_f_rr2.wav'),1)],0.8), 'VCSL woodblock')
add('Ref whistle', fetch('vcsl','Aerophones/Edge-blown Aerophones/Ball Whistle/Main_BallWhistle_Short-001.wav'), 'VCSL ball whistle', maxs=1.5)
add('Clang', fetch('vcsl',VC+'Anvil/'+subprocess.run(['git','-C',REPO['vcsl'],'ls-tree','--name-only','HEAD','--',VC+'Anvil/'],capture_output=True,text=True).stdout.split('\n')[0].split('/')[-1]), 'VCSL anvil', maxs=1.5)
spec=json.load(open(OUT+'/spec.json'))
spec=[k for k in spec if k['name'] not in ('Comedy Tour','Slide Whistle')]
d=OUT+'/Comedy_Tour'; os.makedirs(d,exist_ok=True); sounds=[]
for i,(name,y,src) in enumerate(SND):
    f='%s/%02d.wav'%(d,i); sf.write(f,y,SR,subtype='FLOAT'); n=40+i   # low E string, open to 12th fret
    sounds.append(dict(file=os.path.relpath(f,OUT),name=name,lo=n,hi=n,root=n,follow=False,source=src,gain=0.8))
    print('Comedy Tour', name, n, '%.2fs'%(len(y)/SR))
spec.append(dict(name='Comedy Tour',author='Guitar Speak; VCSL and VSCO 2 CE (Versilian)',licence='CC0',
                 sourceUrl='https://github.com/sgossner/VCSL',unmapped=0,tone=1.0,wah=0.0,sounds=sounds))
# Slide Whistle: one long whistle, labelled two octaves down so the guitar plays it up high.
d=OUT+'/Slide_Whistle'; os.makedirs(d,exist_ok=True)
y=norm(whistle(1046.5,1046.5,5.0,curve='flat'),peak=0.7,fade=0.1); sf.write(d+'/00.wav',y,SR,subtype='FLOAT')
spec.append(dict(name='Slide Whistle',author='Guitar Speak (synthesised)',licence='CC0',sourceUrl='',unmapped=1,tone=1.0,wah=0.0,glide=True,
                 sounds=[dict(file='Slide_Whistle/00.wav',name='Whistle',lo=40,hi=88,root=60,follow=True,source='synthesised C6, played 2 octaves above the guitar',gain=0.8)]))
json.dump(spec,open(OUT+'/spec.json','w'),indent=1); print('spec kits:',[k['name'] for k in spec])
