import sys,pickle
from gxp2glsl import *
W={int(x,16) for x in sys.argv[1:]}
for g,nm in pickle.load(open("gxps.pickle","rb")):
    if fnv(g) not in W: continue
    p=Prog(g); U=p.U; base={k:sa for k,_,sa,n in [struct.unpack_from("<4H",g,0x94+U(0x94)+8*i) for i in range(U(0x90))]}.get(19,0); tb=[base+o for rb,o,v in [struct.unpack_from("<HHi",g,0x7C+U(0x7C)+8*i) for i in range(U(0x78))] if rb==15]
    dep={base+o:r for r,o in [struct.unpack_from("<HH",g,0x84+U(0x84)+4*i) for i in range(U(0x80))]}; print("%08x"%fnv(g),"buffer words",U(0x60),"deps",dep,"presampled",[struct.unpack_from("<4I",g,p.V+16+U(p.V+16)+16*i)[1] for p.V in [0x2C+U(0x2C)] for i in range(p.H(p.V+12)) if struct.unpack_from("<I",g,p.V+16+U(p.V+16)+16*i)[0]&15!=15])
    print("  ",[(g[a:g.index(b"\0",a)].decode(),x[4],x[2]>>12) for a,x in [(0x28+U(0x28)+16*k+x[0],x) for k,x in enumerate(p.params())] if x[1]&15==2])
    a=0x40+U(0x40); L=[]
    for j in range(U(0x3C)):
        n,f=decode(struct.unpack_from("<Q",g,a+8*j)[0])
        if n=="vldst" and tb and f["src0_n"]==tb[0] and f["src0_bank_ext"]: L.append(f"{j}:{'p' if f['dest_bank_primattr'] else 'r'}{f['dest_n']}=w{f['src1_n']-1}")
        if n=="vbw" and f["src1_bank"]==3 and f["src1_n"] in dep: L.append(f"{j}:{'r?p?'[f['dest_bank']]}{f['dest_n']}=s{f['src1_n']}(w{dep[f['src1_n']]})")
        if n in("vpck","vmov"):
            for q in("src1","src2"):
                b=f.get(q+"_bank_sel"); m=f.get(q+"_n",0)*2
                if b==3 and not f.get(q+"_bank_ext") and (m in dep or m+1 in dep): L.append(f"{j}:{n} {'rop'[f['dest_bank_sel']]}{f['dest_n']}<-s{m}")
        if n=="smp": L.append(f"{j}:SMP{f['dim']}D {'rops'[f['src1_bank']]}{f['src1_n']*2} lod{f['lod_mode']} sb{f['sb_mode']}")
        if n=="br": L.append(f"{j}:br p{f['pred']}->{j+f['br_off']}")
    print("  "," ".join(L))
