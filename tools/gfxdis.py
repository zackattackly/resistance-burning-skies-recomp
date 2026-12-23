# tiny AS3 disassembler for a byte range of a .gfx (enough opcodes for menu code)
import sys; sys.path.insert(0,r'C:\ResistanceRecomp\tools'); import gfxabc
U=lambda b,p: gfxabc.u30(b,p)
OPS={0x02:("nop",""),0x03:("throw",""),0x09:("label",""),0x10:("jump","s24"),0x11:("iftrue","s24"),0x12:("iffalse","s24"),0x13:("ifeq","s24"),0x14:("ifne","s24"),0x15:("iflt","s24"),0x16:("ifle","s24"),0x17:("ifgt","s24"),0x18:("ifge","s24"),0x19:("ifstricteq","s24"),0x1a:("ifstrictne","s24"),0x0c:("ifnlt","s24"),0x0d:("ifnle","s24"),0x0e:("ifngt","s24"),0x0f:("ifnge","s24"),
0x1d:("popscope",""),0x20:("pushnull",""),0x21:("pushundefined",""),0x24:("pushbyte","u8"),0x25:("pushshort","u30"),0x26:("pushtrue",""),0x27:("pushfalse",""),0x28:("pushnan",""),0x29:("pop",""),0x2a:("dup",""),0x2b:("swap",""),0x2c:("pushstring","str"),0x2d:("pushint","u30"),0x2f:("pushdouble","u30"),0x30:("pushscope",""),
0x40:("newfunction","u30"),0x41:("call","u30"),0x42:("construct","u30"),0x46:("callproperty","mn2"),0x47:("returnvoid",""),0x48:("returnvalue",""),0x49:("constructsuper","u30"),0x4a:("constructprop","mn2"),0x4f:("callpropvoid","mn2"),0x55:("newobject","u30"),0x56:("newarray","u30"),0x57:("newactivation",""),0x58:("newclass","u30"),
0x5d:("findpropstrict","mn"),0x5e:("findproperty","mn"),0x60:("getlex","mn"),0x61:("setproperty","mn"),0x62:("getlocal","u30"),0x63:("setlocal","u30"),0x64:("getglobalscope",""),0x65:("getscopeobject","u8"),0x66:("getproperty","mn"),0x68:("initproperty","mn"),0x6c:("getslot","u30"),0x6d:("setslot","u30"),
0x73:("convert_i",""),0x75:("convert_d",""),0x76:("convert_b",""),0x80:("coerce","mn"),0x82:("coerce_a",""),0x85:("coerce_s",""),0x87:("astypelate",""),0x91:("increment",""),0x96:("not",""),0xa0:("add",""),0xa1:("subtract",""),0xa2:("multiply",""),0xab:("equals",""),0xad:("lessthan",""),0xaf:("greaterthan",""),0xc0:("increment_i",""),
0xd0:("getlocal0",""),0xd1:("getlocal1",""),0xd2:("getlocal2",""),0xd3:("getlocal3",""),0xd4:("setlocal0",""),0xd5:("setlocal1",""),0xd6:("setlocal2",""),0xd7:("setlocal3",""),0xef:("debug","x"),0xf0:("debugline","u30"),0xf1:("debugfile","u30"),0x08:("kill","u30"),0xa9:("bitor",""),0x95:("typeof",""),0xb3:("istypelate",""),0x1b:("lookupswitch","sw")}
def dis(d,a,start,end):
    p=start
    while p<end:
        op=d[p]; o=OPS.get(op,("op%02x"%op,"")); s="%x  %s"%(p,o[0]); q=p+1
        k=o[1]
        if k=="u8": s+=" %d"%d[q]; q+=1
        elif k=="s24": v=int.from_bytes(d[q:q+3],"little",signed=True); q+=3; s+=" -> %x"%(q+v)
        elif k in("u30",): v,q=U(d,q); s+=" %d"%v
        elif k=="str": v,q=U(d,q); s+=" %r"%a.str[v]
        elif k=="mn": v,q=U(d,q); s+=" %s"%a.mn[v]
        elif k=="mn2": v,q=U(d,q); n,q=U(d,q); s+=" %s(%d)"%(a.mn[v],n)
        elif k=="x": q+=1; _,q=U(d,q); q+=1; _,q=U(d,q)
        elif k=="sw":
            q+=3; n,q=U(d,q); q+=3*(n+1)
        print(s); p=q
def load(f):
    d=open(f,'rb').read()
    for t,p,l in gfxabc.tags(d):
        if t in (72,82):
            q=p+4; q=d.index(b'\0',q)+1; return d,gfxabc.ABC(d[q:p+l],q)
if __name__=="__main__":
    d,a=load(sys.argv[1]); dis(d,a,int(sys.argv[2],16),int(sys.argv[3],16))
