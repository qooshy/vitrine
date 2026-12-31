import struct
from wad import *
def fnv(s):
    h=0x811c9dc5
    for c in s.lower().encode(): h=((h^c)*0x01000193)&0xffffffff
    return h
class R:
    def __init__(s,d): s.d=d;s.p=0
    def u(s,f):
        v=struct.unpack_from('<'+f,s.d,s.p); s.p+=struct.calcsize('<'+f); return v if len(v)>1 else v[0]
    def st(s): n=s.u('H'); v=s.d[s.p:s.p+n].decode('utf8','replace'); s.p+=n; return v
NAMES={}
SMD=fnv('StaticMaterialDef');NAMEF=fnv('name')
def val(r,t):
    if t==0: return None
    if t==1: return bool(r.u('B'))
    if t in(2,3,4,5,6,7,8,9,10): return r.u('bBhHiIqQf'[t-2])
    if t==11: return r.u('2f')
    if t==12: return r.u('3f')
    if t==13: return r.u('4f')
    if t==14: return r.u('16f')
    if t==15: return ('rgba',)+r.u('4B')
    if t==16: return r.st()
    if t==17: return ('#',r.u('I'))
    if t==18: return ('file',r.u('Q'))
    if t in(0x80,0x81):
        et=r.u('B'); sz=r.u('I'); n=r.u('I'); return [val(r,et) for _ in range(n)]
    if t in(0x82,0x83):
        h=r.u('I')
        if h==0: return None
        sz=r.u('I'); n=r.u('H'); f={}
        for _ in range(n): k=r.u('I'); ft=r.u('B'); f[k]=val(r,ft)
        return Obj(h,f)
    if t==0x84: return ('link',r.u('I'))
    if t==0x85:
        et=r.u('B'); n=r.u('B'); return [val(r,et) for _ in range(n)]
    if t==0x86:
        kt=r.u('B'); vt=r.u('B'); sz=r.u('I'); n=r.u('I'); return Map([(val(r,kt),val(r,vt)) for _ in range(n)])
    if t==0x87: return bool(r.u('B'))
    raise Exception('t%d'%t)
class Map(list): pass
class Obj:
    def __init__(s,c,f): s.c=c;s.f=f
    def g(s,k,d=None): return s.f.get(fnv(k),d)
def nm(h): return NAMES.get(h,'0x%08x'%h)
def parse(d):
    r=R(d); m=d[:4]
    if m==b'PTCH': r.p=12; 
    r.p+=4; v=r.u('I'); links=[]
    if v>=2: links=[r.st() for _ in range(r.u('I'))]
    n=r.u('I'); types=[r.u('I') for _ in range(n)]; out={}
    for t in types:
        sz=r.u('I'); h=r.u('I'); c=r.u('H'); f={}
        
        st=r.p-6
        for _ in range(c):
            k=r.u('I'); ft=r.u('B')
            f[k]=('#8',r.u('Q')) if (t==SMD and k==NAMEF and ft==17) else val(r,ft)
        assert r.p==st+sz,'size'
        out[h]=Obj(t,f)
    return links,out
def show(v,ind=0,maxl=40):
    s='  '*ind
    if isinstance(v,Obj): return nm(v.c)+' {\n'+''.join('%s  %s: %s\n'%(s,nm(k),show(x,ind+1,maxl)) for k,x in v.f.items())+s+'}'
    if isinstance(v,Map): return 'map{\n'+''.join('%s  %s => %s\n'%(s,show(k),show(x,ind+1,maxl)) for k,x in v[:maxl])+s+'}'
    if isinstance(v,list): return '[\n'+''.join('%s  %s\n'%(s,show(x,ind+1,maxl)) for x in v[:maxl])+s+']' if v else '[]'
    if isinstance(v,tuple) and v and v[0] in('#','link'): return v[0]+nm(v[1])
    if isinstance(v,tuple) and len(v)<=4 and all(isinstance(x,float) for x in v): return '(%s)'%' '.join('%g'%x for x in v)
    return repr(v) if not isinstance(v,float) else '%g'%v
