# Lists the ActionScript 3 code inside a Scaleform .gfx / Flash file. Use: gfxscript.py FILE
import sys,struct
b=open(sys.argv[1],"rb").read()
if b[0]==67: import zlib; b=b[:8]+zlib.decompress(b[8:])
S="s";M="m";U="u";J="j";B="b";D="d"
O={0x02:("nop",""),0x03:("throw",""),0x04:("getsuper",M),0x05:("setsuper",M),0x08:("kill",U),0x09:("label",""),0x0C:("ifnlt",J),0x0D:("ifnle",J),0x0E:("ifngt",J),0x0F:("ifnge",J),0x10:("jump",J),0x11:("iftrue",J),0x12:("iffalse",J),0x13:("ifeq",J),0x14:("ifne",J),0x15:("iflt",J),0x16:("ifle",J),0x17:("ifgt",J),0x18:("ifge",J),0x19:("ifstricteq",J),0x1A:("ifstrictne",J),0x1B:("switch","w"),0x1C:("pushwith",""),0x1D:("popscope",""),0x1E:("nextname",""),0x1F:("hasnext",""),0x20:("pushnull",""),0x21:("pushundefined",""),0x23:("nextvalue",""),0x24:("pushbyte",B),0x25:("pushshort","h"),0x26:("pushtrue",""),0x27:("pushfalse",""),0x28:("pushnan",""),0x29:("pop",""),0x2A:("dup",""),0x2B:("swap",""),0x2C:("pushstring",S),0x2D:("pushint","i"),0x2E:("pushuint",U),0x2F:("pushdouble",D),0x30:("pushscope",""),0x32:("hasnext2",U+U),0x40:("newfunction",U),0x41:("call",U),0x42:("construct",U),0x43:("callmethod",U+U),0x44:("callstatic",U+U),0x45:("callsuper",M+U),0x46:("callproperty",M+U),0x47:("returnvoid",""),0x48:("returnvalue",""),0x49:("constructsuper",U),0x4A:("constructprop",M+U),0x4C:("callproplex",M+U),0x4E:("callsupervoid",M+U),0x4F:("callpropvoid",M+U),0x53:("applytype",U),0x55:("newobject",U),0x56:("newarray",U),0x57:("newactivation",""),0x58:("newclass",U),0x59:("getdescendants",M),0x5A:("newcatch",U),0x5D:("findpropstrict",M),0x5E:("findproperty",M),0x60:("getlex",M),0x61:("setproperty",M),0x62:("getlocal",U),0x63:("setlocal",U),0x64:("getglobalscope",""),0x65:("getscopeobject",B),0x66:("getproperty",M),0x68:("initproperty",M),0x6A:("deleteproperty",M),0x6C:("getslot",U),0x6D:("setslot",U),0x70:("convert_s",""),0x73:("convert_i",""),0x74:("convert_u",""),0x75:("convert_d",""),0x76:("convert_b",""),0x78:("checkfilter",""),0x80:("coerce",M),0x82:("coerce_a",""),0x85:("coerce_s",""),0x86:("astype",M),0x87:("astypelate",""),0x90:("negate",""),0x91:("increment",""),0x92:("inclocal",U),0x93:("decrement",""),0x94:("declocal",U),0x95:("typeof",""),0x96:("not",""),0x97:("bitnot",""),0xA0:("add",""),0xA1:("sub",""),0xA2:("mul",""),0xA3:("div",""),0xA4:("mod",""),0xA5:("shl",""),0xA6:("shr",""),0xA7:("ushr",""),0xA8:("and",""),0xA9:("or",""),0xAA:("xor",""),0xAB:("equals",""),0xAC:("strictequals",""),0xAD:("lt",""),0xAE:("le",""),0xAF:("gt",""),0xB0:("ge",""),0xB1:("instanceof",""),0xB2:("istype",M),0xB3:("istypelate",""),0xB4:("in",""),0xC0:("inc_i",""),0xC1:("dec_i",""),0xC2:("inclocal_i",U),0xC3:("declocal_i",U),0xC5:("add_i",""),0xC6:("sub_i",""),0xC7:("mul_i",""),0xEF:("debug","x"),0xF0:("debugline",U),0xF1:("debugfile",S)}
for k in range(4): O[0xD0+k]=("this" if k==0 else "getlocal%d"%k,""); O[0xD4+k]=("setlocal%d"%k,"")
def abc(d):
    p=[4]
    def u():
        r=s=0
        while 1:
            x=d[p[0]]; p[0]+=1; r|=(x&127)<<s; s+=7
            if x<128 or s>=35: return r&0xFFFFFFFF
    def cnt(): return max(u(),1)-1
    ints=[0]+[u() for _ in range(cnt())]; uints=[0]+[u() for _ in range(cnt())]; dbl=[0]
    for _ in range(cnt()): dbl.append(struct.unpack_from("<d",d,p[0])[0]); p[0]+=8
    st=["*"]
    for _ in range(cnt()): n=u(); st.append(d[p[0]:p[0]+n].decode("utf8","replace")); p[0]+=n
    for _ in range(cnt()): p[0]+=1; u()
    for _ in range(cnt()):
        for _ in range(u()): u()
    mn=["*"]
    for _ in range(cnt()):
        k=d[p[0]]; p[0]+=1
        if k in(7,13): u(); mn.append(st[u()])
        elif k in(15,16): mn.append(st[u()])
        elif k in(17,18): mn.append("[late]")
        elif k in(9,14): mn.append(st[u()]); u()
        elif k in(27,28): u(); mn.append("[index]")
        elif k==29: q=u(); [u() for _ in range(u())]; mn.append("Vector")
    ms=[]
    for _ in range(u()):
        n=u(); u(); [u() for _ in range(n)]; u(); f=d[p[0]]; p[0]+=1
        if f&8:
            for _ in range(u()): u(); p[0]+=1
        if f&128: [u() for _ in range(n)]
        ms.append(n)
    for _ in range(u()):
        u(); n=u(); [u() for _ in range(2*n)]
    nm={}
    def traits(w):
        for _ in range(u()):
            n=mn[u()]; k=d[p[0]]; p[0]+=1; t=k&15
            if t in(0,6):
                u(); ty=mn[u()]; v=u(); 
                if v: vk=d[p[0]]; p[0]+=1; print("%s.%s = %s"%(w,n,ints[v] if vk==3 and v<len(ints) else st[v] if vk==1 else vk))
            elif t==4: u(); u()
            elif t==5: u(); nm[u()]=w+"."+n
            else: u(); nm[u()]=w+"."+("get " if t==2 else "set " if t==3 else "")+n
            if k&0x40: [u() for _ in range(u())]
    nc=u(); cn=[]
    for _ in range(nc):
        c=mn[u()]; cn.append(c); u(); f=d[p[0]]; p[0]+=1
        if f&8: u()
        [u() for _ in range(u())]; nm[u()]=c+"()"; traits(c)
    for c in cn: nm[u()]=c+" static"; traits(c+"(static)")
    for _ in range(u()): nm[u()]="script"; traits("script")
    for _ in range(u()):
        m=u(); u(); u(); u(); u(); n=u(); s=p[0]; e=s+n; print("\n#### %s, %d arguments, method %d, code at file offset %x"%(nm.get(m,"function %d"%m),ms[m],m,BASE+s))
        while p[0]<e:
            a=p[0]-s; op=d[p[0]]; p[0]+=1; t,f=O.get(op,("op_%02x"%op,"")); o=[]
            for c in f:
                if c==U: o.append(str(u()))
                elif c==M: o.append(mn[u()])
                elif c==S: o.append(repr(st[u()]))
                elif c=="i": v=ints[u()]; o.append(str(v-(1<<32) if v>>31 else v))
                elif c==D: o.append("%g"%dbl[u()])
                elif c==B: v=d[p[0]]; p[0]+=1; o.append(str(v-256 if v>127 else v))
                elif c=="h": v=u()&0xFFFF; o.append(str(v-65536 if v>32767 else v))
                elif c=="x": p[0]+=1; u(); p[0]+=1; u()
                else:
                    v=int.from_bytes(d[p[0]:p[0]+3],"little",signed=True); p[0]+=3
                    if c==J: o.append("-> %d"%(p[0]-s+v))
                    else: o.append(" ".join(str(a+x) for x in [v]+[(int.from_bytes(d[p[0]:p[0]+3],"little",signed=True),p.__setitem__(0,p[0]+3))[0] for _ in range(u()+1)]))
            if op not in(0xEF,0xF0,0xF1): print("%5d %s %s"%(a,t,", ".join(o)))
        p[0]=e
        for _ in range(u()): [u() for _ in range(5)]
        traits("local")
r=b[8]>>3; i=8+(5+4*r+7)//8+4
while i<len(b):
    h=struct.unpack_from("<H",b,i)[0]; i+=2; n=h&63
    if n==63: n=struct.unpack_from("<I",b,i)[0]; i+=4
    if h>>6==82: e=b.index(0,i+4); BASE=e+1; abc(b[e+1:i+n])
    if h>>6==0: break
    i+=n
