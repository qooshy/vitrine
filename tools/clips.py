import glob,os,collections,time
from multiprocessing import Pool
from bin import *
def one(p):
    n=os.path.basename(p)[:-11]; low=n.lower(); w=Wad(p); K=set(); E=set(); files=set()
    for i in range(100):
        for f in('data/characters/%s/animations/skin%d.bin'%(low,i),):
            if not w.has(f): continue
            try: o=parse(w.get(f))[1]
            except Exception: continue
            for x in o.values():
                m=x.g('mClipDataMap')
                for k,v in m or []:
                    K.add(k[1]); r=v.g('mAnimationResourceData')
                    if r:
                        a=r.g('mAnimationFilePath'); files.add(a[1] if isinstance(a,tuple) else a)
    return n,K,files
if __name__=='__main__':
    fs=[f for f in glob.glob(G+'Game/DATA/FINAL/Champions/*.wad.client') if '_' not in os.path.basename(f)]
    N={}
    for f in('binhashes','binentries','binfields','bintypes'):
        for l in open('hashes/hashes.%s.txt'%f,encoding='utf8'):
            a,b=l.rstrip('\n').split(' ',1); N.setdefault(int(a,16),b)
    A=set();B=set();per=0
    with Pool(4) as p:
        for n,K,F in p.imap_unordered(one,fs): A|=K;B|=F
    ok={k:N[k] for k in A if k in N}; bad=[k for k in A if k not in N]
    print('clips',len(A),'resolved',len(ok),'files',len(B),'str',sum(isinstance(x,str) for x in B), 'bytes',sum(len(v)+1 for v in ok.values()))
    print(sorted(ok.values())[:60]); print([hex(x) for x in bad[:10]])
    open('clipnames.txt','w',encoding='utf8').write('\n'.join(sorted(ok.values())))
    import re,itertools
    P={}
    for f in glob.glob('hashes/anm.*'):
        for l in open(f,encoding='utf8'):
            a,b=l.rstrip('\n').split(' ',1); P[int(a,16)]=b
    print('files known',sum(x in P for x in B),len(B))
    cand=set()
    for p_ in P.values():
        s=p_.rsplit('/',1)[1][:-4]; t=re.split(r'[_ ]',s)
        for i in range(len(t)):
            for j in range(i+1,min(len(t),i+6)+1):
                cand.add('_'.join(t[i:j])); 
    base=set(cand)|set(ok.values())
    extra=set()
    for c in base:
        for suf in('_Windup','_To_Idle','_To_Run','_In','_Out','_Loop','_Base','_BASE','_Fast','_0','_90','_-90','_180','_-180','_1','_2','_3','_4','A','B','1','2','3','_A','_B','_C','_Condition','_Conditional','_Selector','_Seq','_Sequence','_Parametric','_Hold','_Start','_End','_Cast','_Idle','_Run','_Upper','_Lower','_Tail','_IntoIdle','_into_idle','_into_run','_Child1','_Anim','_Main'): extra.add(c+suf)
        for pre in('Skin','U_','L_','Into_','Base_','Start_','Passive_'): extra.add(pre+c)
    left=set(A)-set(ok)
    for S in(base,extra):
        for c in S:
            h=fnv(c)
            if h in left: ok[h]=c; left.discard(h)
        print('resolved',len(ok),'left',len(left))
    names=sorted(set(ok.values()),key=str.lower)
    d='\n'.join(names).encode(); print(len(d),len(zstd.compress(d,19)))
    open('clipnames.txt','wb').write(d); print([hex(x) for x in list(left)[:5]])
