# reads (only reads) the weapons in the running game
import ctypes as C, ctypes.wintypes as W, struct, sys, re
pid=int(sys.argv[1]); BASE=int(sys.argv[2],0); k=C.windll.kernel32; k.OpenProcess.restype=W.HANDLE
h=k.OpenProcess(0x410,0,pid)
class M(C.Structure): _fields_=[('b',C.c_uint64),('ab',C.c_uint64),('ap',W.DWORD),('p',W.DWORD),('sz',C.c_uint64),('st',W.DWORD),('pr',W.DWORD),('ty',W.DWORD),('x',W.DWORD)]
def rd(a,n):
    b=C.create_string_buffer(n); r=C.c_size_t(); ok=k.ReadProcessMemory(W.HANDLE(h),C.c_void_p(BASE+a),b,C.c_size_t(n),C.byref(r)); return b.raw[:r.value]
u=lambda a:(struct.unpack('<I',rd(a,4)) or (0,))[0] if len(rd(a,4))==4 else 0
def st(a): return rd(a,48).split(b'\0')[0].decode('latin1')
a=0x60000000; L=[]
while a<0xC0000000:
    m=M(); k.VirtualQueryEx(W.HANDLE(h),C.c_void_p(BASE+a),C.byref(m),C.c_size_t(C.sizeof(m)))
    e=m.b+m.sz-BASE
    if m.st==0x1000:
        d=rd(a,min(e,0xC0000000)-a)
        for t in (0x8181306c,): 
            for x in re.finditer(re.escape(struct.pack('<I',t)),d):
                if x.start()%4==0: L.append(a+x.start())
    if e<=a: break
    a=e
print(len(L),'weapon objects')
for o in L:
    md=u(o+0x4ec)
    if not md: continue
    lo,hi=u(md+0x60),u(md+0x64); names=[]
    for i in range(0x2c0,0x380,4):
        p=u(o+i)
        if 0x60000000<p<0xC0000000:
            s=st(p)
            if re.fullmatch(r'[A-Za-z]\w{4,}',s): names.append((hex(i),s))
    print(hex(o),'owner',hex(u(o+0x340)),'UPGRADE_MESHES',hex(u(o+0xd2c)),'model',hex(md),'hidden types %08x:%08x'%(hi,lo),names[:4])
