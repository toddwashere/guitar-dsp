import json, sys
REF=json.load(open('build-kits/takes/ref_bp.json'))
mode=sys.argv[1] if len(sys.argv)>1 else '1'
TP=FP=0; hitref=0; nref=0; per=[]
for name,ref in REF.items():
    st=[(float(a),int(b)) for a,b in (l.strip().split(',') for l in open('build-kits/eval/%s_%s.csv'%(name,mode)) if l.strip())]
    used=[False]*len(ref); tp=0
    for t,n in st:
        best=None
        for i,(s,e,p,a) in enumerate(ref):
            if used[i] or p!=n: continue
            if t-0.20 <= s <= t+0.02: best=i; break
        if best is not None: used[best]=True; tp+=1
    TP+=tp; FP+=len(st)-tp; hitref+=sum(used); nref+=len(ref)
    per.append('%s %d/%d' % (name.split('_')[0], sum(used), len(ref)))
P=TP/max(1,TP+FP); R=hitref/max(1,nref)
print('precision %.0f%% | recall %.0f%% | F1 %.0f | starts %d | %s'%(100*P,100*R,100*2*P*R/max(1e-9,P+R),TP+FP,', '.join(per)))
