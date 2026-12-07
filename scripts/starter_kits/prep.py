import json, os, subprocess, re, numpy as np, soundfile as sf
from scipy.signal import resample_poly
from math import gcd, log2
SR=48000
OUT='/mnt/user-data/outputs/kits_src'
REPO={'vsco':'/home/claude/sgossner/vsco-2-ce','vcsl':'/home/claude/sgossner/vcsl'}
NOTE={'C':0,'C#':1,'D':2,'D#':3,'E':4,'F':5,'F#':6,'G':7,'G#':8,'A':9,'A#':10,'B':11}
def midi_of(name):
    m=re.search(r'_([A-G]#?)(-?\d)(?:_|\.)', name)
    return (int(m.group(2))+1)*12+NOTE[m.group(1)] if m else None
def fetch(repo, path):
    b=subprocess.run(['git','-C',REPO[repo],'show','HEAD:'+path],capture_output=True,timeout=300).stdout
    tmp='/tmp/kp.wav'; open(tmp,'wb').write(b)
    x,sr=sf.read(tmp,always_2d=True); x=x.mean(axis=1)
    if sr!=SR:
        g=gcd(SR,sr); x=resample_poly(x,SR//g,sr//g)
    return x.astype(np.float32)
def detect_pitch(x):
    # median of autocorrelation pitch over a few frames in the steady part
    n=len(x); seg=x[int(n*0.2):int(n*0.2)+SR] if n>SR//2 else x
    est=[]
    for s in range(0, max(1,len(seg)-4096), 2048):
        f=seg[s:s+4096]*np.hanning(4096)
        if np.max(np.abs(f))<1e-3: continue
        ac=np.fft.irfft(np.abs(np.fft.rfft(f,8192))**2)[:4096]
        lo,hi=int(SR/1400),int(SR/40)
        k=lo+np.argmax(ac[lo:hi])
        if ac[k]>0.3*ac[0]: est.append(SR/k)
    if not est: return None
    hz=float(np.median(est)); return 69+12*log2(hz/440)
def trim(x, maxs, follow):
    pk=np.max(np.abs(x)); 
    if pk<1e-4: return None
    a=np.argmax(np.abs(x)>pk*0.05); a=max(0,a-int(0.004*SR))
    above=np.where(np.abs(x)>pk*0.01)[0]; b=min(len(x),above[-1]+int(0.05*SR))
    y=x[a:b][:int(maxs*SR)].copy()
    y*=0.89/pk
    fi=int(0.002*SR); y[:fi]*=np.linspace(0,1,fi)
    fo=min(len(y)//3,int(0.08*SR)); y[-fo:]*=np.linspace(1,0,fo)
    return y
KITS=[
 dict(name='Harmon Trumpet', repo='vsco', author='Versilian Studios (VSCO 2 CE)', url='https://github.com/sgossner/VSCO-2-CE',
      unmapped=0, follow=True, maxs=2.0, tone=0.45, glob=('Brass/Trumpet/harmonM-sus/','_v3_rr1.wav')),
 dict(name='Wah-Wah Voice', repo='vsco', author='Versilian Studios (VSCO 2 CE)', url='https://github.com/sgossner/VSCO-2-CE',
      unmapped=1, follow=True, maxs=2.0, tone=0.7, wah=1.0, full=True, gain=0.8, glob=('Brass/Tenor Trombone/sus/','_v2_1.wav')),
 dict(name='Trombone', repo='vsco', author='Versilian Studios (VSCO 2 CE)', url='https://github.com/sgossner/VSCO-2-CE',
      unmapped=0, follow=True, maxs=2.0, tone=0.75, glob=('Brass/OldTrombone/Vibrato/','_v1_1.wav')),
 dict(name='Harmonica', repo='vcsl', author='Versilian Community Sample Library (VCSL)', url='https://github.com/sgossner/VCSL',
      unmapped=0, follow=True, maxs=2.0, tone=0.8, glob=('Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/Sustains/Vib/','.wav')),
 dict(name='Party Hits', repo='vcsl', author='Versilian Community Sample Library (VCSL)', url='https://github.com/sgossner/VCSL',
      unmapped=0, follow=False, maxs=2.0, files=[
        ('Clap','Idiophones/Struck Idiophones/Claps/Clap_rr1.wav'),
        ('Cowbell','Idiophones/Struck Idiophones/Cowbells/Cowbell1_Hit_v3_rr1_Mid.wav'),
        ('Vibraslap','Idiophones/Struck Idiophones/Vibraslap/Legacy/vibraslap_rr1.wav'),
        ('Train whistle','Aerophones/Edge-blown Aerophones/Train Whistle, Toy/Main_TrainLow_Double-001.wav'),
        ('Ratchet','Idiophones/Struck Idiophones/Ratchet/Ratchet1_Fast_rr1_Mid.wav'),
        ('Agogo','Idiophones/Struck Idiophones/Agogo Bells/Agogo_High_v2_rr1_Mid.wav')]),
 dict(name='Sci-Fi Zaps', repo='vsco', author='Versilian Studios (VSCO 2 CE)', url='https://github.com/sgossner/VSCO-2-CE',
      unmapped=0, follow=False, maxs=2.0, files=[
        ('Zap','Miscellania Raw/Misc 1/zap1.wav'),('Zap 2','Miscellania Raw/Misc 1/zap5.wav'),
        ('Alien','Miscellania Raw/Misc 1/alien1.wav'),('Bubbles','Miscellania Raw/Misc 1/bubbles.wav'),
        ('Siren','Miscellania Raw/Misc 1/siren1.wav'),('Glass','Miscellania Raw/Misc 1/glass_break.wav')]),
]
os.makedirs(OUT,exist_ok=True)
spec=[]
for k in KITS:
    d=os.path.join(OUT,k['name'].replace(' ','_')); os.makedirs(d,exist_ok=True)
    sounds=[]
    if 'glob' in k:
        pre,suf=k['glob']
        names=subprocess.run(['git','-C',REPO[k['repo']],'ls-tree','-r','--name-only','HEAD','--',pre],capture_output=True,text=True).stdout.split('\n')
        names=[n for n in names if n.endswith(suf)]
        from yin import yin
        raw=[]
        for n in names:
            x=fetch(k['repo'],n); nm=midi_of(os.path.basename(n)); det=yin(x)
            y=trim(x,k['maxs'],True)
            if y is None or nm is None: continue
            raw.append(dict(nm=nm,det=det,y=y,src=n))
        votes=[round((r['det']-r['nm'])/12)*12 for r in raw if r['det'] is not None]
        off=int(np.median(votes)) if votes else 0
        print(k['name'],'octave offset',off,'votes',votes)
        for r in raw:
            root=r['nm']+off
            if r['det'] is not None and abs(r['det']-root)>0.6:
                print('   check',os.path.basename(r['src']),'root',root,'yin %.2f'%r['det'])
            sounds.append(dict(root=root,y=r['y'],src=r['src']))
        sounds.sort(key=lambda s:s['root'])
        # dedupe roots
        u=[]; 
        for s in sounds:
            if not u or u[-1]['root']!=s['root']: u.append(s)
        sounds=u
        for i,s in enumerate(sounds):
            first = 40 if k.get('full') else max(40, s['root']-5)
            last = 88 if k.get('full') else min(88, s['root']+5)
            lo = first if i==0 else (sounds[i-1]['root']+s['root'])//2+1
            hi = last if i==len(sounds)-1 else (s['root']+sounds[i+1]['root'])//2
            s.update(lo=min(lo,s['root']),hi=max(hi,s['root']),name=k['name'].split()[-1]+' '+['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][s['root']%12]+str(s['root']//12-1))
    else:
        for i,(nm,path) in enumerate(k['files']):
            x=fetch(k['repo'],path); y=trim(x,k['maxs'],False)
            sounds.append(dict(name=nm,root=40+i,lo=40+i,hi=40+i,y=y,src=path))
    out=[]
    for i,s in enumerate(sounds):
        f=os.path.join(d,'%02d.wav'%i); sf.write(f,s['y'],SR,subtype='FLOAT')
        out.append(dict(file=os.path.relpath(f,OUT),name=s['name'],lo=s['lo'],hi=s['hi'],root=s['root'],follow=k['follow'],source=s['src'],gain=k.get('gain',1.0)))
        print(k['name'], s['name'], s['lo'],s['hi'],s['root'], '%.2fs'%(len(s['y'])/SR))
    spec.append(dict(name=k['name'],author=k['author'],licence='guitar-speech-content-1',sourceLicence='CC0',sourceUrl=k['url'],unmapped=k['unmapped'],
                     tone=k.get('tone',1.0),wah=k.get('wah',0.0),sounds=out))
json.dump(spec,open(os.path.join(OUT,'spec.json'),'w'),indent=1)
