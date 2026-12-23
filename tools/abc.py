"""Lists the ActionScript 3 code of a .gfx / .swf file.  python abc.py FILE [REGEX]  (methods whose text matches)"""
import sys, struct, re, zlib
d = open(sys.argv[1], "rb").read(); b = zlib.decompress(d[8:]) if d[:1] == b"C" else d[8:]; p = (5 + 4 * (b[0] >> 3) + 7) // 8 + 4; R = sys.argv[2] if len(sys.argv) > 2 else ""
class S:
    def __init__(s, b, p=0): s.b, s.p = b, p
    def u8(s): s.p += 1; return s.b[s.p - 1]
    def u(s):
        r = k = 0
        while 1:
            x = s.u8(); r |= (x & 127) << k; k += 7
            if x < 128 or k > 34: return r & 0xFFFFFFFF
    def s24(s): v = int.from_bytes(s.b[s.p:s.p + 3], "little", signed=True); s.p += 3; return v
OP = {}
for l in """02 nop;03 throw;04 getsuper m;05 setsuper m;06 dxns s;07 dxnslate;08 kill u;09 label;0c ifnlt j;0d ifnle j;0e ifngt j;0f ifnge j;10 jump j;11 iftrue j;12 iffalse j;13 ifeq j;14 ifne j;15 iflt j;16 ifle j;17 ifgt j;18 ifge j;19 ifstricteq j;1a ifstrictne j;1b lookupswitch L;1c pushwith;1d popscope;1e nextname;1f hasnext;20 pushnull;21 pushundefined;23 nextvalue;24 pushbyte b;25 pushshort u;26 pushtrue;27 pushfalse;28 pushnan;29 pop;2a dup;2b swap;2c pushstring s;2d pushint i;2e pushuint U;2f pushdouble d;30 pushscope;31 pushnamespace u;32 hasnext2 u u;40 newfunction u;41 call u;42 construct u;43 callmethod u u;44 callstatic u u;45 callsuper m u;46 callproperty m u;47 returnvoid;48 returnvalue;49 constructsuper u;4a constructprop m u;4c callproplex m u;4e callsupervoid m u;4f callpropvoid m u;53 applytype u;55 newobject u;56 newarray u;57 newactivation;58 newclass u;59 getdescendants m;5a newcatch u;5d findpropstrict m;5e findproperty m;60 getlex m;61 setproperty m;62 getlocal u;63 setlocal u;64 getglobalscope;65 getscopeobject b;66 getproperty m;68 initproperty m;6a deleteproperty m;6c getslot u;6d setslot u;70 convert_s;73 convert_i;74 convert_u;75 convert_d;76 convert_b;77 convert_o;78 checkfilter;80 coerce m;82 coerce_a;85 coerce_s;86 astype m;87 astypelate;90 negate;91 increment;92 inclocal u;93 decrement;94 declocal u;95 typeof;96 not;97 bitnot;a0 add;a1 subtract;a2 multiply;a3 divide;a4 modulo;a5 lshift;a6 rshift;a7 urshift;a8 bitand;a9 bitor;aa bitxor;ab equals;ac strictequals;ad lessthan;ae lessequals;af greaterthan;b0 greaterequals;b1 instanceof;b2 istype m;b3 istypelate;b4 in;c0 increment_i;c1 decrement_i;c2 inclocal_i u;c3 declocal_i u;c5 add_i;c6 subtract_i;c7 multiply_i;d0 getlocal0;d1 getlocal1;d2 getlocal2;d3 getlocal3;d4 setlocal0;d5 setlocal1;d6 setlocal2;d7 setlocal3;ef debug b u b u;f0 debugline u;f1 debugfile s""".split(";"): a = l.split(); OP[int(a[0], 16)] = (a[1], a[2:])
def abc(b, name):
    s = S(b, 4); I = [0] + [(lambda v: v - (1 << 32) if v >> 31 else v)(s.u()) for _ in range(max(0, s.u() - 1))]; U = [0] + [s.u() for _ in range(max(0, s.u() - 1))]; n = max(0, s.u() - 1); D = [0.0] + list(struct.unpack_from(f"<{n}d", b, s.p)); s.p += 8 * n
    T = ["*"]
    for _ in range(max(0, s.u() - 1)): l = s.u(); T.append(b[s.p:s.p + l].decode("utf8", "replace")); s.p += l
    N = [""]
    for _ in range(max(0, s.u() - 1)): k = s.u8(); N.append(T[s.u()])
    for _ in range(max(0, s.u() - 1)): [s.u() for _ in range(s.u())]
    M = ["*"]
    for _ in range(max(0, s.u() - 1)):
        k = s.u8()
        if k in (7, 13): x = N[s.u()]; M.append((x + "." if x else "") + T[s.u()])
        elif k in (15, 16): M.append(T[s.u()])
        elif k in (17, 18): M.append("[late]")
        elif k in (9, 14): M.append(T[s.u()]); s.u()
        elif k in (27, 28): s.u(); M.append("[]")
        elif k == 29: q = s.u(); M.append(str(q) + "<" + ",".join(str(s.u()) for _ in range(s.u())) + ">")
        else: raise SystemExit(f"multiname {k}")
    mn = {}
    nm = s.u()
    for i in range(nm):
        pc = s.u(); s.u(); [s.u() for _ in range(pc)]; s.u(); f = s.u8()
        if f & 8: [(s.u(), s.u8()) for _ in range(s.u())]
        if f & 128: [s.u() for _ in range(pc)]
    for _ in range(s.u()): s.u(); [(s.u(), s.u()) for _ in range(s.u())]
    def traits(w):
        for _ in range(s.u()):
            n = M[s.u()]; k = s.u8(); t = k & 15
            if t in (0, 6):
                s.u(); ty = s.u(); v = s.u(); R and 0
                if v: s.u8()
            else:
                s.u(); m = s.u()
                if t in (1, 2, 3): mn[m] = w + "." + {1: "", 2: "get ", 3: "set "}[t] + n
            if k & 0x40: [s.u() for _ in range(s.u())]
    nc = s.u(); C = []
    for i in range(nc):
        n = M[s.u()]; sup = M[s.u()]; f = s.u8()
        if f & 8: s.u()
        [s.u() for _ in range(s.u())]; mn[s.u()] = n + ".constructor (extends " + sup + ")"; C.append(n); traits(n)
    for i in range(nc): mn[s.u()] = C[i] + ".static init"; traits(C[i] + " static")
    for _ in range(s.u()): mn[s.u()] = "script"; traits("script")
    for _ in range(s.u()):
        m = s.u(); [s.u() for _ in range(4)]; l = s.u(); e = s.p + l; a = s.p; o = []
        while s.p < e:
            x = s.p - a; c = s.u8(); q, ar = OP.get(c, ("?%02x" % c, [])); t = []
            for k in ar:
                if k == "L": base = x; y = [s.s24()]; y += [s.s24() for _ in range(s.u() + 1)]; t.append(" ".join(str(base + z) for z in y))
                elif k == "j": z = s.s24(); t.append(str(s.p - a + z))
                elif k == "b": t.append(str(int.from_bytes(bytes([s.u8()]), "little", signed=True)))
                else: v = s.u(); t.append({"m": lambda: M[v], "s": lambda: repr(T[v]), "i": lambda: str(I[v]), "U": lambda: str(U[v]), "d": lambda: str(D[v])}.get(k, lambda: str(v))())
            if q not in ("debug", "debugline", "debugfile"): o.append(f"  {x:5} {q} {', '.join(t)}")
        for _ in range(s.u()): o.append("  catch " + str([s.u() for _ in range(5)]))
        traits("activation"); t = "\n".join(o)
        if re.search(R, t) or re.search(R, mn.get(m, "")): print(f"== method {m} {mn.get(m, '')}"); print(t)
while p < len(b):
    t, = struct.unpack_from("<H", b, p); p += 2; l = t & 63; t >>= 6
    if l == 63: l, = struct.unpack_from("<I", b, p); p += 4
    if t == 82: e = b.index(b"\0", p + 4); print("# code", b[p + 4:e]); abc(b[e + 1:p + l], "")
    p += l
