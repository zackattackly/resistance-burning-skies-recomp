import struct,re
N={int(b,16):a for a,b in re.findall(r"\b\w*NID\w*\((\w+),\s*0x([0-9A-Fa-f]+)\)",open(r"C:\ResistanceRecomp\tools\vita3k_src\nids.inc").read())}
for mod in ("libc","libfios2","libult"):
    b=open(rf"C:\ResistanceRecomp\elf\{mod}.elf","rb").read(); e,po=struct.unpack_from("<II",b,24); n=struct.unpack_from("<H",b,44)[0]
    ph=[struct.unpack_from("<8I",b,po+32*i) for i in range(n)]; s0=b[ph[0][1]:ph[0][1]+ph[0][4]]; mi=e&0x3fffffff
    h=struct.unpack_from("<14I",s0,mi+0x24); print("==",mod,s0[mi+4:mi+31].split(b"\0")[0],[hex(x) for x in h], "type",struct.unpack_from("<H",b,16)[0])
    B=ph[0][2]; cs=lambda va: s0[va-B:s0.index(b"\0",va-B)].decode() if va else "-"
    o=h[0]
    while o<h[1]:
        sz,_,_,nf,nv=struct.unpack_from("<5H",s0,o); w=struct.unpack_from("<%dI"%(sz//4),s0,o); print("  export",hex(w[4]),cs(w[5]),nf,"functions",nv,"variables"); o+=sz
    o=h[2]
    while o<h[3]:
        sz,_,_,nf,nv=struct.unpack_from("<5H",s0,o); w=struct.unpack_from("<%dI"%(sz//4),s0,o)
        nm,fn=(w[5],w[7]) if sz==0x34 else (w[4],w[5]); print("  import",cs(nm),nv,"vars:"," ".join(N.get(x,hex(x)) for x in struct.unpack_from("<%dI"%nf,s0,fn-B))); o+=sz
