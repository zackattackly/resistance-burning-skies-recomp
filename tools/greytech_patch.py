"""Makes the menu_greytech.gfx rows of kpatch (recomp/rt/kernel.c): upgrades not bought yet get a red / blue panel and their icon's own colour.
Frame 1 ("available"): the icon's colour rule (11 bytes) goes to the panel. Frame 2: the panel's rule is set back to none, in place of the icon's reset."""
import struct,sys
b=open('game/updated/FrontEnd/Menu_GreyTech.gfx','rb').read()
def cx(mul,add):
    f=lambda v:format(v&1023,'010b'); s=('11' if add else '01')+'1010'+''.join(f(round(m*256)) for m in mul)+''.join(f(a) for a in add or ())
    s+='0'*(-len(s)%8); return int(s,2).to_bytes(len(s)//8,'big')
LONG={}
def tag(t,d,long): return (struct.pack('<HI',t<<6|63,len(d)) if long else struct.pack('<H',t<<6|len(d)))+d
RED=cx((1.1,.42,.36,1),(30,0,0,0)); BLUE=cx((.38,.95,1.15,1),(0,6,28,0)); NONE=cx((1,1,1,1),None); OLD=bytes.fromhex('e80000000400330cc33000')
assert len(RED)==len(BLUE)==11 and len(NONE)==6
def rd(p):
    h,=struct.unpack_from('<H',b,p); l=h&63; k=2
    if l==63: l,=struct.unpack_from('<I',b,p+2); k=6
    LONG[p]=k==6; return h>>6,b[p+k:p+k+l],p+k+l
rows=[]
for k,p in enumerate((0x3292,0x33e7,0x3549,0x3a5c,0x3bb9,0x3d19)):
    t,pan,q=rd(p); assert t==26 and pan[0]==6 and len(pan)==6,(hex(p),t,pan.hex())
    t2,ico,e=rd(q); assert t2==26 and ico[0]==0x2e; i=ico.index(OLD)
    new=tag(26,bytes([0x0e])+pan[1:]+(RED if k<3 else BLUE),LONG[p])+tag(26,bytes([0x26])+ico[1:i]+ico[i+11:],LONG[q])
    assert len(new)==e-p; rows.append((p,b[p:e],new))
    # frame 2
    q=e; seen=[]
    while True:
        t,d,n=rd(q)
        if t==26 and d[0]&1: seen.append((q,d,n))
        if t==1 and seen: break
        q=n
    print(hex(p),[(hex(a),d.hex()) for a,d,_ in seen],file=sys.stderr)
    (a,d3,n3),(a4,d4,n4)=seen; assert d3[1]==3 and d4[1]==4 and n3==a4 and not d3[0]&8 and d4[0]==9 
    assert d3[0]&4==0 or d3[-1]==0
    new=tag(26,bytes([d3[0]|8])+d3[1:]+NONE,LONG[a]); 
    print(len(new),n4-a,file=sys.stderr); assert len(new)==n4-a; rows.append((a,b[a:n4],new))
print(',\n'.join('    { "menu_greytech.gfx", 0x%X, %d, "%s", "%s" }'%(o,len(w),w.hex(),n.hex()) for o,w,n in rows))
