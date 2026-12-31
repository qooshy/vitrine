import struct,sys,mmap,gzip
from compression import zstd
M=(1<<64)-1
P1,P2,P3,P4,P5=11400714785074694791,14029467366897019727,1609587929392839161,9650029242287828579,2870177450012600261
rl=lambda x,r:((x<<r)|(x>>(64-r)))&M
def rnd(a,i): return rl((a+i*P2)&M,31)*P1&M
def xxh64(s):
    d=s.lower().encode() if isinstance(s,str) else s; n=len(d); p=0
    if n>=32:
        v=[(P1+P2)&M,P2,0,(-P1)&M]
        while p+32<=n:
            for k in range(4): v[k]=rnd(v[k],struct.unpack_from('<Q',d,p+8*k)[0])
            p+=32
        h=(rl(v[0],1)+rl(v[1],7)+rl(v[2],12)+rl(v[3],18))&M
        for x in v: h=((h^rnd(0,x))*P1+P4)&M
    else: h=P5
    h=(h+n)&M
    while p+8<=n: h=(rl(h^rnd(0,struct.unpack_from('<Q',d,p)[0]),27)*P1+P4)&M; p+=8
    if p+4<=n: h=(rl(h^(struct.unpack_from('<I',d,p)[0]*P1&M),23)*P2+P3)&M; p+=4
    while p<n: h=rl(h^(d[p]*P5&M),11)*P1&M; p+=1
    h^=h>>33; h=h*P2&M; h^=h>>29; h=h*P3&M; h^=h>>32
    return h
class Wad:
    def __init__(s,path):
        s.f=open(path,'rb'); s.m=mmap.mmap(s.f.fileno(),0,access=mmap.ACCESS_READ)
        assert s.m[:2]==b'RW'; s.ver=(s.m[2],s.m[3])
        n,=struct.unpack_from('<I',s.m,268); s.e={}
        for i in range(n):
            h,o,c,u,t,dup,sub=struct.unpack_from('<QIIIBBH',s.m,272+32*i)
            s.e[h]=(o,c,u,t,sub)
    def raw(s,h):
        o,c,u,t,sub=s.e[h]; d=s.m[o:o+c]; k=t&15
        if k==0: return d
        if k==1: return gzip.decompress(d)
        if k==3: return zstd.decompress(d)
        if k==4:
            out=b'';p=0
            while p<len(d) and len(out)<u:
                if d[p:p+4]!=b'\x28\xb5\x2f\xfd':
                    q=d.find(b'\x28\xb5\x2f\xfd',p); q=len(d) if q<0 else q
                    out+=d[p:q]; p=q; continue
                z=zstd.ZstdDecompressor(); out+=z.decompress(d[p:]); p=len(d)-len(z.unused_data)
            return out
        raise Exception(('type',t))
    def get(s,p): return s.raw(xxh64(p))
    def has(s,p): return xxh64(p) in s.e
G='C:/Riot Games/League of Legends/'
def champ(n): return Wad(G+'Game/DATA/FINAL/Champions/%s.wad.client'%n)
