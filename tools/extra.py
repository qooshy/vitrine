import glob,os,re,json,collections
from multiprocessing import Pool
from bin import *
C=set()
for l in open('hashes/hashes.binentries.txt',encoding='utf8'):
    m=re.match(r'\S+ Characters/([^/]+)/',l)
    if m: C.add(m.group(1))
C=sorted(C)
def one(p):
    n=os.path.basename(p)[:-11]; w=Wad(p); R={}
    for c in C:
        L=c.lower(); s=[i for i in range(100) if w.has('data/characters/%s/skins/skin%d.bin'%(L,i))]
        if s: R[c]=len(s)
    ex=collections.Counter()
    for i in range(100):
        f='data/characters/%s/skins/skin%d.bin'%(n.lower(),i)
        if w.has(f):
            try:o=parse(w.get(f))[1]
            except Exception: continue
            for x in o.values():
                for e in x.g('extraCharacterPreloads') or []: ex[e]+=1
    return n,R,ex
if __name__=='__main__':
    T=0; miss=[]; out=[]
    with Pool(4) as p:
        for n,R,ex in p.imap_unordered(one,[f for f in glob.glob(G+'Game/DATA/FINAL/Champions/*.wad.client') if '_' not in os.path.basename(f)]):
            R={k:v for k,v in R.items() if k.lower()!=n.lower()}
            low={k.lower() for k in R}
            m=[e for e in ex if e.lower() not in low]
            if m: miss.append((n,m))
            T+=len(R); out.append((n,R))
    print(len(C),T,miss[:10]); 
    for n,R in sorted(out):
        if R: print(n,R,end=' | ')
    open('extras.txt','w').write('\n'.join(n.lower()+' '+' '.join(sorted(R)) for n,R in sorted(out) if R))
    print(os.path.getsize('extras.txt'))
