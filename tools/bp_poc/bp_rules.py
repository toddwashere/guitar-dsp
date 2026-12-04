import json, numpy as np
REF=json.load(open('ref_bp.json')); FPS=86.1328125
TAKES=list(REF)
RAW={f:np.load('bpraw_'+f+'.npz') for f in TAKES}
def events(on,nt,L,thr,nthr,rule):
    ev=[]; T=on.shape[0]; last=np.full(88,-99)
    for f in range(1,T-1):
        for p in np.nonzero(on[f]>thr)[0]:
            midi=p+21
            if not (40<=midi<=88) or nt[f,p]<nthr: continue
            if rule=='peak':
                if not (on[f,p]>=on[f-1,p] and on[f,p]>on[f+1,p]): continue
                t=(f+1+L+1)/FPS
            else:   # rising edge: first frame over the threshold
                if on[f-1,p]>thr or f-last[p]<8: continue
                t=(f+L+1)/FPS
            last[p]=f; ev.append((t,midi))
    return sorted(ev)
def score(evs):
    TP=FP=hit=nref=0; d=[]
    for name,ref in REF.items():
        used=[False]*len(ref)
        for t,n in evs[name]:
            ok=False
            for i,(s,e,p,a) in enumerate(ref):
                if not used[i] and p==n and t-0.30<=s<=t+0.02: used[i]=True; ok=True; d.append(t-s); break
            TP+=ok; FP+=not ok
        hit+=sum(used); nref+=len(ref)
    P=TP/max(1,TP+FP); R=hit/nref
    return P,R,(np.median(d) if d else 0)
rows=[]
for L in (1,2,4):
    for rule in ('rise','peak'):
        for thr in (0.2,0.3,0.4):
            for nthr in (0.1,0.3):
                evs={f:events(RAW[f]['on%d'%L],RAW[f]['nt%d'%L],L,thr,nthr,rule) for f in TAKES}
                P,R,dl=score(evs); F=200*P*R/max(1e-9,P+R)
                rows.append((F,L,rule,thr,nthr,P,R,dl))
for F,L,rule,thr,nthr,P,R,dl in sorted(rows,reverse=True)[:12]:
    print('look-ahead %d (%2.0f ms) %-4s onset>%.1f note>%.1f: precision %.0f%% recall %.0f%% F1 %.0f | delay median %.0f ms'%(L,L*1000/FPS,rule,thr,nthr,100*P,100*R,F,1000*dl))
print('--- best per look-ahead')
for L in (1,2,4):
    F,L_,rule,thr,nthr,P,R,dl=max(r for r in rows if r[1]==L)
    print('look-ahead %d (%2.0f ms): F1 %.0f (P %.0f%% R %.0f%%) with %s onset>%.1f note>%.1f, delay %.0f ms'%(L,L*1000/FPS,F,100*P,100*R,rule,thr,nthr,1000*dl))
