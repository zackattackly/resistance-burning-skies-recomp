"""Translates the Vita's shader programs (GXP files with USSE code) to GLSL.
Use: python gxp2glsl.py gxps.pickle OUT.bin [DIR]     (DIR: also write each program as text, with the original instructions)
Registers are 32-bit words (uint variables r, p = primary, s = secondary, o = output), the internal registers i0-i2 are four floats each."""
import sys, struct, pickle, os, collections, re
from usse_bits import INSTS
import usse_const as K

T = []
for _n, _p, _f in INSTS:
    _m = _v = 0; _fl = {}
    for _i, _c in enumerate(_p):
        _b = 63 - _i
        if _c in "01": _m |= 1 << _b; _v |= int(_c) << _b
        elif _c in _f: _fl.setdefault(_f[_c], []).append(_b)
    T.append((_n, _m, _v, _fl))
def decode(w):
    for n, m, v, fl in T:
        if w & m == v: return n, {k: sum(((w >> b) & 1) << (len(bs) - 1 - i) for i, b in enumerate(bs)) for k, bs in fl.items()}
    raise ValueError("no such instruction %016x" % w)

# swizzles: x y z w 0 1 2 h(alf); "?" = never seen
V4 = "xxxx yyyy zzzz wwww xyzw yzww xyzz xxyz xyxy xywz zxyw zwzw yzxz xxyy xzww xyz1".split()
V4X = "yzxw zwxy xzwy yyww wyzw wzwz xyzx zzww xwzx yyyx yyyz xzyw xxxy zyxw yyzz zzzy".split()
V3 = "xxx yyy zzz www xyz yzw xxy xyx yyx yyz zxy xzy yzx zyx zzy xy1".split()
V3X = "xyy yxy xxz yxx xy0 x10 000 111 hhh 222 x00 ??? ??? ??? ??? ???".split()
M0 = "xxxx yyyy zzzz wwww xyzw yzxw xyww zwxy".split(); M1 = "xxxx yyyy zzzz wwww xyzw xyyz yyww wyzw".split(); M2 = "xxxx yyyy zzzz wwww xyzw xzww xxyz xyzz".split()
CH = "xyzw012h"
class Opr:
    def __init__(s, bank, num, type="f32", swz="xyzw"): s.bank, s.num, s.type, s.swz, s.neg, s.abs, s.gpi = bank, num, type, swz, 0, 0, 0
SIZE = dict(f32=4, f16=2, u32=4, s32=4, u16=2, s16=2, u8=1, s8=1)
MAXV = dict(u8=255, s8=127, u16=65535, s16=32767)
class Unknown(Exception): pass

class Prog:
    def __init__(s, g):
        s.g = g; s.U = lambda o: struct.unpack_from("<I", g, o)[0]; s.H = lambda o: struct.unpack_from("<H", g, o)[0]
        s.flags = s.U(0x14); s.frag = s.flags & 1; s.lines = []; s.used = collections.defaultdict(set); s.array = set(); s.tmp = 0; s.ind = 1; s.samp = {}; s.texreg = {}; s.gather = 0
        s.inc = [list(range(17)) for _ in range(4)]; s.sec = 0; s.notes = []; s.smpmask = 0; s.ncmask = 0; s.need = set(); s.asm = 0; s.slots = set(); s.slotmap = {}; s.other = getattr(s, 'other', set()); s.final = 0
    def out(s, t): s.lines.append("  " * s.ind + t)
    def t(s): s.tmp += 1; return f"t{s.tmp}"
    # ---- registers
    def reg(s, bank, n):
        if bank == "i": s.used["i"].add(n >> 2); return f"i{n >> 2}.{'xyzw'[n & 3]}"
        s.used[bank].add(n); return f"{bank}[{n}]" if bank in s.array else f"{bank}{n}"
    def dest(s, n, bank, ext, dbl=True, bits=7):
        b = "s?x?"[bank] if ext else "rop?"[bank]; return s.fin(b, (n << 1) & 0xFF if dbl and b != "x" else n, dbl, bits)
    def src(s, n, bank, ext, dbl=True, bits=7):
        b = "1c#2"[bank] if ext else "rops"[bank]; return s.fin(b, (n << 1) & 0xFF if dbl and b not in "c#" else n, dbl, bits)
    def src0(s, n, bank, ext, dbl=True, bits=7): return s.fin(("os" if ext else "rp")[bank], (n << 1) & 0xFF if dbl else n, dbl, bits)
    def fin(s, b, n, dbl, bits):
        lim = (1 << bits) - (8 if dbl else 4)
        if b == "r" and n >= lim: return Opr("i", (n - lim) >> 1 if dbl else n - lim)
        if b == "c" and n & 0x40: b = "g"; n &= ~0x40
        if b == "?": raise Unknown("bank")
        if s.sec and b in "rop": b = "s"
        return Opr(b, n)
    def load(s, o, mask, off=0):
        """Expressions for the channels in mask: floats for float types, uint / int for the others."""
        fl = o.type in ("f32", "f16"); res = []
        for k in range(4):
            if not mask >> k & 1: continue
            i = CH.find(o.swz[k])
            if i < 0: raise Unknown("swizzle")
            if i >= 4: e = ["0.0", "1.0", "2.0", "0.5"][i - 4] if fl else ["0", "1", "2", "0"][i - 4] + ("u" if o.type[0] == "u" else "")
            elif o.bank == "#": e = f"{float(o.num)}" if fl else f"{o.num}u" if o.type[0] == "u" else f"{o.num}"
            elif o.bank == "c":
                if o.type in ("f32", "u32", "s32"):
                    v = (K.F32_1 if i == 1 else K.F32_0)[o.num]; e = s.flt(v) if fl else f"0x{v:X}u" if o.type[0] == "u" else f"int(0x{v:X}u)"
                else:
                    if not fl: raise Unknown("constant as small integer")
                    e = s.flt(struct.unpack("<I", struct.pack("<f", (K.F16_0, K.F16_1, K.F16_2, K.F16_3)[i][o.num]))[0])
            elif o.bank == "g":
                if o.num != 16 or fl: raise Unknown("special register %d" % o.num)
                e = "(gl_FrontFacing ? 0u : 1u)" if o.type[0] == "u" else "(gl_FrontFacing ? 0 : 1)"
            elif o.bank == "i":
                e = s.reg("i", ((o.num + off) << 2) + i)
                if not fl: e = f"floatBitsToUint({e})" if o.type[0] == "u" else f"floatBitsToInt({e})"
            else:
                per = 4 // SIZE[o.type]; n = i // per
                if o.bank in "12":
                    b = "rops"[o.num >> 5 & 3]; s.array.add(b); e = f"{b}[x{o.bank} * 2 + {(o.num & 31) + off + n}]"; s.used[b].add(127 if b != "o" else 60)
                else: e = s.reg(o.bank, o.num + off + n)
                if o.type == "f32": e = f"uintBitsToFloat({e})"
                elif o.type == "f16": e = f"unpackHalf2x16({e}).{'xy'[i & 1]}"
                elif o.type == "s32": e = f"int({e})"
                elif o.type != "u32": w = SIZE[o.type] * 8; e = f"bitfieldExtract({'int(' + e + ')' if o.type[0] == 's' else e}, {i % per * w}, {w})"
            if o.abs: e = f"abs({e})"
            if o.neg: e = f"(-({e}))"
            res.append(e)
        return res
    def flt(s, v):
        f = struct.unpack("<f", struct.pack("<I", v))[0]
        if f != f or f in (float("inf"), float("-inf")) or (f and abs(f) < 1e-30): return f"uintBitsToFloat(0x{v:X}u)"
        r = repr(f); r = r if "." in r or "e" in r else r + ".0"; return f"({r})" if f < 0 else r
    def store(s, o, vals, mask, off=0):
        """vals: one expression per channel in mask, in order."""
        ks = [k for k in range(4) if mask >> k & 1]; v = dict(zip(ks, vals)); fl = o.type in ("f32", "f16")
        if o.bank == "x": s.out(f"x{o.num} = int({vals[0]});"); return
        if o.bank == "i":
            for k in ks: s.out(f"{s.reg('i', ((o.num + off) << 2) + k)} = {v[k] if fl else 'uintBitsToFloat(uint(' + v[k] + '))'};")
            return
        if o.bank not in "rops": raise Unknown("store to " + o.bank)
        if SIZE[o.type] == 4:
            for k in ks:
                s.texreg.pop((o.bank, o.num + off + k), None)
                s.out(f"{s.reg(o.bank, o.num + off + k)} = {'floatBitsToUint(' + v[k] + ')' if fl else 'uint(' + v[k] + ')'};")
            return
        per = 4 // SIZE[o.type]; w = SIZE[o.type] * 8
        for n in range(4 // per):
            c = [k for k in ks if k // per == n]
            if not c: continue
            r = s.reg(o.bank, o.num + off + n); s.texreg.pop((o.bank, o.num + off + n), None)
            if o.type == "f16" and len(c) == 2: s.out(f"{r} = packHalf2x16(vec2({v[c[0]]}, {v[c[1]]}));"); continue
            for k in c: s.out(f"{r} = bitfieldInsert({r}, {'packHalf2x16(vec2(' + v[k] + ', 0.0))' if o.type == 'f16' else 'uint(' + v[k] + ')'}, {k % per * w}, {w});")
    def hold(s, vals, ty="float"):
        """Work the values out before any register is written."""
        n = [s.t() for _ in vals]; s.out(f"{ty} " + ", ".join(f"{a} = {b}" for a, b in zip(n, vals)) + ";"); return n
    def off(s, idx, o, j, mode=3, mul=2):
        if o.bank == "i" and mode in (1, 2): return j
        if o.gpi: return 0
        if mode in (0, 2): return j if o.bank == "i" else j * 4
        if mode == 1: return 0
        return s.inc[idx][j] * (mul if o.bank in "rops12" else 1)
    # ---- instructions
    def wmask(s, o, m, f16):
        if o.bank == "i": return m
        return (3 if m & 1 else 0) | (12 if m & 4 else 0) if f16 else m & 3
    def mod(s, o, m): o.neg = m & 1; o.abs = m >> 1 & 1
    def i_vmad2(s, f):
        ty = "f16" if f["dat_fmt"] else "f32"; d = s.dest(f["dest_n"], f["dest_bank"], 0); a = s.src0(f["src0_n"], f["src0_bank"], 0); b = s.src(f["src1_n"], f["src1_bank"], f["src1_bank_ext"]); c = s.src(f["src2_n"], f["src2_bank"], f["src2_bank_ext"])
        for o in (a, b, c, d): o.type = ty
        a.swz = M0[f["src0_swiz_bits01"] | f["src0_swiz_bits2"] << 2]; b.swz = M1[f["src1_swiz_bits01"] | f["src1_swiz_bit2"] << 2]; c.swz = M2[f["src2_swiz"]]
        a.abs = f["src0_abs"]; s.mod(b, f["src1_mod"]); s.mod(c, f["src2_mod"]); m = s.wmask(d, f["dest_mask"], f["dat_fmt"])
        s.store(d, s.hold([f"fma({x}, {y}, {z})" for x, y, z in zip(s.load(a, m), s.load(b, m), s.load(c, m))]), m)
    def vec(s, n, ext, three): return ((V3X if ext else V3)[n] + "x") if three else (V4X if ext else V4)[n]
    def i_vmad(s, f):
        three = not f["opcode2"]; d = s.dest(f["dest_n"], f["dest_bank"], f["dest_use_bank_ext"]); b = s.src(f["src1_n"], f["src1_bank"], f["src1_bank_ext"]); a = Opr("i", f["gpi0_n"]); c = Opr("i", f["gpi1_n"])
        b.swz = s.vec(f["src1_swiz"], f["src1_swiz_ext"], three); a.swz = s.vec(f["gpi0_swiz"], f["gpi0_swiz_ext"], three); c.swz = s.vec(f["gpi1_swiz"], f["gpi1_swiz_ext"], three)
        b.abs, b.neg, a.abs, a.neg, c.abs, c.neg = f["src1_abs"], f["src1_neg"], f["gpi0_abs"], f["gpi0_neg"], f["gpi1_abs"], f["gpi1_neg"]; m = f["write_mask"]
        if f["repeat_count"]: raise Unknown("vmad repeat")
        s.store(d, s.hold([f"fma({x}, {y}, {z})" for x, y, z in zip(s.load(a, m), s.load(b, m), s.load(c, m))]), m)
    def i_vdp(s, f):
        three = not f["opcode2"]; d = s.dest(f["dest_n"], f["dest_bank"], f["dest_use_bank_ext"]); a = s.src(f["src1_n"], f["src1_bank"], f["src1_bank_ext"]); b = Opr("i", f["gpi0_n"]); b.gpi = 1
        b.swz = s.vec(f["gpi0_swiz"], 0, three); a.swz = "".join(CH[f["src1_swiz_" + c]] for c in "xyzw"); a.neg, a.abs, b.abs = f["src1_neg"], f["src1_abs"], f["gpi0_abs"]; m = f["write_mask"]; n = 3 if three else 4
        for j in range(f["repeat_count"] + 1):
            x = s.load(a, (1 << n) - 1, s.off(1, a, j, f["repeat_mode"])); y = s.load(b, (1 << n) - 1, s.off(2, b, j, f["repeat_mode"]))
            h = s.hold([f"dot(vec{n}({', '.join(x)}), vec{n}({', '.join(y)}))"]); s.store(d, h * bin(m).count("1"), m); m = (m << 1 | m >> 3) & 15
    OPS = "mul add frc dsx dsy min max dp".split()
    def alu(s, op, a, b, m):
        if op == "dp": return [f"dot(vec4({', '.join(s.load(a, 15))}), vec4({', '.join(s.load(b, 15))}))"] * bin(m).count("1")
        r = []
        for p, q in zip(s.load(a, m), s.load(b, m)):
            r.append(f"{p} * {q}" if op == "mul" else f"{p} + {q}" if op == "add" else (f"fract({p})" if p == q else f"{p} - floor({q})") if op == "frc" else f"dFdx({p})" if op == "dsx" else f"dFdy({p})" if op == "dsy" else f"{op}({p}, {q})")
        return r
    def i_v32nmad(s, f, ty="f32"):
        d = s.dest(f["dest_n"], f["dest_bank_sel"], f["dest_bank_ext"]); a = s.src(f["src1_n"], f["src1_bank_sel"], f["src1_bank_ext"]); b = s.src(f["src2_n"], f["src2_bank_sel"], f["src2_bank_ext"])
        for o in (a, b, d): o.type = ty
        s.mod(a, f["src1_mod"]); b.abs = f["src2_mod"]; e = f["src1_swiz_0_6"] | f["src1_swiz_7_8"] << 7 | f["src1_swiz_9"] << 9 | f["src1_swiz_10_11"] << 10
        a.swz = "".join(CH[e >> 3 * k & 7] for k in range(4)); b.swz = V4[f["src2_swiz"]]; m = f["dest_mask"]
        s.store(d, s.hold(s.alu(s.OPS[f["op2"]], a, b, m)), m)
    def i_v16nmad(s, f): s.i_v32nmad(f, "f16")
    def i_vcomp(s, f):
        d = s.dest(f["dest_n"], f["dest_bank"], f["dest_bank_ext"], True, 8); a = s.src(f["src1_n"], f["src1_bank"], f["src1_bank_ext"], True, 8); a.type = ("f32", "f16")[f["src_type"]]; d.type = ("f32", "f16")[f["dest_type"]]; s.mod(a, f["src1_mod"]); m = f["write_mask"]
        for j in range(f["repeat_count"] + 1):
            x = s.load(a, 1 << f["src_comp"], s.off(1, a, j))[0]; h = s.hold([("1.0 / %s", "inversesqrt(%s)", "log2(%s)", "exp2(%s)")[f["op2"]] % x]); s.store(d, h * bin(m).count("1"), m, s.off(3, d, j))
    MT = ["s8", "s16", "s32", "c10", "f16", "f32", "u8", "u16"]
    def i_vmov(s, f):
        ty = s.MT[f["move_data_type"]]; dbl = ty in ("f16", "f32"); bits = 7 if dbl else 6
        if ty == "c10" or f["move_type"] > 1: raise Unknown("vmov type")
        d = s.dest(f["dest_n"], f["dest_bank_sel"], f["dest_bank_ext"], dbl, bits); a = s.src(f["src1_n"], f["src1_bank_sel"], f["src1_bank_ext"], dbl, bits); m = s.wmask(d, f["dest_mask"], ty == "f16") if dbl else 1
        if dbl: a.swz = V4[f["src0_swiz"]]
        a.type = d.type = ty; mul = 2 if dbl else 1
        if f["move_type"]:
            c = s.src0(f["src0_n"], f["src0_bank_sel"], f["end_or_src0_bank_ext"], dbl, bits); b = s.src(f["src2_n"], f["src2_bank_sel"], f["src2_bank_ext"], dbl, bits); b.swz = a.swz; c.type = b.type = ty
            if f["src0_comp_sel"]: c.swz = a.swz
        for j in range(f["repeat_count"] + 1):
            v = s.load(a, m, s.off(1, a, j, 3, mul))
            if f["move_type"]:
                z = "0.0" if dbl else "0u" if ty[0] == "u" else "0"; op = ("==", "!=", "<", "<=")[f["test_bit_2"] << 1 | f["test_bit_1"]]
                v = [f"{c0} {op} {z} ? {x} : {y}" for c0, x, y in zip(s.load(c, m, s.off(0, c, j, 3, mul)), v, s.load(b, m, s.off(2, b, j, 3, mul)))]
            s.store(d, s.hold(v, "float" if dbl else "int" if ty[0] == "s" else "uint"), m, s.off(3, d, j, 3, mul))
    PT = ["u8", "s8", "o8", "u16", "s16", "f16", "f32", "c10"]
    def i_vpck(s, f):
        st, dt = s.PT[f["src_fmt"]], s.PT[f["dest_fmt"]]; sf = st[0] == "f"; df = dt[0] == "f"; n1 = f["src1_n"]; gt = lambda t: "float" if t[0] == "f" else "uint" if t[0] == "u" else "int"
        if "o8" in (st, dt) or "c10" in (st, dt): raise Unknown("vpck type")
        if not sf: n1 = f["comp0_sel_bit1"] | n1 << 1
        d = s.dest(f["dest_n"], f["dest_bank_sel"], f["dest_bank_ext"], False); a = s.src(n1, f["src1_bank_sel"], f["src1_bank_ext"], sf); a.type = st; d.type = dt; m = f["dest_mask"]
        c0 = f["comp_sel_0_bit0"] | ((f["comp0_sel_bit1"] if st == "f32" else f["src2_n"]) & 1) << 1; sw = [c0, f["comp_sel_1"], f["comp_sel_2"], f["comp_sel_3"]]; ks = [k for k in range(4) if m >> k & 1]
        if not ((sf and df) or (f["scale"] and "u8" in (st, dt))):
            two = "u8" in (st, dt) and m == 15; q = list(sw)
            for j, k in enumerate(ks): q[k] = sw[k % 2] if two else sw[j]
            sw = q
        a.swz = "".join("xyzw"[c] for c in sw); b = s.src(f["src2_n"], f["src2_bank_sel"], f["src2_bank_ext"]) if st == "f32" else None
        two = b and b.bank != "#" and ((b.bank, b.num) != (a.bank, a.num) or a.swz[:len(ks)] != "xyzw"[:len(ks)] or ks != list(range(len(ks))))
        for j in range(f["repeat_count"] + 1):
            o1 = s.off(1, a, j, 3, 2 if sf else 1)
            if two:                                                            # 32-bit sources come in two halves: xy from the first, zw from the second register
                v = []
                for k in ks: x = Opr(a.bank, a.num) if sw[k] < 2 else Opr(b.bank, b.num); x.swz = "xyxy"[sw[k]] * 4; v += s.load(x, 1, o1 if sw[k] < 2 else s.off(2, b, j))
            else: v = s.load(a, m, o1)
            if df and not sf: v = [f"float({x}) / {MAXV[st]}.0" if f["scale"] else f"float({x})" for x in v]
            if sf and not df:
                w = MAXV[dt]; lo = "0.0" if dt[0] == "u" else f"-{w if f['scale'] else w + 1}.0"
                v = [f"{gt(dt)}({'roundEven(' if f['scale'] else ''}clamp({x}{f' * {w}.0' if f['scale'] else ''}, {lo}, {w}.0){')' if f['scale'] else ''})" for x in v]
            if not sf and not df and st[0] != dt[0]: v = [f"{gt(dt)}({x})" for x in v]
            h = s.hold(v, gt(dt)); m2 = m
            if dt in ("u16", "s16") and d.bank in "rops":                      # the other half of a written register becomes 0
                vv = dict(zip(ks, h))
                for i in (0, 2):
                    if m >> i & 1 and not m >> (i + 1) & 1: vv[i + 1] = "0"; m2 |= 2 << i
                h = [vv[k] for k in sorted(vv)]
            s.store(d, h, m2, s.off(3, d, j, 3, 1))
    def test(s, f, m):
        dbl = f["alu_sel"] == 0; bits = 8 if dbl else 7; op = {(0, 14): "sub", (0, 2): "add", (2, 8): "sub", (3, 0): "and"}.get((f["alu_sel"], f["alu_op"]))
        if not op: raise Unknown("test operation")
        a = s.src(f["src1_n"], f["src1_bank"], f["src1_ext"], dbl, bits); b = s.src(f["src2_n"], f["src2_bank"], f["src2_ext"], dbl, bits); a.type = b.type = ("f32" if f["prec"] else "f16") if dbl else "u8" if f["alu_sel"] == 2 else "u32"
        if dbl and f["src2_vscomp"]: b.swz = "xxxx"
        a.neg = f.get("src1_neg", f.get("test_flag_2")); x, y = s.load(a, m), s.load(b, m); z, g = f["zero_test"], f["sign_test"]
        if op == "add": x = [f"({p} + {q})" for p, q in zip(x, y)]; y = ["0.0"] * len(x)
        if op == "and": x = [f"({p} & {q})" for p, q in zip(x, y)]; y = ["0u"] * len(x)
        if a.type == "u8": x = [f"int({p})" for p in x]; y = [f"int({p})" for p in y]
        if z == 0:
            if not f["test_crcomb_and"] or g == 0: return ["true"] * len(x)
            return [f"{p} {'<' if g == 1 else '>='} {q}" for p, q in zip(x, y)]
        if g == 3 or z == 3: raise Unknown("sign test")
        return [f"{p} {(('==', '<=', '>=') if z == 1 else ('!=', '<', '>'))[g]} {q}" for p, q in zip(x, y)]
    def i_vtst(s, f):
        if f["chan_cc"] > 3 or f["rpt_count"]: raise Unknown("vtst")
        s.used["q"].add(f["pdst_n"]); s.out(f"q{f['pdst_n']} = {s.test(f, 1 << f['chan_cc'])[0]};")
    def i_vtstmsk(s, f):
        if f["tst_mask_type"] != 2 or f["alu_sel"]: raise Unknown("vtstmsk")
        d = s.dest(f["dest_n"], f["dest_bank"], f["dest_ext"], True, 8); d.type = "f32" if f["prec"] else "f16"; s.store(d, s.hold([f"{t} ? 1.0 : 0.0" for t in s.test(f, 15)]), 15)
    def i_vbw(s, f):
        d = s.dest(f["dest_n"], f["dest_bank"], f["dest_ext"], False); a = s.src(f["src1_n"], f["src1_bank"], f["src1_ext"], False); b = s.src(f["src2_n"], f["src2_bank"], f["src2_ext"], False)
        w = 16 if f["bitwise_partial"] else 32; a.type = b.type = d.type = "u16" if w == 16 else "u32"; full = (1 << w) - 1; rot = f["src2_rot"] & (w - 1)
        op = {(2, 0): "&", (2, 1): "|", (3, 0): "^", (3, 1): "^", (4, 0): "<<", (5, 0): ">>", (5, 1): "asr"}.get((f["op1"], f["op2"]))
        if not op: raise Unknown("vbw")
        for j in range(f["repeat_count"] + 1):
            o1 = s.off(1, a, j, 3, 1); x = s.load(a, 1, o1)[0]; od = s.off(3, d, j, 3, 1); cv = None
            if b.bank == "#":
                cv = f["src2_n"] | f["src2_sel"] << 7 | f["src2_exth"] << 14
                if rot: cv = (cv << rot | cv >> (w - rot)) & full
                if f["src2_invert"]: cv ^= full
                cv &= full; y = f"0x{cv:X}u"
            else:
                y = s.load(b, 1, s.off(2, b, j, 3, 1))[0]
                if rot: y = f"(({y} << {rot}) | ({y} >> {w - rot}))"
                if f["src2_invert"]: y = f"(~{y})"
                if w == 16 and (rot or f["src2_invert"]): y = f"({y} & 0xFFFFu)"
            mv = (op in "|^" and cv == 0) or (op == "&" and cv == full); tx = s.texreg.get((a.bank, a.num + o1), s.samp.get(a.num + o1) if a.bank == 's' else None) if mv else None
            s.store(d, [x if mv else f"int({x}) >> {y}" if op == "asr" else f"{x} {op} {y}"], 1, od)
            if tx is not None: s.texreg[(d.bank, d.num + od)] = tx
    def ops3(s, f, n="_n"):
        return s.dest(f["dest" + n], f["dest_bank"], f["dest_bank_ext"], False), s.src0(f["src0" + n], f["src0_bank"], f.get("src0_bank_ext", 0), False), s.src(f["src1" + n], f["src1_bank"], f["src1_bank_ext"], False), s.src(f["src2" + n], f["src2_bank"], f["src2_bank_ext"], False)
    def i_i32mad(s, f):
        if f["repeat_count"]: raise Unknown("i32mad repeat")
        d, a, b, c = s.ops3(f); t = "s" if f["is_signed"] else "u"; a.type = b.type = t + "16"; d.type = t + "32"; c.type = d.type if f["src2_type"] == 2 else t + "16"
        s.store(d, [f"{s.load(a, 1 << f['src0_high'])[0]} * {s.load(b, 1 << f['src1_high'])[0]} + {s.load(c, 2 if f['src2_type'] != 2 and f['src2_high'] else 1)[0]}"], 1)
    def i_i16mad(s, f):
        d, a, b, c = s.ops3(f); t = "s" if f["mode"] >= 2 else "u"; a.type = d.type = t + "16"; b.type = t + ("8" if f["src1_format"] == 1 else "16"); c.type = t + ("8" if f["src2_format"] == 1 else "16")
        s.store(d, [f"{s.load(a, 1)[0]} * {s.load(b, 2 if f['sel1h_upper8'] and f['src1_format'] else 1)[0]} + {s.load(c, 2 if f['sel2h_upper8'] and f['src2_format'] else 1)[0]}"], 1)
    def i_i32mad2(s, f):
        ops = d, a, b, c = s.ops3(f)
        for o in ops: o.type = "s32" if f["is_signed"] else "u32"
        if f["count"] or f["sn"]: s.notes.append("i32mad2 count/sn")
        s.store(d, [f"{s.load(a, 1)[0]} * {'-' if f['negative_src1'] else ''}{s.load(b, 1)[0]} {'-' if f['negative_src2'] else '+'} {s.load(c, 1)[0]}"], 1)
    def i_i8mad(s, f):
        ops = d, a, b, c = s.ops3(f, "_num")
        for o in ops: o.type = "u8"
        if any(f[k] for k in ("amod0", "amod1", "amod2", "cmod0", "cmod1", "cmod2", "csel0", "asel0", "repeat_count")): s.notes.append("i8mad modifiers")
        if f["csel1"]: b.swz = "wwww"
        if f["csel2"]: c.swz = "wwww"
        s.store(d, s.hold([f"{y} * {z} {'-' if f['src0_neg'] else '+'} {x}" for x, y, z in zip(s.load(a, 15), s.load(b, 15), s.load(c, 15))], "uint"), 15)
    def i_sop2(s, f): s.notes.append("sop2 left out")
    def i_limm(s, f):
        d = s.dest(f["dest_num"], f["dest_bank"], f["dest_bank_ext"], False); d.type = "u32"; s.store(d, [f"0x{f['imm_value_first_21bits'] | f['imm_value_bits21to25'] << 21 | f['imm_value_bits26to31'] << 26:X}u"], 1)
    def i_smlsi(s, f):
        for i, k in ((3, "dest"), (0, "src0"), (1, "src1"), (2, "src2")):
            v = f[k + "_inc"]; s.inc[i] = [v >> 2 * j & 3 for j in range(4)] + [0] * 13 if f[k + "_inc_mode"] else [j * (v - 256 if v > 127 else v) for j in range(17)]
    def i_kill(s, f):
        p = f["pred"]; s.used["q"].add({2: 1}.get(p, 0)); s.out(("" if not p else f"if ({('', '!q0', '!q1', 'q0')[p]}) ") + "discard;")
    def i_depthf(s, f): s.out(f"gl_FragDepth = {s.load(s.src0(f['src0_n'], f['src0_bank'], f['src0_bank_ext']), 1)[0]};")
    def i_nop(s, f): pass
    i_phas = i_spec = i_nop
    def i_vldst(s, f):
        if f["op1"] != 1 or f["data_type"]: raise Unknown("vldst")
        _, a, b, c = (None, s.src0(f["src0_n"], f["src0_bank"], f["src0_bank_ext"], False), s.src(f["src1_n"], f["src1_bank"], f["src1_bank_ext"], False), s.src(f["src2_n"], f["src2_bank"], f["src2_bank_ext"], False)); n = f["mask_count"] + 1
        bank = "s" if s.sec else "p" if f["dest_bank_primattr"] else "r"; b.type = c.type = "s32"; buf = s.ptr.get(a.num) if a.bank == "s" else None
        dyn = []
        if buf is None:                                                        # a computed address: only uniforms are addressed like that (their pointer registers hold the plain offset)
            if s.nores: raise Unknown("computed address in a program without uniform buffer")
            a.type = "s32"; dyn = [s.load(a, 1)[0]]; buf = (14, 0)
        res, base = buf; k = base + (0 if f["moe_expand"] else 4) + (b.num * 4 if b.bank == "#" else 0) + (c.num if c.bank == "#" else 0)
        if res == 14:
            dyn += [f"{s.load(b, 1)[0]} - 0x10000"] if b.bank != "#" else []
            if c.bank != "#": dyn.append(s.load(c, 1)[0])
            if dyn: h = s.hold([f"({' + '.join(dyn)} + {k}) >> 2"], "int")[0]; v = [f"u[{h}{f' + {j}' if j else ''}]" for j in range(n)]; s.need.add("dyn")
            else: v = [f"u[{(k >> 2) + j}]" for j in range(n)]; s.umax = max(s.umax, (k >> 2) + n)
            for j in range(n): s.texreg.pop((bank, f["dest_n"] + j), None); s.out(f"{s.reg(bank, f['dest_n'] + j)} = {v[j]};")
            return
        if b.bank != "#" or c.bank != "#": raise Unknown("computed address in buffer %d" % res)
        for j in range(n):
            if res == 16: s.out(f"{s.reg(bank, f['dest_n'] + j)} = 0x{struct.unpack_from('<I', s.g, 0x68 + s.U(0x68) + k + 4 * j)[0]:X}u;")
            else: q = (k >> 2) + j; s.slots |= {q >> 2} if q & 3 == 0 else set(); s.texreg[(bank, f["dest_n"] + j)] = -1 - (q >> 2)
    def i_smp(s, f):
        a = s.src0(f["src0_n"], f["src0_bank"], f["src0_ext"], True, 8); a.type = ("f32", "f16", "c10")[f["src0_type"]]; b = s.src(f["src1_n"], f["src1_bank"], f["src1_ext"], True, 8); q = [s.texreg.get((b.bank, b.num + j), s.samp.get(b.num + j) if b.bank == "s" else None) for j in range(4)]; u = next((x for x in q if x is not None and x >= 0), None)
        if u is None and q[0] is not None: u = s.slotmap.get(-1 - q[0], 0)
        if u is None: raise Unknown("sampler in %s%d" % (b.bank, b.num))
        bank = "r" if not f["dest_use_pa"] else "s" if s.sec else "p"; d = Opr(bank, f["dest_n"], ("?", "?", "f16", "f32")[f["fconv_type"]]); cube = f["dim"] == 2
        if d.type == "?" or f["dim"] == 0 or f["sb_mode"] not in (0, 3): raise Unknown("smp form")
        s.tex(u, cube); xy = f"vec{3 if cube else 2}({', '.join(s.load(a, 7 if cube else 3))})"; lm = f["lod_mode"]
        if lm: c = s.src(f["src2_n"], f["src2_bank"], f["src2_ext"], True, 8); c.type = a.type
        if f["sb_mode"] == 3:                                                  # the four texels around the point, then how much each of them counts
            h, w = s.t(), s.t(); s.out(f"vec4 {h} = textureGather(T{u}, {xy}); vec2 {w} = fract({xy} * vec2(textureSize(T{u}, 0)) - 0.5);"); d2 = Opr(bank, f["dest_n"] + (4 if d.type == "f32" else 2), "f16"); s.gather = 1
            s.store(d, [f"{h}.{c}" for c in "wzyx"], 15);    # the texels in the reverse of GL's order: the game's code weighs texel k with weight 3 - k (dot(i.wzyx, weights)) s.store(d2, [f"(1.0 - {w}.x) * {w}.y", f"{w}.x * {w}.y", f"{w}.x * (1.0 - {w}.y)", f"(1.0 - {w}.x) * (1.0 - {w}.y)"], 15); return
        if lm == 0: e = f"texture(T{u}, {xy})"
        elif lm in (1, 2): e = f"{'texture' if lm == 1 else 'textureLod'}(T{u}, {xy}, {s.load(c, 1)[0]})"
        else:
            g1, g2 = (s.load(c, 7), s.load(c, 7, 4 if c.type == "f32" else 2)) if cube else (s.load(c, 3), s.load(c, 12)); n = 3 if cube else 2; e = f"textureGrad(T{u}, {xy}, vec{n}({', '.join(g1)}), vec{n}({', '.join(g2)}))"
        # a texture read writes only as many channels as the texture has (the compiler counts on it): nc = channels per unit, set by the renderer
        h = s.t(); s.out(f"vec4 {h} = {e};"); s.ncmask |= 1 << u; per = 4 // SIZE[d.type]
        for n in range(4 // per):
            r = s.reg(d.bank, d.num + n); s.texreg.pop((d.bank, d.num + n), None); v = f"floatBitsToUint({h}.{'xyzw'[n]})" if per == 1 else f"packHalf2x16({h}.{('xy', 'zw')[n]})"
            s.out(f"{r} = {v};" if n == 0 else f"if (nc({u}) > {n * per}) {r} = {v};")
    def tex(s, u, cube):
        s.smpmask |= 1 << u
        if s.tused.setdefault(u, cube) != cube and s.final: raise Unknown("texture unit used as 2D and cube")
    # ---- control flow
    def run(s, code):
        s.code = [(w,) + decode(w) for w in code]; s.tgt = {}; s.done = set()
        for i, (w, n, f) in enumerate(s.code):
            if n == "br": o = f["br_off"]; s.tgt[i] = i + (o - (1 << 20) if o >> 19 else o)
        s.region(0, len(s.code))
    def cond(s, p, neg=0):
        if p == 7 or p == 0: raise Unknown("predicate %d" % p)
        i = p - 1 if p < 5 else p - 5; s.used["q"].add(i); return ("!" if (p >= 5) ^ neg else "") + f"q{i}"
    def region(s, a, b):
        i = a
        while i < b:
            back = [j for j, t in s.tgt.items() if t == i and i < j < b and j not in s.done]
            if back:                                                           # a loop: a later branch in this region comes back here
                j = max(back); s.done.update(back); s.out("for (int guard = 0; guard < 4096; guard++) {"); s.ind += 1; s.loops.append(j + 1); s.region(i, j); s.loops.pop(); p = s.code[j][2]["pred"]
                if p: s.out(f"if ({s.cond(p, 1)}) break;")
                s.ind -= 1; s.out("}"); i = j + 1; continue
            w, n, f = s.code[i]
            if n != "br": s.one(i, n, f); i += 1; continue
            t = s.tgt[i]; p = f["pred"]
            if t == i + 1: i += 1; continue
            if s.loops and t == s.loops[-1]: s.out(("" if not p else f"if ({s.cond(p)}) ") + "break;"); i += 1; continue
            if t > b or t <= i: raise Unknown("a branch leaves its block")
            if not p: i = t; continue                                          # what follows can't be reached
            s.out(f"if ({s.cond(p, 1)}) {{"); s.ind += 1; l = t - 1
            if l > i and s.code[l][1] == "br" and s.code[l][2]["pred"] == 0 and t < s.tgt[l] <= b:
                e = s.tgt[l]; tr = dict(s.texreg); s.region(i + 1, l); s.ind -= 1; s.out("} else {"); s.ind += 1; s.texreg = tr; s.region(t, e); i = e
            else: s.region(i + 1, t); i = t
            s.ind -= 1; s.out("}")
    def one(s, i, n, f):
        p = f.get("pred", 0)
        if s.asm: s.out(f"// {i}: {n} " + " ".join(f"{k}={v}" for k, v in f.items() if v))
        if p and n != "kill":
            if n in ("vmad", "vdp", "v32nmad", "v16nmad"): p = {1: 1, 2: 2, 3: 3, 4: 5, 5: 6}.get(p, 7)
            elif n in ("vmad2", "sop2", "i16mad", "i32mad", "i8mad", "depthf"): p = {1: 1, 2: 2, 3: 5}[p]
            s.out(f"if ({s.cond(p)}) {{"); s.ind += 1; getattr(s, "i_" + n)(f); s.ind -= 1; s.out("}"); return
        getattr(s, "i_" + n)(f)
    # ---- the whole program
    def build(s, asm=0):
        for k in range(3):                                                     # the later passes know the register files that are indexed as arrays and the texture slots in use
            arr = set(s.array); sl = sorted(s.slots); s.__init__(s.g); s.array = arr; s.asm = asm; s.final = k == 2
            if sl:                                                             # textures read through the texture buffer: its slots, in order, are the units that come no other way
                left = sorted(ri for _, bf, sem, _, ri in s.params() if bf & 15 == 2 and ri not in s.other)
                if len(left) != len(sl): raise Unknown("%d texture slots for %d textures" % (len(sl), len(left)))
                s.slotmap = dict(zip(sl, left))
            s.body()
        return s.text()
    def params(s):
        for i in range(s.U(0x24)): yield struct.unpack_from("<iHHII", s.g, 0x28 + s.U(0x28) + 16 * i)
    def body(s):
        g, U, H = s.g, s.U, s.H; s.ptr = {}; s.umax = 0; s.tused = {}; s.loops = []; cont = {}; s.nores = 1
        for i in range(U(0x90)): k, _, sa, n = struct.unpack_from("<4H", g, 0x94 + U(0x94) + 8 * i); cont[k] = (sa, n)
        base = cont.get(19, (0, 0))[0]; V = s.V = 0x2C + U(0x2C); s.attrs = []; s.start = []
        for i in range(U(0x78)): rb, o, v = struct.unpack_from("<HHi", g, 0x7C + U(0x7C) + 8 * i); s.ptr[base + o] = (rb, v); s.nores &= rb != 14; s.start += [("s", base + o, f"uint({v})")] if rb == 14 else []
        for i in range(U(0x80)):
            r, o = struct.unpack_from("<HH", g, 0x84 + U(0x84) + 4 * i)
            s.samp[base + o] = r // 4; s.other.add(r // 4)
        for no, bf, sem, arr, ri in s.params():
            cat, ty, cc = bf & 15, bf >> 4 & 15, bf >> 8 & 15
            if cat == 0: s.attrs.append((ri, ty, cc, arr, U(V + 8 + (4 if ri > 31 else 0)) >> (ri & 31) & 1))
            if cat == 1:
                if bf >> 12 != 14: raise Unknown("uniform in buffer %d" % (bf >> 12))
                sz = cc * (4, 2, 1, 4, 4, 2, 2, 1, 1)[ty]
                if arr != 1: sz = (sz + 7 & ~7) if cc != 1 and ty < 3 else sz + 3 & ~3
                s.umax = max(s.umax, ri + (arr * sz + 3) // 4)
        if 14 in cont:
            sa, n = cont[14]; s.umax = max(s.umax, n); s.start += [("s", sa + j, f"u[{j}]") for j in range(n)]
        lit = cont.get(16, cont.get(19))
        for i in range(U(0x70)): o, v = struct.unpack_from("<II", g, 0x74 + U(0x74) + 8 * i); s.start.append(("s", lit[0] + o, f"0x{v:X}u"))
        s.vin = []; s.pre = []
        if s.frag: s.frag_in()
        else:
            for l, (ri, ty, cc, arr, rf) in enumerate(s.attrs):
                if arr != 1: raise Unknown("attribute array")
                if rf or ty == 7:
                    s.vin.append(f"layout(location = {l}) in uvec4 a{l};"); s.pre += [("p", ri + k, f"a{l}.{'xyzw'[k]}") for k in range((cc * (4, 2, 1, 4, 4, 2, 2, 1, 1)[ty] + 3) // 4)] if rf else [("p", ri, f"(a{l}.x | a{l}.y << 8 | a{l}.z << 16 | a{l}.w << 24)")]
                elif ty == 0: s.vin.append(f"layout(location = {l}) in vec4 a{l};"); s.pre += [("p", ri + k, f"floatBitsToUint(a{l}.{'xyzw'[k]})") for k in range(cc)]
                elif ty == 1: s.vin.append(f"layout(location = {l}) in vec4 a{l};"); s.pre += [("p", ri + k, f"packHalf2x16(a{l}.{('xy', 'zw')[k]})") for k in range((cc + 1) // 2)]
                else: raise Unknown("attribute type %d" % ty)
        a = 0x48 + U(0x48); n = (0x4C + U(0x4C) - a) // 8; s.sec = 1
        if n > 0: s.run([struct.unpack_from("<Q", g, a + 8 * j)[0] for j in range(n)])
        a = 0x40 + U(0x40); s.sec = 0; s.inc = [list(range(17)) for _ in range(4)]; s.run([struct.unpack_from("<Q", g, a + 8 * j)[0] for j in range(U(0x3C))])
        s.frag_out() if s.frag else s.vert_out()
    def frag_in(s):
        d = s.V + 16 + s.U(s.V + 16); pa = 0; s.needv = set()
        for i in range(s.H(s.V + 12)):
            a, r, sz, ci = struct.unpack_from("<4I", s.g, d + 16 * i)
            if a & 0x4000F000 != 0xF000:
                k = a >> 12 & 15; n = (a >> 22 & 3) + 1; ty = a & 0x30100000
                if a & 0x40000000: raise Unknown("sprite coordinates")
                if k == 13: v = "gl_FragCoord"
                else: l = {10: 0, 11: 1, 12: 2}.get(k, 3 + k); s.needv.add(l); v = f"v{l}"
                if k in (10, 11) and ty == 0: s.pre.append(("p", pa, f"packUnorm4x8({v})"))
                elif ty == 0x20000000: s.pre += [("p", pa + j, f"packHalf2x16({v}.{('xy', 'zw')[j]})") for j in range((n + 1) // 2)]
                elif ty == 0x10000000: raise Unknown("fixed-point input")
                else: s.pre += [("p", pa + j, f"floatBitsToUint({v}.{'xyzw'[j]})") for j in range(n)]
                pa += (sz >> 4 & 3) + 1
            t = a & 0x40F
            if t != 0xF:
                cube = any(bf & 15 == 2 and ri == r and sem >> 12 & 1 for _, bf, sem, _, ri in s.params())
                s.other.add(r); s.tex(r, cube); s.needv.add(3 + t); v = f"v{3 + t}"; sw = a & 0x300; ct = ci >> 4 & 3; n = (sz >> 6 & 3) + 1
                e = f"texture(T{r}, {v}.xyz)" if cube else f"texture(T{r}, {v}.xy)" if sw == 0x100 else f"textureProj(T{r}, {v}.{'xyz' if sw == 0x300 else 'xyw'})"
                if ct not in (2, 3): raise Unknown("texture input type")
                s.pre.append(("tex", pa, "f16" if ct == 2 else "f32", e, r, n)); pa += n
        if s.flags >> 7 & 1:
            ty = s.g[s.V + 10]; s.need.add("fb"); s.pre.append(("fb", {1: "f16", 0: "f32", 7: "u8", 8: "s8"}.get(ty)))
            if ty in (3, 4): s.need.add("ot")
    def frag_out(s):
        ty, st = s.g[s.V + 10], s.g[s.V + 8]; b, o = ("o", 0) if s.flags >> 6 & 1 else ("p", st)
        if ty in (3, 4):                                                       # raw words: what they mean depends on the surface (ot: 0 = four halves, 1 = two floats, 2 = one word of bytes)
            x, y = s.reg(b, o), s.reg(b, o + 1); s.need.add("ot"); s.out(f"RAWOUT({x}, {y})"); return
        t = {0: "f32", 1: "f16", 7: "u8", 8: "s8"}.get(ty)
        if not t: raise Unknown("output type %d" % ty)
        v = s.load(Opr(b, o, t), 15)
        if t[0] != "f": v = [f"float({x}) / {MAXV[t]}.0" for x in v]
        s.out(f"c = vec4({', '.join(v)});")
    def vert_out(s):
        v1, v2 = s.U(s.V + 16), s.U(s.V + 20); n = 4; F = lambda k: f"uintBitsToFloat({s.reg('o', k)})"
        s.out(f"gl_Position = vec4({', '.join(F(k) for k in range(4))});"); outs = []
        for bit, l, c in ((0x800, 0, 4), (0x400, 1, 4), (0x200, 2, 2)):
            if v1 & bit: outs.append((l, [F(n + k) if k < c else "0.0" for k in range(4)], l < 2)); n += c
        for i in range(10):
            k = v2 >> 3 * i & 7
            if k: c = (2 if k & 1 else 0) + (k >> 1 & 1) + (k >> 2 & 1); outs.append((3 + i, [F(n + j) if j < c else "01"[j == 3] + ".0" for j in range(4)], 0)); n += c
        for l, v, cl in outs: s.out(f"v{l} = {'clamp(' if cl else ''}vec4({', '.join(v)}){', 0.0, 1.0)' if cl else ''};")
        s.out("gl_Position.xy = gl_Position.xy * VP.xy + gl_Position.w * VP.zw;")     # direction of the picture, and positions given in pixels
        if v1 & 0x100: s.out(f"gl_PointSize = {F(n)};"); s.need.add("psize")
    def text(s):
        o = ["#version 450 core", "#define nc(u) int(N[u >> 3] >> ((u & 7) * 4) & 15u)"]
        if "dyn" in s.need: o.append(f"layout(std430, binding = {s.frag}) readonly buffer B {{ uint u[]; }};")
        elif s.umax: o.append(f"layout(std140, binding = {s.frag}) uniform B {{ uvec4 uu[{(s.umax + 3) // 4}]; }};")
        if s.ncmask: o.append("layout(location = 0) uniform uint N[2];")
        if "ot" in s.need:                                                     # OT is set by the renderer: 0 = four halves (written bit by bit), 1 = two floats, 2 = one word of bytes
            o += ["#if OT == 0", "layout(location = 0) out uvec4 c;", "#define RAWOUT(x, y) c = uvec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16);", "#else", "layout(location = 0) out vec4 c;", "#if OT == 1", "#define RAWOUT(x, y) c = vec4(uintBitsToFloat(x), uintBitsToFloat(y), 0.0, 1.0);", "#else", "#define RAWOUT(x, y) c = unpackUnorm4x8(x);", "#endif", "#endif"]
        for u, cube in sorted(s.tused.items()): o.append(f"layout(binding = {u + (0 if s.frag else 16)}) uniform sampler{'Cube' if cube else '2D'} T{u};")
        if "fb" in s.need: o += ["#if OT == 0", "layout(binding = 15) uniform usampler2D FB;", "#else", "layout(binding = 15) uniform sampler2D FB;", "#endif"] if "ot" in s.need else ["layout(binding = 15) uniform sampler2D FB;"]
        if s.frag: o += [f"layout(location = {l}) in vec4 v{l};" for l in sorted(s.needv)] + ([] if "ot" in s.need else ["layout(location = 0) out vec4 c;"])
        else: o += ["out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };", "invariant gl_Position;"] + [f"layout(location = {l}) out vec4 v{l};" for l in range(13)] + s.vin + ["layout(location = 3) uniform vec4 VP;"]
        for b, n, _ in s.start: s.used[b].add(n)
        for e in s.pre:
            if e[0] == "p": s.used["p"].add(e[1])
            if e[0] == "tex": s.used["p"].update(range(e[1], e[1] + e[5]))
            if e[0] == "fb": s.used["o"].update(range(4))
        o.append("void main() {"); body = s.lines; s.lines = []; x = "\n".join(body); s.ind = 1
        for b in "rops":
            if b in s.array: o.append(f"  uint {b}[{max(s.used[b]) + 1}];")
            elif s.used[b]: o.append("  uint " + ", ".join(f"{b}{n} = 0u" for n in sorted(s.used[b])) + ";")
        if s.used["i"]: o.append("  vec4 " + ", ".join(f"i{n} = vec4(0.0)" for n in sorted(s.used["i"])) + ";")
        if s.used["q"]: o.append("  bool " + ", ".join(f"q{n} = false" for n in sorted(s.used["q"])) + ";")
        if not s.frag: o.append("  " + " = ".join(f"v{l}" for l in range(13)) + " = vec4(0.0, 0.0, 0.0, 1.0);")
        for k in "12":
            if f"x{k}" in x: o.append(f"  int x{k} = 0;")
        for b, n, e in s.start: s.out(f"{s.reg(b, n)} = {e};")
        for e in s.pre:
            if e[0] == "p": s.out(f"{s.reg('p', e[1])} = {e[2]};")
            elif e[0] == "tex":
                _, pa, ty, ex, u, n = e; h = s.t(); s.out(f"vec4 {h} = {ex};")
                for j in range(n): s.out(f"{s.reg('p', pa + j)} = " + (f"floatBitsToUint({h}.{'xyzw'[j]});" if ty == "f32" else f"packHalf2x16({h}.{('xy', 'zw')[j]});"))
            else:
                if e[1] is None: s.lines += ["#if OT == 0", "  uvec4 fb = texelFetch(FB, ivec2(gl_FragCoord.xy), 0); o0 = fb.x | fb.y << 16; o1 = fb.z | fb.w << 16;", "#else", "  vec4 fb = texelFetch(FB, ivec2(gl_FragCoord.xy), 0); " + "o0 = OT == 1 ? floatBitsToUint(fb.x) : packUnorm4x8(fb); o1 = floatBitsToUint(fb.y);", "#endif"]
                else:
                    s.out("vec4 fb = texelFetch(FB, ivec2(gl_FragCoord.xy), 0);")
                    s.store(Opr("o", 0, e[1]), [f"fb.{k}" if e[1][0] == "f" else f"roundEven(fb.{k} * {MAXV[e[1]]}.0)" for k in "xyzw"], 15)
        t = "\n".join(o + s.lines + body + ["}", ""])
        if "dyn" not in s.need: t = re.sub(r"\bu\[(\d+)\]", lambda m: f"uu[{int(m[1]) >> 2}].{'xyzw'[int(m[1]) & 3]}", t)
        return t

def fnv(g):
    h = 2166136261
    for b in g: h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return h

if __name__ == "__main__":
    P = pickle.load(open(sys.argv[1], "rb")); bad = collections.Counter(); notes = collections.Counter(); rec = []; tx = []; d = sys.argv[3] if len(sys.argv) > 3 else None; pos = 0
    if d: os.makedirs(d, exist_ok=True)
    for g, nm in P:
        h = fnv(g); p = Prog(g)
        try: t = p.build(asm=bool(d))
        except Unknown as e: bad[str(e)] += 1; print("%08x" % h, nm, "failed:", e); continue
        for n in p.notes: notes[n] += 1
        if d: open(f"{d}/{h:08x}.glsl", "w").write(t)
        # flags: 1 fragment, 2 uniforms in a storage buffer, 4 reads the frame buffer, 8 raw output, 16 discards, 32 point size, 64 needs channel counts, 128 gathers, 256 dynamic
        cube = sum(1 << u for u, c in p.tused.items() if c); fl = p.frag | ("dyn" in p.need) << 1 | ("fb" in p.need) << 2 | ("ot" in p.need) << 3 | (p.flags >> 3 & 1) << 4 | ("psize" in p.need) << 5 | (p.ncmask != 0) << 6 | p.gather << 7
        b = t.encode() + b"\0"; at = [ri | ty << 8 | cc << 12 | rf << 16 for ri, ty, cc, arr, rf in p.attrs] + [0] * 16
        rec.append((h, struct.pack("<8I16I", h, fl, p.umax, p.smpmask, cube, len(p.attrs), pos, len(b) - 1, *at[:16]))); tx.append(b); pos += len(b)
    rec.sort(); open(sys.argv[2], "wb").write(struct.pack("<4sI", b"SHDR", len(rec)) + b"".join(r for _, r in rec) + b"".join(tx))
    print(len(rec), "programs translated,", pos, "bytes;", sum(bad.values()), "failed", dict(bad), dict(notes))
