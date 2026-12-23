"""Translate the mapped ARM (Thumb-2, VFP, NEON) code to C. usage: arm2c.py map.pickle OUTDIR [FILES]"""
import bisect, collections, os, pickle, re, sys

RN = {f"r{i}": i for i in range(16)} | dict(sb=9, sl=10, fp=11, ip=12, sp=13, lr=14, pc=15)
COND = dict(eq="fZ", ne="!fZ", hs="fC", lo="!fC", mi="fN", pl="!fN", vs="fV", vc="!fV", hi="(fC && !fZ)", ls="(!fC || fZ)",
            ge="fN == fV", lt="fN != fV", gt="(!fZ && fN == fV)", le="(fZ || fN != fV)")
FLAGSET = {"adds", "subs", "ands", "orrs", "eors", "bics", "mvns", "movs", "lsls", "lsrs", "asrs", "rors", "rsbs", "adcs", "sbcs", "muls"}
LOGIC = {"and": "{a} & {b}", "orr": "{a} | {b}", "eor": "{a} ^ {b}", "bic": "{a} & ~{b}"}
LDT = dict(ldr="u32", ldrb="u8", ldrh="u16", ldrsb="s8", ldrsh="s16")
STT = dict(str="u32", strb="u8", strh="u16")
MASK = 0xFFFFFFFF
class Unknown(Exception): pass

def split(ops):
    out, depth, cur = [], 0, ""
    for ch in ops:
        if ch in "[{": depth += 1
        if ch in "]}": depth -= 1
        if ch == "," and not depth: out.append(cur.strip()); cur = ""
        else: cur += ch
    if cur.strip(): out.append(cur.strip())
    return out

def imm(s): return int(s.lstrip("#"), 0)
def hx(v): return f"0x{v & MASK:X}u"
def lanes(reg, size):
    """Lane expressions index base and count of a vector register for elements of `size` bytes."""
    n = int(reg[1:])
    if reg[0] == "s": return n * 4 // size, 4 // size
    if reg[0] == "d": return n * 8 // size, 8 // size
    if reg[0] == "q": return n * 16 // size, 16 // size
    raise Unknown(reg)

class Func:
    def __init__(s, tr, start, end):
        s.tr, s.start, s.end = tr, start, end
        s.used, s.written = set(), set()
        s.lines = []
    # --- core registers
    def R(s, name, pc=None):
        i = RN[name]
        if i == 15: return hx(pc + (8 if pc in s.tr.arm else 4))
        s.used.add(i); return f"r{i}"
    def W(s, name):
        i = RN[name]
        if i == 15: raise Unknown("write to pc")
        s.used.add(i); s.written.add(i); return f"r{i}"
    def op2(s, parts, a, carry=False):
        """Last operand, maybe shifted -> (expression, carry-out expression or None)."""
        x = parts[0]
        if x[0] == "#":
            v = imm(x) & MASK
            rot = v > 255 and (v & 0xFFFF) != v >> 16
            return hx(v), (str(v >> 31) if rot else None)
        r = s.R(x, a)
        if len(parts) == 1: return r, None
        m = re.fullmatch(r"(lsl|lsr|asr|ror) (\w+)", parts[1])
        if m: k, n = m[1].upper(), s.R(m[2], a); return f"{k}({r}, {n})", f"{k}C({r}, {n}, fC)"
        m = re.fullmatch(r"(lsl|lsr|asr|ror) #(\w+)", parts[1])
        if not m: raise Unknown(parts[1])
        k, n = m[1].upper(), int(m[2], 0)
        return f"{k}({r}, {n})", f"{k}C({r}, {n}, fC)"
    def addr(s, ops, a):
        """Memory operand -> (address expression, list of statements for writeback after the access)."""
        m = ops[0]; pre = m.endswith("!"); p = split(m.rstrip("!")[1:-1])
        base = s.R(p[0], a) if p[0] != "pc" else hx((a + (8 if a in s.tr.arm else 4)) & ~3)
        e = base
        if len(p) > 1:
            if p[1][0] == "#":
                v = imm(p[1])
                e = hx(int(base[:-1], 16) + v) if p[0] == "pc" else f"{base} + {hx(v)}"
            else:
                x = s.R(p[1].lstrip("-"), a)
                if len(p) > 2: x = f"{p[2].split()[0].upper()}({x}, {imm(p[2].split()[1])})"
                e = f"{base} {chr(45) if p[1][0] == chr(45) else chr(43)} {x}"
        wb = []
        if pre: wb.append(f"{s.W(p[0])} = _ea;")
        if len(ops) > 1:
            x = hx(imm(ops[1])) if ops[1][0] == "#" else s.R(ops[1].lstrip("-"), a)
            if len(ops) > 2: x = f"{ops[2].split()[0].upper()}({x}, {imm(ops[2].split()[1])})"
            wb.append(f"{s.W(p[0])} = _ea {chr(45) if ops[1][0] == chr(45) else chr(43)} {x};")
        return e, wb
    # --- leaving and calling
    SAVE, LOAD = "SAVE_REGS", "LOAD_REGS"
    def call(s, target, a, size):
        s.used.add(14); s.written.add(14)
        return f"r14 = {hx(a + size | (a not in s.tr.arm))}; {s.SAVE} {s.tr.callee(target)}(c); {s.LOAD}"
    def jump(s, t):
        if s.start <= t < s.end and t in s.tr.insns: s.labels.add(t); w = s.waits(t) if t <= s.cur else ""; return f"{{ {w} goto L{t:X}; }}" if w else f"goto L{t:X};"
        return f"{{ {s.SAVE} {s.tr.callee(t)}(c); return; }}"

    def waits(s, t):
        """A loop that only reads memory may be waiting for another thread: the compiler must read again every time round."""
        if s.cur - t > 1500: return ""
        nops = loads = 0
        for a in range(t, s.cur + 1, 2):
            if a not in s.tr.insns: continue
            mn = s.tr.insns[a][1]
            if mn.startswith(("str", "stm", "push", "vst", "vpush", "svc")) or mn in ("bl", "blx"): return ""
            nops += mn == "nop"; loads += mn.startswith("ldr")
        return ("_mm_pause(); " if nops > 7 else "") + '__asm__ volatile("" ::: "memory");' if loads else ""

    def vec(s, d, size, fld, fn, *srcs, ctype):
        """Element-wise operation; a source 'd1[0]' is a scalar lane, a source '=x' is literal C."""
        b, n = lanes(d, size); ex = []
        for i in range(n):
            a = []
            for x in srcs:
                if x[0] == "=": a.append(x[1:]); continue
                m = re.fullmatch(r"(\w+)\[(\d+)\]", x)
                a.append(f"c->v.{fld}[{lanes(m[1], size)[0] + int(m[2])}]" if m else f"c->v.{fld}[{lanes(x, size)[0] + i}]")
            ex.append(fn(*a))
        return " ".join(f"{ctype} _t{i} = {e};" for i, e in enumerate(ex)) + " " + " ".join(f"c->v.{fld}[{b + i}] = _t{i};" for i in range(n))

    def one(s, a, size, mn, ops):
        o = split(ops); base, _, suf = mn.partition("."); suf = suf if suf not in ("w", "n") else ""
        if base[0] == "v": return s.vfp(a, base, suf, o)
        if base in ("nop", "pld", "pldw"): return ";"
        if base in ("addw", "subw"): base = base[:3]
        if base == "rev": x = s.R(o[1]); return f"{s.W(o[0])} = __builtin_bswap32({x});"
        if base == "rbit": x = s.R(o[1]); return f"{s.W(o[0])} = __builtin_bitreverse32({x});"
        if base == "dmb": return "__atomic_thread_fence(__ATOMIC_SEQ_CST);"
        if base == "bkpt": return f'trap(c, {hx(a)}, "bkpt");'
        S = base in FLAGSET; b0 = base[:-1] if S else base
        if b0 in ("add", "sub", "rsb", "adc", "sbc"):
            if len(o) == 2 or (len(o) == 3 and re.match(r"(lsl|lsr|asr|ror) ", o[2])): o = [o[0]] + o
            x, (y, _) = s.R(o[1], a), s.op2(o[2:], a); d = s.W(o[0])
            if b0 == "rsb": x, y = y, x
            if S: return {"add": "ADDS({}, {}, {});", "sub": "SUBS({}, {}, {});", "rsb": "SUBS({}, {}, {});", "adc": "ADCS({}, {}, {});", "sbc": "ADCS({}, {}, ~({}));"}[b0].format(d, x, y)
            return {"add": f"{d} = {x} + {y};", "sub": f"{d} = {x} - {y};", "rsb": f"{d} = {x} - {y};", "adc": f"{d} = {x} + {y} + fC;", "sbc": f"{d} = {x} - {y} - !fC;"}[b0]
        if b0 in LOGIC:
            if len(o) == 2: o = [o[0]] + o
            x, (y, cy) = s.R(o[1], a), s.op2(o[2:], a); d = s.W(o[0])
            t = LOGIC[b0].format(a=x, b=y)
            if not S: return f"{d} = {t};"
            return f"{{ u32 _r = {t};" + (f" fC = {cy};" if cy else "") + f" {d} = _r; NZ(_r); }}"
        if base == "mov" and ops == "pc, lr": return f"{{ {s.SAVE} return; }}"
        if base == "ldr" and a in s.tr.tables and ops.startswith("pc, "):
            r = s.R(split(split(ops)[1][1:-1])[1]); return f"switch ({r}) {{ " + " ".join(f"case {i}: {s.jump(x)}" for i, x in enumerate(s.tr.tables[a])) + f' default: trap(c, {hx(a)}, "table"); }}'
        if base in ("ldr",) and o[0] == "pc": e, wb = s.addr(o[1:], a); return f"{{ u32 _ea = {e}; u32 _f = ld_u32(_ea); {' '.join(wb)} " + (f"{s.SAVE} return; }}" if ops == "pc, [sp], #4" else f"{s.SAVE} call_ind(c, _f); return; }}")
        if b0 in ("mov", "mvn"):
            y, cy = s.op2(o[1:], a); d = s.W(o[0]); t = y if b0 == "mov" else f"~{y}"
            if not S: return f"{d} = {t};"
            return f"{{ u32 _r = {t};" + (f" fC = {cy};" if cy else "") + f" {d} = _r; NZ(_r); }}"
        if b0 in ("lsl", "lsr", "asr", "ror"):
            if len(o) == 2: o = [o[0]] + o
            x = s.R(o[1], a); n = str(imm(o[2])) if o[2][0] == "#" else s.R(o[2], a); d = s.W(o[0]); k = b0.upper()
            if not S: return f"{d} = {k}({x}, {n});"
            return f"{{ u32 _r = {k}({x}, {n}); fC = {k}C({x}, {n}, fC); {d} = _r; NZ(_r); }}"
        if base == "movw": return f"{s.W(o[0])} = {hx(imm(o[1]))};"
        if base == "movt": r = s.R(o[0]); s.W(o[0]); return f"{r} = ({r} & 0xFFFFu) | {hx(imm(o[1]) << 16)};"
        if base == "adr": return f"{s.W(o[0])} = {hx(((a + (8 if a in s.tr.arm else 4)) & ~3) + imm(o[1]))};"
        if base in ("cmp", "cmn"):
            y, _ = s.op2(o[1:], a)
            return f"{{ u32 _d; {'SUBS' if base == 'cmp' else 'ADDS'}(_d, {s.R(o[0], a)}, {y}); (void)_d; }}"
        if base in ("tst", "teq"):
            y, cy = s.op2(o[1:], a); return f"{{ u32 _r = {s.R(o[0], a)} {'&' if base == 'tst' else '^'} {y};" + (f" fC = {cy};" if cy else "") + " NZ(_r); }"
        if base in ("mul", "muls"):
            if len(o) == 2: o = o + [o[0]]
            x, y = s.R(o[1]), s.R(o[2]); d = s.W(o[0]); return f"{d} = {x} * {y};" + (f" NZ({d});" if S else "")
        if base in ("mla", "mls"):
            x, y, z = (s.R(k) for k in o[1:]); return f"{s.W(o[0])} = {z} {'+' if base == 'mla' else '-'} {x} * {y};"
        if base in ("umull", "smull"):
            x, y = s.R(o[2]), s.R(o[3]); t = f"(u64){x} * {y}" if base == "umull" else f"(u64)((s64)(s32){x} * (s32){y})"
            return f"{{ u64 _r = {t}; {s.W(o[0])} = (u32)_r; {s.W(o[1])} = (u32)(_r >> 32); }}"
        if base in ("smlal", "umlal"):
            x, y = s.R(o[2]), s.R(o[3]); lo, hi = s.R(o[0]), s.R(o[1]); s.W(o[0]); s.W(o[1]); t = f"(u64){x} * {y}" if base == "umlal" else f"(u64)((s64)(s32){x} * (s32){y})"
            return f"{{ u64 _r = ((u64){hi} << 32 | {lo}) + {t}; {lo} = (u32)_r; {hi} = (u32)(_r >> 32); }}"
        if base in ("uxtab", "uxtah", "sxtab", "sxtah"):
            x, y = s.R(o[1]), s.R(o[2])
            if len(o) > 3: y = f"ROR({y}, {imm(o[3].split()[1])})"
            t = dict(uxtab="u8", uxtah="u16", sxtab="s8", sxtah="s16")[base]; return f"{s.W(o[0])} = {x} + (u32)({t})({y});"
        if base == "clz": x = s.R(o[1]); return f"{s.W(o[0])} = {x} ? (u32)__builtin_clz({x}) : 32;"
        if base in ("uxtb", "uxth", "sxtb", "sxth"):
            x = s.R(o[1])
            if len(o) > 2: x = f"ROR({x}, {imm(o[2].split()[1])})"
            t = dict(uxtb="u8", uxth="u16", sxtb="s8", sxth="s16")[base]; return f"{s.W(o[0])} = (u32)({t})({x});"
        if base in ("ubfx", "sbfx"):
            x, l, w = s.R(o[1]), imm(o[2]), imm(o[3])
            if base == "ubfx": return f"{s.W(o[0])} = ({x} >> {l}) & {hx((1 << w) - 1)};"
            return f"{s.W(o[0])} = (u32)((s32)({x} << {32 - l - w}) >> {32 - w});"
        if base == "bfi":
            x, l, w = s.R(o[1]), imm(o[2]), imm(o[3]); m = ((1 << w) - 1) << l; d = s.R(o[0]); s.W(o[0])
            return f"{d} = ({d} & {hx(~m)}) | (({x} << {l}) & {hx(m)});"
        if base == "bfc": l, w = imm(o[1]), imm(o[2]); d = s.R(o[0]); s.W(o[0]); return f"{d} &= {hx(~(((1 << w) - 1) << l))};"
        if base in LDT:
            e, wb = s.addr(o[1:], a); d = s.W(o[0])
            return f"{{ u32 _ea = {e}; u32 _x = (u32)ld_{LDT[base]}(_ea); {' '.join(wb)} {d} = _x; }}" if wb else f"{d} = (u32)ld_{LDT[base]}({e});"
        if base in STT:
            x = s.R(o[0]); e, wb = s.addr(o[1:], a); t = STT[base]
            if wb: return f"{{ u32 _ea = {e}; st_{t}(_ea, ({t}){x}); {' '.join(wb)} }}"
            return f"st_{t}({e}, ({t}){x});"
        if base == "ldrd":
            e, wb = s.addr(o[2:], a); return f"{{ u32 _ea = {e}; u32 _x = ld_u32(_ea), _y = ld_u32(_ea + 4); {' '.join(wb)} {s.W(o[0])} = _x; {s.W(o[1])} = _y; }}"
        if base == "strd":
            e, wb = s.addr(o[2:], a); return f"{{ u32 _ea = {e}; st_u32(_ea, {s.R(o[0])}); st_u32(_ea + 4, {s.R(o[1])}); {' '.join(wb)} }}"
        if base == "ldrex": e = s.R(o[1][1:-1]); return f"{{ u32 _ea = {e}; c->exaddr = _ea; {s.W(o[0])} = __atomic_load_n((u32 *)G(_ea), __ATOMIC_SEQ_CST); c->exval = {s.R(o[0])}; }}"
        if base == "strex": x, e = s.R(o[1]), s.R(o[2][1:-1]); return f"{s.W(o[0])} = strex(c, {e}, {x});"
        if base == "ldrexd":
            e = s.R(o[2][1:-1]); return f"{{ u32 _ea = {e}; u64 _x = __atomic_load_n((u64 *)G(_ea), __ATOMIC_SEQ_CST); c->exaddr = _ea; c->exval = _x; {s.W(o[0])} = (u32)_x; {s.W(o[1])} = (u32)(_x >> 32); }}"
        if base == "strexd": x, y, e = s.R(o[1]), s.R(o[2]), s.R(o[3][1:-1]); return f"{s.W(o[0])} = strexd(c, {e}, (u64){y} << 32 | {x});"
        if base == "mrc":
            if ops.startswith("p15, #0, ") and ops.endswith("c13, c0, #3"): return f"{s.W(o[2])} = c->tls;"
            raise Unknown(ops)
        if base == "push":
            l = o[0][1:-1].split(", "); n = 4 * len(l); s.W("sp")
            return f"r13 -= {n}; " + " ".join(f"st_u32(r13 + {4 * i}, {s.R(r)});" for i, r in enumerate(l))
        if base in ("pop", "ldm", "ldmia", "ldmdb"):
            if base == "pop": b, wbk, l = "sp", True, o[0]
            else: b, wbk, l = o[0].rstrip("!"), o[0].endswith("!"), o[1]
            l = l[1:-1].split(", "); e = s.R(b); n = 4 * len(l); t = [f"u32 _ea = {e}" + (f" - {n}" if base == "ldmdb" else "") + ";"]
            if wbk: t.append(f"{s.W(b)} = {'_ea + ' + str(n) if base != 'ldmdb' else '_ea'};")
            ret = ""
            for i, r in enumerate(l):
                if r == "pc": ret = f" {s.SAVE} return;"
                else: t.append(f"{s.W(r)} = ld_u32(_ea + {4 * i});")
            return "{ " + " ".join(t) + ret + " }"
        if base in ("stm", "stmia", "stmdb", "push") :
            b, wbk = o[0].rstrip("!"), o[0].endswith("!"); l = o[1][1:-1].split(", "); e = s.R(b); n = 4 * len(l)
            t = [f"u32 _ea = {e}" + (f" - {n}" if base == "stmdb" else "") + ";"] + [f"st_u32(_ea + {4 * i}, {s.R(r)});" for i, r in enumerate(l)]
            if wbk: t.append(f"{s.W(b)} = {'_ea + ' + str(n) if base != 'stmdb' else '_ea'};")
            return "{ " + " ".join(t) + " }"
        if base == "b": return s.jump(imm(o[0]))
        if base in ("cbz", "cbnz"): return f"if ({'!' if base == 'cbz' else ''}{s.R(o[0])}) {s.jump(imm(o[1]))}"
        if base in ("bl", "blx"):
            if o[0][0] == "#": return s.call(imm(o[0]), a, size)
            t = s.R(o[0]); s.W("lr")
            return f"{{ u32 _f = {t}; r14 = {hx(a + size | (a not in s.tr.arm))}; {s.SAVE} call_ind(c, _f); {s.LOAD} }}"
        if base == "bx":
            if o[0] == "lr": return f"{{ {s.SAVE} return; }}"
            t = s.R(o[0]); return f"{{ u32 _f = {t}; {s.SAVE} call_ind(c, _f); return; }}"
        if base in ("tbb", "tbh"):
            r = s.R(split(o[0][1:-1])[1].split(",")[0]); t = s.tr.tables[a]
            if not t: raise Unknown("empty table")
            return f"switch ({r}) {{ " + " ".join(f"case {i}: {s.jump(x)}" for i, x in enumerate(t)) + f' default: trap(c, {hx(a)}, "table"); }}'
        raise Unknown(mn + " " + ops)

    def vfp(s, a, base, suf, o):
        V = lambda r, f="f": f"c->v.{f}[{int(r[1:]) if r[0] == 's' or f in ('d', 'q') else int(r[1:]) * 2}]"
        dbl = suf.startswith("f64")
        if base == "vmsr": return ";"                       # rounding mode etc.: the default is what the game uses
        if base == "vmrs" and o[0] in RN and o[0] != "pc": return f"{s.W(o[0])} = pN << 31 | pZ << 30 | pC << 29 | pV << 28;"
        if base == "vmrs": return "fN = pN; fZ = pZ; fC = pC; fV = pV;"
        if base in ("vcmp", "vcmpe"):
            y = ("0.0" if dbl else "0.0f") if o[1][0] == "#" else V(o[1], "d" if dbl else "f")
            return f"CMPF({V(o[0], 'd' if dbl else 'f')}, {y});"
        BIN = dict(vadd="{1} + {2}", vsub="{1} - {2}", vmul="{1} * {2}", vdiv="{1} / {2}", vmla="{0} + {1} * {2}", vmls="{0} - {1} * {2}",
                   vnmul="{N}({1} * {2})", vnmla="{N}({0}) - {1} * {2}", vnmls="{N}({0}) + {1} * {2}", vmax="fmax_({1}, {2})", vmin="fmin_({1}, {2})",
                   vrecps="vrecps({1}, {2})", vrsqrts="vrsqrts({1}, {2})")
        if base in BIN and suf in ("f32", "f64"):
            f, t, z = ("d", "double", 8) if dbl else ("f", "float", 4)
            return "{ " + s.vec(o[0], z, f, lambda d, x, y: BIN[base].format(d, x, y, N="dneg" if dbl else "fneg"), o[0], o[1], o[2], ctype=t) + " }"
        UN = dict(vneg="{N}({0})", vabs="{A}({0})", vsqrt="{S}({0})", vrecpe="vrecpe({0})", vrsqrte="vrsqrte({0})", vmov="{0}")
        if base in UN and suf in ("f32", "f64") and o[1][0] != "#":
            if base == "vmov": return f"{V(o[0], 'q')} = {V(o[1], 'q')};" if dbl else f"{V(o[0], 'w')} = {V(o[1], 'w')};"
            f, t, z = ("d", "double", 8) if dbl else ("f", "float", 4)
            k = dict(N="dneg", A="dabs", S="dsqrt") if dbl else dict(N="fneg", A="fabs_", S="fsqrt")
            return "{ " + s.vec(o[0], z, f, lambda x: UN[base].format(x, **k), o[1], ctype=t) + " }"
        if base == "vmov" and suf in ("f32", "f64"):
            x = float(o[1][1:]); f, t, z = ("d", "double", 8) if dbl else ("f", "float", 4)
            return "{ " + s.vec(o[0], z, f, lambda y: y, "=" + repr(x) + ("" if dbl else "f"), ctype=t) + " }"
        if base in ("vmov", "vmvn") and suf in ("i8", "i16", "i32", "i64"):
            v, k = imm(o[1]), int(suf[1:]); v &= (1 << k) - 1; w = 0
            for i in range(64 // k): w |= v << (k * i)
            if base == "vmvn": w ^= (1 << 64) - 1
            return "{ " + s.vec(o[0], 8, "q", lambda y: y, f"=0x{w:X}ULL", ctype="u64") + " }"
        if base == "vmov" and not suf:
            if len(o) == 3:
                if o[0][0] == "d": x, y = s.R(o[1]), s.R(o[2]); return f"{V(o[0], 'q')} = (u64){y} << 32 | {x};"
                return f"{{ u64 _x = {V(o[2], 'q')}; {s.W(o[0])} = (u32)_x; {s.W(o[1])} = (u32)(_x >> 32); }}"
            if o[0][0] == "s" and o[0] not in RN: return f"{V(o[0], 'w')} = {s.R(o[1])};"
            return f"{s.W(o[0])} = {V(o[1], 'w')};"
        if base == "vmov":                                   # one lane
            sz = int(suf.lstrip("us")) // 8; f = {1: "b", 2: "sh" if suf[0] == "s" else "h", 4: "w"}[sz]
            for i in (0, 1):
                m = re.fullmatch(r"d(\d+)\[(\d+)\]", o[i])
                if m:
                    l = f"c->v.{f}[{int(m[1]) * 8 // sz + int(m[2])}]"
                    return f"{l} = {s.R(o[1])};" if i == 0 else f"{s.W(o[0])} = (u32){l};"
        BIT = dict(vorr="{1} | {2}", vand="{1} & {2}", veor="{1} ^ {2}", vbic="{1} & ~{2}", vbsl="({0} & {1}) | (~{0} & {2})",
                   vbit="({1} & {2}) | ({0} & ~{2})", vbif="({0} & {2}) | ({1} & ~{2})")
        if base in BIT: return "{ " + s.vec(o[0], 8, "q", lambda d, x, y: BIT[base].format(d, x, y), o[0], o[1], o[2], ctype="u64") + " }"
        if base == "vmvn": return "{ " + s.vec(o[0], 8, "q", lambda x: "~" + x, o[1], ctype="u64") + " }"
        CMP = dict(vceq="==", vcge=">=", vcgt=">", vcle="<=", vclt="<")
        if base in CMP or base in ("vacge", "vacgt", "vtst"):
            f = "f" if suf == "f32" else "i" if suf in ("s32",) else "w"
            src = [x if x[0] != "#" else "=0" for x in o[1:]]
            def e(x, y):
                if base == "vtst": t = f"({x} & {y})"
                elif base[1] == "a": t = f"fabs_({x}) {'>=' if base == 'vacge' else '>'} fabs_({y})"
                else: t = f"{x} {CMP[base]} {y}"
                return f"{t} ? ~0u : 0u"
            b, n = lanes(o[0], 4); ex = []
            for i in range(n):
                ex.append(e(*[x[1:] if x[0] == "=" else f"c->v.{f}[{lanes(x, 4)[0] + i}]" for x in src]))
            return "{ " + " ".join(f"u32 _t{i} = {x};" for i, x in enumerate(ex)) + " " + " ".join(f"c->v.w[{b + i}] = _t{i};" for i in range(n)) + " }"
        if base == "vcvt":
            to, fr = suf.split(".")
            fld = dict(f32="f", f64="d", s32="i", u32="w")
            if suf == "f16.f32":
                d, q = lanes(o[0], 2)[0], lanes(o[1], 4)[0]
                return "{ " + " ".join(f"u16 _t{i} = (u16)f2h(c->v.f[{q + i}]);" for i in range(4)) + " " + " ".join(f"c->v.h[{d + i}] = _t{i};" for i in range(4)) + " }"
            if suf == "f32.f16":
                d, q = lanes(o[0], 4)[0], lanes(o[1], 2)[0]
                return "{ " + " ".join(f"float _t{i} = h2f(c->v.h[{q + i}]);" for i in range(4)) + " " + " ".join(f"c->v.f[{d + i}] = _t{i};" for i in range(4)) + " }"
            k = 2.0 ** imm(o[2]) if len(o) > 2 else 1
            if "f64" in (to, fr):
                d = f"c->v.{fld[to]}[{int(o[0][1:])}]"; x = f"c->v.{fld[fr]}[{int(o[1][1:])}]"
                if to[0] != "f": x = f"{'d2s' if to == 's32' else 'd2u'}({x})"
                return f"{d} = {'(float)' if to == 'f32' else ''}{x};"
            b, n = lanes(o[0], 4); q = lanes(o[1], 4)[0]; ct = dict(f32="float", s32="s32", u32="u32")[to]; ex = []
            for i in range(n):
                x = f"c->v.{fld[fr]}[{q + i}]"
                if to == "f32": ex.append(f"(float){x}" + (f" * {1 / k!r}f" if k != 1 else ""))
                else: ex.append(f"{'d2s' if to == 's32' else 'd2u'}((double){x}" + (f" * {k!r}" if k != 1 else "") + ")")
            return "{ " + " ".join(f"{ct} _t{i} = {x};" for i, x in enumerate(ex)) + " " + " ".join(f"c->v.{fld[to]}[{b + i}] = _t{i};" for i in range(n)) + " }"
        if base == "vcvtb":
            d, m = int(o[0][1:]), int(o[1][1:])
            return f"c->v.h[{d * 2}] = (u16)f2h(c->v.f[{m}]);" if suf == "f16.f32" else f"c->v.f[{d}] = h2f(c->v.h[{m * 2}]);"
        if base in ("vadd", "vsub") and suf == "i32":
            return "{ " + s.vec(o[0], 4, "w", lambda x, y: f"{x} {'+' if base == 'vadd' else '-'} {y}", o[1], o[2], ctype="u32") + " }"
        if base in ("vpadd", "vpmax", "vpmin"):
            f, t = ("f", "float") if suf == "f32" else ("w", "u32"); fn = dict(vpadd="{} + {}", vpmax="fmax_({}, {})", vpmin="fmin_({}, {})")[base]
            d, n, m = (2 * int(x[1:]) for x in o)
            return f"{{ {t} _t0 = {fn.format(f'c->v.{f}[{n}]', f'c->v.{f}[{n + 1}]')}, _t1 = {fn.format(f'c->v.{f}[{m}]', f'c->v.{f}[{m + 1}]')}; c->v.{f}[{d}] = _t0; c->v.{f}[{d + 1}] = _t1; }}"
        if base == "vdup" and suf in ("8", "16") and o[1] in RN: f, ty, z = ("b", "u8", 1) if suf == "8" else ("h", "u16", 2); return "{ " + s.vec(o[0], z, f, lambda x: x, f"=({ty}){s.R(o[1])}", ctype=ty) + " }"
        if base in ("vld2", "vst2") and suf == "32":
            m = re.fullmatch(r"\[(\w+)(?::\w+)?\](!?)", o[1]); l = [2 * int(r[1:]) for r in o[0][1:-1].split(", ")]; h = len(l) // 2; x = [f"u32 _ea = {s.R(m[1])};"]; k = 0
            for i in range(h):
                for e in (0, 1):
                    for r in (l[i] + e, l[i + h] + e): x.append(f"c->v.w[{r}] = ld_u32(_ea + {4 * k});" if base == "vld2" else f"st_u32(_ea + {4 * k}, c->v.w[{r}]);"); k += 1
            if m[2]: x.append(f"{s.W(m[1])} = _ea + {4 * k};")
            return "{ " + " ".join(x) + " }"
        if base == "vdup" and suf == "32":
            if o[1][0] == "d": return "{ " + s.vec(o[0], 4, "w", lambda x: x, o[1], ctype="u32") + " }"
            return "{ " + s.vec(o[0], 4, "w", lambda x: x, "=" + s.R(o[1]), ctype="u32") + " }"
        if base == "vext":
            z = int(suf) // 8; f = {4: "w", 8: "q", 1: "b", 2: "h"}[z]; t = {4: "u32", 8: "u64", 1: "u8", 2: "u16"}[z]; k = imm(o[3]); d, n = lanes(o[0], z); p, q = lanes(o[1], z)[0], lanes(o[2], z)[0]
            src = [f"c->v.{f}[{p + i}]" for i in range(n)] + [f"c->v.{f}[{q + i}]" for i in range(n)]
            return "{ " + " ".join(f"{t} _t{i} = {src[i + k]};" for i in range(n)) + " " + " ".join(f"c->v.{f}[{d + i}] = _t{i};" for i in range(n)) + " }"
        if base == "vtrn" and suf == "32" and o[0][0] == "d":
            d, m = 2 * int(o[0][1:]), 2 * int(o[1][1:]); return f"{{ u32 _t = c->v.w[{d + 1}]; c->v.w[{d + 1}] = c->v.w[{m}]; c->v.w[{m}] = _t; }}"
        if base == "vrev64" and suf == "32": return "{ " + s.vec(o[0], 8, "q", lambda x: f"{x} >> 32 | {x} << 32", o[1], ctype="u64") + " }"
        if base in ("vshl", "vshr"):
            if o[2][0] == "#": n = imm(o[2]); return "{ " + s.vec(o[0], 4, "w", lambda x: f"{x} {'<<' if base == 'vshl' else '>>'} {n}" if n < 32 else "0u", o[1], ctype="u32") + " }"
            if suf == "u32": return "{ " + s.vec(o[0], 4, "w", lambda x, y: f"vshlu({x}, {y})", o[1], o[2], ctype="u32") + " }"
        if base == "vsli" and suf == "64": n = imm(o[2]); return f"{V(o[0], 'q')} = ({V(o[0], 'q')} & 0x{(1 << n) - 1:X}ULL) | {V(o[1], 'q')} << {n};"
        if base == "vsri" and suf == "64" and imm(o[2]) < 64:
            n = imm(o[2]); k = (1 << 64) - 1 ^ ((1 << 64) - 1 >> n); return f"{V(o[0], 'q')} = ({V(o[0], 'q')} & 0x{k:X}ULL) | {V(o[1], 'q')} >> {n};"
        if base == "vmovl" and suf in ("s16", "u16"):
            d, m = lanes(o[0], 4)[0], lanes(o[1], 2)[0]; f = "sh" if suf == "s16" else "h"
            return "{ " + " ".join(f"u32 _t{i} = (u32)c->v.{f}[{m + i}];" for i in range(4)) + " " + " ".join(f"c->v.w[{d + i}] = _t{i};" for i in range(4)) + " }"
        if base == "vtbl":
            l = [8 * int(x[1:]) for x in o[1][1:-1].split(", ")]; d, m = 8 * int(o[0][1:]), 8 * int(o[2][1:])
            return f"{{ u8 _s[{8 * len(l)}], _t[8]; " + " ".join(f"__builtin_memcpy(_s + {8 * i}, c->v.b + {x}, 8);" for i, x in enumerate(l)) + \
                   f" for (int i = 0; i < 8; i++) {{ u32 k = c->v.b[{m} + i]; _t[i] = k < {8 * len(l)} ? _s[k] : 0; }} __builtin_memcpy(c->v.b + {d}, _t, 8); }}"
        if base in ("vldr", "vstr"):
            e, _ = s.addr(o[1:], a); t, f = ("u64", "q") if o[0][0] == "d" else ("u32", "w")
            return f"{V(o[0], f)} = ld_{t}({e});" if base == "vldr" else f"st_{t}({e}, {V(o[0], f)});"
        if base in ("vldmia", "vstmia", "vldm", "vstm", "vpush", "vpop", "vldmdb", "vstmdb"):
            if base in ("vpush", "vpop"): b, wb, l = "sp", True, o[0]
            else: b, wb, l = o[0].rstrip("!"), o[0].endswith("!"), o[1]
            l = l[1:-1].split(", "); z, t, f = (8, "u64", "q") if l[0][0] == "d" else (4, "u32", "w"); n = z * len(l); e = s.R(b)
            down = base in ("vpush", "vldmdb", "vstmdb"); st = base in ("vpush", "vstmia", "vstm", "vstmdb")
            x = [f"u32 _ea = {e}{f' - {n}' if down else ''};"]
            for i, r in enumerate(l): x.append(f"st_{t}(_ea + {z * i}, {V(r, f)});" if st else f"{V(r, f)} = ld_{t}(_ea + {z * i});")
            if wb: x.append(f"{s.W(b)} = _ea{'' if down else f' + {n}'};")
            return "{ " + " ".join(x) + " }"
        if base in ("vld1", "vst1"):
            m = re.fullmatch(r"\[(\w+)(?::\w+)?\](!?)", o[1]); l = o[0][1:-1].split(", "); st = base == "vst1"; x = [f"u32 _ea = {s.R(m[1])};"]; k = int(suf) // 8
            lane = re.fullmatch(r"d(\d+)\[(\d*)\]", l[0])
            if lane and len(l) == 1:
                f, t = {1: ("b", "u8"), 2: ("h", "u16"), 4: ("w", "u32")}[k]; b = int(lane[1]) * 8 // k; n = k
                if lane[2]: e = f"c->v.{f}[{b + int(lane[2])}]"; x.append(f"st_{t}(_ea, {e});" if st else f"{e} = ld_{t}(_ea);")
                else: x.append(f"{t} _x = ld_{t}(_ea); " + " ".join(f"c->v.{f}[{b + i}] = _x;" for i in range(8 // k)))
            elif not lane:
                n = 8 * len(l)
                for i, r in enumerate(l): x.append(f"st_u64(_ea + {8 * i}, {V(r, 'q')});" if st else f"{V(r, 'q')} = ld_u64(_ea + {8 * i});")
            else: raise Unknown(str(o))
            if m[2]: x.append(f"{s.W(m[1])} = _ea + {n};")
            elif len(o) > 2: x.append(f"{s.W(m[1])} = _ea + {s.R(o[2])};")
            return "{ " + " ".join(x) + " }"
        raise Unknown(f"{base}.{suf} {', '.join(o)}")

    def emit(s):
        I = s.tr.insns; A = s.tr.order; i = bisect.bisect_left(A, s.start); s.labels = set(); body = []; nxt = s.start; live = True
        while i < len(A) and A[i] < s.end:
            a = A[i]; size, mn, ops, cc = I[a]; i += 1
            if a != nxt and live: body.append((None, f'trap(c, {hx(nxt)}, "hole");'))
            nxt = a + size; live = True
            if mn == "it": continue
            s.cur = a
            try: t = s.one(a, size, mn, ops)
            except (Unknown, KeyError, ValueError, IndexError) as e:
                s.tr.unknown[mn] += 1; s.tr.examples[mn] = f"{a:#x} {mn} {ops} ({e})"; t = f'trap(c, {hx(a)}, "{mn}");'
            if cc != "al": t = f"if ({COND[cc]}) {t if t.startswith(('goto', '{')) else '{ ' + t + ' }'}"
            elif mn.split(".")[0] in ("b", "bx", "tbb", "tbh") or (mn.startswith(("pop", "ldm")) and "pc}" in ops) or ops == "pc, lr" or (mn == "ldr" and ops.startswith("pc,")): live = False
            body.append((a, t))
        if live: body.append((None, s.jump(nxt) if nxt in s.tr.funcs else f'trap(c, {hx(nxt)}, "end");'))
        txt = "\n".join((f"L{a:X}: " if a in s.labels else "    ") + t for a, t in body)
        u, w = sorted(s.used), sorted(s.written)
        txt = txt.replace(s.SAVE, " ".join(f"c->r[{k}] = r{k};" for k in w)).replace(s.LOAD, " ".join(f"r{k} = c->r[{k}];" for k in u))
        dec = "u32 " + ", ".join(f"r{k} = c->r[{k}]" for k in u) + "; " if u else ""
        fl = "u32 fN = 0, fZ = 0, fC = 0, fV = 0; " if re.search(r"\bf[NZCV]\b|NZ\(|ADDS|SUBS|ADCS", txt) else ""
        pf = "u32 pN = 0, pZ = 0, pC = 0, pV = 0; " if re.search(r"\bp[NZCV]\b|CMPF", txt) else ""
        hk = f"hook_{s.start:X}(c); " if s.start in HOOKS else ""      # our own code first (recomp\\rt\\hooks.c); it may change registers and memory
        return f"GFUNC(f_{s.start:X}) {{\n    {hk}{dec}{fl}{pf}\n{txt}\n}}\n"

import os as _os
HOOKS = {int(x, 16) for x in re.findall(r"^HOOK\((\w+)\)", open(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "..", "recomp", "rt", "hooks.c")).read(), re.M)}
class Translator:
    def __init__(s, m):
        s.__dict__.update(m); s.order = sorted(s.insns); s.unknown, s.examples = collections.Counter(), {}; s.externs = set()
    def callee(s, t):
        t = s.resolved.get(t, t) & ~1 if t in s.resolved else t
        if t in s.imports: lib, n = s.imports[t]; n = "i_" + n; s.externs.add(n); return n
        if t in s.funcs: return f"f_{t:X}"
        s.externs.add(f"x_{t:X}"); return f"x_{t:X}"       # ARM-mode code, written by hand

def main():
    m = pickle.load(open(sys.argv[1], "rb")); out = sys.argv[2]; nf = int(sys.argv[3]) if len(sys.argv) > 3 else 64
    tr = Translator(m); os.makedirs(out, exist_ok=True)
    stubs = set(m["imports"]) | set(m["resolved"]); F = [f for f in sorted(m["funcs"]) if f not in stubs and f in m["insns"]]
    skipped = [f for f in m["funcs"] if f not in stubs and f not in m["insns"]]
    for f in skipped: tr.funcs.pop(f)
    per = sum(1 for _ in tr.order) // nf + 1; files, cur, cnt = [], [], 0
    for f in F:
        cur.append(Func(tr, f, m["funcs"][f]).emit()); cnt += bisect.bisect_left(tr.order, m["funcs"][f]) - bisect.bisect_left(tr.order, f)
        if cnt >= per: files.append(cur); cur, cnt = [], 0
    if cur: files.append(cur)
    for old in os.listdir(out):
        if (q := re.fullmatch(r"code(\d+)\.c", old)) and int(q[1]) >= len(files): os.remove(os.path.join(out, old))
    for i, x in enumerate(files):      # a file that stays the same is not written, so that it is not compiled again
        t = '#include "guest.h"\n#include "funcs.h"\n\n' + "\n".join(x); q = os.path.join(out, f"code{i:02}.c")
        if not os.path.exists(q) or open(q, newline="").read() != t: open(q, "w", newline="\n").write(t)
    with open(os.path.join(out, "funcs.h"), "w", newline="\n") as h:
        h.writelines(f"GFUNC(f_{f:X});\n" for f in F); h.writelines(f"GFUNC({e});\n" for e in sorted(tr.externs))
    with open(os.path.join(out, "table.c"), "w", newline="\n") as h:
        h.write('#include "guest.h"\n#include "funcs.h"\nconst struct { u32 a; GFN f; } g_funcs[] = {\n')
        h.writelines(f"{{0x{f:X}, f_{f:X}}},\n" for f in F); h.write(f"}};\nconst u32 g_nfuncs = {len(F)};\n")
        used = {e for e in tr.externs if e.startswith("i_")}
        h.write("const struct { u32 a; GFN f; } g_stubs[] = {\n")
        h.writelines(f"{{0x{a:X}, f_{t & ~1:X}}},\n" for a, t in sorted(m["resolved"].items()))
        h.writelines(f"{{0x{a:X}, i_{n}}},\n" for a, (lib, n) in sorted(m["imports"].items())); h.write(f"}};\nconst u32 g_nstubs = {len(stubs)};\n")
    with open(os.path.join(out, "imports.txt"), "w", newline="\n") as h: h.writelines(f"{lib} {n}\n" for lib, n in sorted(set(m["imports"].values())))
    tr.externs |= {"i_" + n for lib, n in m["imports"].values()}
    with open(os.path.join(out, "funcs.h"), "w", newline="\n") as h:
        h.write("".join(f"void hook_{x:X}(CPU *c);\n" for x in sorted(HOOKS)))
        h.writelines(f"GFUNC(f_{f:X});\n" for f in F); h.writelines(f"GFUNC({e});\n" for e in sorted(tr.externs))
    print(f"{len(F)} functions in {len(files)} files, {len(tr.externs)} externals, {len(skipped)} starts without code")
    print("not translated:", sum(tr.unknown.values()), dict(tr.unknown))
    for k, v in tr.examples.items(): print("  ", v)
main()
