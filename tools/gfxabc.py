# Reads the AS3 (ABC) part of a Scaleform .gfx menu file: constant pool, methods, bodies.
import sys,struct
def u30(b,p):
    r=0;s=0
    while True:
        c=b[p];p+=1;r|=(c&0x7f)<<s;s+=7
        if not c&0x80: return r,p
def tags(d):
    nb=d[8]>>3; p=8+((5+4*nb+7)//8)+4
    while p<len(d):
        h=struct.unpack_from("<H",d,p)[0];p+=2;t=h>>6;l=h&63
        if l==63: l=struct.unpack_from("<I",d,p)[0];p+=4
        yield t,p,l; p+=l
class ABC:
    def __init__(s,b,base):
        s.b=b;s.base=base;p=4
        n,p=u30(b,p); 
        for i in range(max(n-1,0)): _,p=u30(b,p)
        n,p=u30(b,p)
        for i in range(max(n-1,0)): _,p=u30(b,p)
        n,p=u30(b,p); p+=8*max(n-1,0)
        n,p=u30(b,p); s.str=[""]; s.strpos=[0]
        for i in range(max(n-1,0)):
            l,p=u30(b,p); s.strpos.append(p); s.str.append(b[p:p+l].decode("utf-8","replace")); p+=l
        n,p=u30(b,p); s.ns=[None]
        for i in range(max(n-1,0)): k=b[p];p+=1; x,p=u30(b,p); s.ns.append((k,x))
        n,p=u30(b,p)
        for i in range(max(n-1,0)):
            c,p=u30(b,p)
            for j in range(c): _,p=u30(b,p)
        n,p=u30(b,p); s.mn=[None]
        for i in range(max(n-1,0)):
            k=b[p];p+=1
            if k in(7,0xd): a,p=u30(b,p);c,p=u30(b,p);s.mn.append(s.str[c])
            elif k in(0xf,0x10): c,p=u30(b,p);s.mn.append(s.str[c])
            elif k in(0x11,0x12): s.mn.append("*")
            elif k in(9,0xe): c,p=u30(b,p);_,p=u30(b,p);s.mn.append(s.str[c])
            elif k in(0x1b,0x1c): _,p=u30(b,p);s.mn.append("*")
            elif k==0x1d:
                a,p=u30(b,p);c,p=u30(b,p)
                for j in range(c): _,p=u30(b,p)
                s.mn.append("generic")
            else: raise Exception("mn kind %x"%k)
        s.p_after_pool=p
if __name__=="__main__":
    d=open(sys.argv[1],"rb").read()
    for t,p,l in tags(d):
        if t in(72,82):
            q=p
            if t==82: q+=4; q=d.index(b"\0",q)+1
            a=ABC(d[q:p+l],q)
            for w in sys.argv[2:]:
                i=a.str.index(w); print(w,"string",i,"at",hex(q+a.strpos[i]))

def parse_rest(s):
    b=s.b; p=s.p_after_pool; U=lambda p: u30(b,p)
    n,p=U(p); s.methods=[]
    for i in range(n):
        pc,p=U(p); _,p=U(p)
        for j in range(pc): _,p=U(p)
        nm,p=U(p); fl=b[p]; p+=1
        if fl&8:
            oc,p=U(p)
            for j in range(oc): _,p=U(p); p+=1
        if fl&0x80:
            for j in range(pc): _,p=U(p)
        s.methods.append(nm)
    n,p=U(p)
    for i in range(n):
        _,p=U(p); c,p=U(p)
        for j in range(c): _,p=U(p); _,p=U(p)
    s.mname={}
    def traits(p,owner):
        n,p=U(p)
        for i in range(n):
            nm,p=U(p); k=b[p]; p+=1; t=k&15
            if t in(0,6): _,p=U(p); _,p=U(p); v,p=U(p)
            if t in(0,6):
                if v: p+=1
            elif t in(1,2,3): _,p=U(p); m,p=U(p); s.mname[m]=owner+"."+str(s.mn[nm])
            elif t in(4,5): _,p=U(p); _,p=U(p)
            if k&0x40:
                c,p=U(p)
                for j in range(c): _,p=U(p)
        return p
    n,p=U(p); s.inst=[]
    for i in range(n):
        nm,p=U(p); _,p=U(p); fl=b[p]; p+=1
        if fl&8: _,p=U(p)
        c,p=U(p)
        for j in range(c): _,p=U(p)
        ii,p=U(p); s.mname[ii]=str(s.mn[nm])+".<init>"; s.inst.append(s.mn[nm])
        p=traits(p,str(s.mn[nm]))
    for i in range(n):
        ci,p=U(p); s.mname[ci]=str(s.inst[i])+".<cinit>"; p=traits(p,str(s.inst[i])+"$")
    m,p=U(p)
    for i in range(m):
        si,p=U(p); s.mname[si]="script%d"%i; p=traits(p,"script%d"%i)
    n,p=U(p); s.bodies=[]
    for i in range(n):
        mi,p=U(p); _,p=U(p);_,p=U(p);_,p=U(p);_,p=U(p); cl,p=U(p); s.bodies.append((mi,s.base+p,s.base+p+cl)); p+=cl
        ec,p=U(p)
        for j in range(ec):
            for k in range(5): _,p=U(p)
        p=traits(p,"body")
    return s
