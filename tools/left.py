import glob,os,re
from multiprocessing import Pool
from bin import *
known={fnv(l) for l in open('clipnames.txt',encoding='utf8').read().split('\n')}
def one(p):
    n=os.path.basename(p)[:-11]; low=n.lower(); w=Wad(p); R={}
    for i in range(100):
        f='data/characters/%s/animations/skin%d.bin'%(low,i)
        if not w.has(f): continue
        try: o=parse(w.get(f))[1]
        except Exception: continue
        for x in o.values():
            for k,v in x.g('mClipDataMap') or []:
                if k[1] in known or k[1] in R: continue
                r=v.g('mAnimationResourceData')
                if r and isinstance(r.g('mAnimationFilePath'),tuple): R[k[1]]=(r.g('mAnimationFilePath')[1],low)
    return R
if __name__=='__main__':
    P={}
    for f in glob.glob('hashes/anm.*'):
        for l in open(f,encoding='utf8'):
            a,b=l.rstrip('\n').split(' ',1); P[int(a,16)]=b.rsplit('/',1)[1][:-4]
    R={}
    with Pool(4) as p:
        for r in p.imap_unordered(one,[f for f in glob.glob(G+'Game/DATA/FINAL/Champions/*.wad.client') if '_' not in os.path.basename(f)]): R.update(r)
    out=[]
    for h,(f,c) in sorted(R.items()):
        if f in P:
            s=re.sub(r'^%s_'%c,'',P[f],flags=re.I); s=re.sub(r'\.[a-z_]+$','',s); out.append('%08x %s'%(h,s))
    d=open('clipnames.txt','rb').read()+b'\n\n'+'\n'.join(out).encode()
    print(len(R),len(out),len(d),len(zstd.compress(d,19))); open('names.txt','wb').write(d); open('names.zst','wb').write(zstd.compress(d,19)); print(out[:12])
