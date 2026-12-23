"""Map all code of the game's program by following its control flow.

Starts: the exception index (one entry per function), call targets, and code pointers (data words and movw/movt pairs).
Output: map.pickle  {funcs: {start: end}, blocks, insns: {addr: (size, mnemonic without condition, operands, cond)},
                     tables: {addr of tbb/tbh: [targets]}, imports: {stub address: (library, nid)}, calls}
"""
import bisect, collections, pickle, re, struct, sys, time
import capstone as cs

CC = "eq ne hs lo mi pl vs vc hi ls ge lt gt le al".split()
out = sys.argv[2]

def test_elf(path):
    """Our own test programs: function starts come from the symbol table."""
    elf = open(path, "rb").read(); entry, phoff, so = struct.unpack_from("<III", elf, 24); n, = struct.unpack_from("<H", elf, 44); sn, = struct.unpack_from("<H", elf, 48)
    ph = [struct.unpack_from("<8I", elf, phoff + 32 * i) for i in range(n)]
    x = next(p for p in ph if p[0] == 1 and p[6] & 1); sh = [struct.unpack_from("<10I", elf, so + 40 * i) for i in range(sn)]
    sy = {v for s in sh if s[1] == 2 for k in range(s[4], s[4] + s[5], 16) for v, info in [struct.unpack_from("<4xI4xB", elf, k)] if info & 15 == 2}
    return dict(name="test", base=[x[2], 0], code=elf[x[1]:x[1] + x[4]], data=b"", text_end=max(s[3] + s[5] for s in sh if s[2] & 4), ex=set(), known=sy | {entry}, imports={}, ptrs=set(), scan=b"")

def module(m):
    code, B, h = m["code"], m["base"][0], m["hdr"]; itop, exs, exe = h[2], h[10], h[11]; ex = set()
    if m["fixed"]: lo, hi = exs, exe
    else: lo, hi = exs, exe
    for o in range(lo, hi, 8):
        v, = struct.unpack_from("<I", code, o); v = v - 0x80000000 if v & 0x40000000 else v; a = B + o + v & 0xFFFFFFFF
        if B <= a < B + len(code): ex.add(a & ~1)
    te = B + min([x for x in (h[0], itop, exs, m["mi"]) if x])
    known = set(m["exports"]) | {m["start"] | 1} | ({m["stop"] | 1} if m["stop"] else set())
    return dict(name=m["name"], base=m["base"], code=code, data=m["data"], text_end=te, ex=ex, known={a for a in known if B <= a < te}, imports=m["imports"], ptrs=set() if m["fixed"] else set(m["ptrs"]),
                scan=m["data"] + bytes(-len(m["data"]) % 4) + code[itop:] if m["fixed"] else b"")

linked = pickle.load(open(sys.argv[1], "rb")) if sys.argv[1].endswith(".pickle") else None
MODS = [module(m) for m in linked["mods"]] if linked else [test_elf(sys.argv[1])]
MD = {0: cs.Cs(cs.CS_ARCH_ARM, cs.CS_MODE_THUMB), 1: cs.Cs(cs.CS_ARCH_ARM, cs.CS_MODE_ARM)}
insns, tables, blocks, armcode = {}, {}, set(), set()
calls, odd, undecoded, funcs = set(), collections.Counter(), [], {}
REG = re.compile(r"^(r\d+|sb|sl|fp|ip|sp|lr|pc)$")

def strip(mn, cc):
    """Remove the condition capstone adds inside IT blocks: 'addne.w' -> 'add.w'."""
    head, dot, rest = mn.partition(".")
    if cc != "al" and head.endswith(cc): head = head[:-2]
    return head + dot + rest

INV = dict(eq="ne", ne="eq", hs="lo", lo="hs", mi="pl", pl="mi", vs="vc", vc="vs", hi="ls", ls="hi", ge="lt", lt="ge", gt="le", le="gt")
def bound_of(hist, reg, at):
    """Table size: walks back from the jump, follows the register through moves and subtractions, and uses every compare with the branch that was (or was not) taken after it."""
    off = 0
    for i in range(len(hist) - 1, -1, -1):
        mn, ops, cc, addr, size = hist[i]; o = ops.split(", ")
        if mn.startswith("cmp"):
            if o[0] != reg or not o[1].startswith("#"): continue
            n = int(o[1][1:], 0)
            for j in range(i + 1, len(hist)):
                m2, o2, c2, a2, s2 = hist[j]
                if m2.startswith("cmp") or (m2.endswith("s") and m2 not in ("bics",) and c2 == "al"): break
                if c2 == "al" or m2 != "b" or o2[:1] != "#": continue
                nxt = hist[j + 1][3] if j + 1 < len(hist) else at; taken = nxt == int(o2[1:], 0); c = c2 if taken else INV[c2]
                u = n if c in ("ls", "le", "eq") else n - 1 if c in ("lo", "lt") else None
                if u is not None and u - off + 1 > 0: return u - off + 1        # the nearest one counts: earlier ones may belong to only one of the ways here
            continue
        if o[0] != reg or mn in ("str", "strb", "strh", "strd", "tst", "cbz", "cbnz", "b", "bl", "blx", "bx", "push"): 
            if mn in ("bl", "blx") and reg in ("r0", "r1", "r2", "r3", "ip", "lr"): break
            continue
        if cc != "al": break
        if mn in ("subs", "sub", "subw") and o[-1][:1] == "#": off += int(o[-1][1:], 0); reg = o[1] if len(o) == 3 else reg
        elif mn in ("adds", "add", "addw") and o[-1][:1] == "#": off -= int(o[-1][1:], 0); reg = o[1] if len(o) == 3 else reg
        elif mn in ("mov", "movs") and REG.match(o[1]): reg = o[1]
        elif mn in ("uxtb", "uxth") and o[-1] == reg: pass
        else: break
    return None
def trace(start, lo, hi, arm):
    """Follow one function; returns addresses outside lo..hi that it jumps to."""
    todo, leave = [(start, [])], set()
    while todo:
        a, hist = todo.pop()
        if a in blocks: continue
        if not (lo <= a < hi):
            leave.add(a); continue
        blocks.add(a); it = []
        hist = list(hist); half = {}; done = False
        while not done:
            got = False
            for addr, size, mn, ops in MD[arm].disasm_lite(code[a - BASE:min(a - BASE + 4096, TEXT_END - BASE)], a):
                got = True; a = addr + size
                if addr in insns: done = True; break
                cc = it.pop(0) if it else "al"
                h = struct.unpack_from("<H", code, addr - BASE)[0]
                if arm:
                    armcode.add(addr); k = code[addr - BASE + 3] >> 4; cc = CC[k] if k < 15 else "al"
                if size == 2 and h & 0xFF00 == 0xBF00 and h & 15:
                    fc, mask = (h >> 4) & 15, h & 15
                    n = 4 - ((mask & -mask).bit_length() - 1)
                    it = [CC[fc]] + [CC[(fc & 14) | ((mask >> (4 - k)) & 1)] for k in range(1, n)]
                    insns[addr] = (size, "it", "", "al"); continue
                m = strip(mn, cc); b = m.split(".")[0]
                if b[0] == "b" and b[1:] in CC: cc, b, m = b[1:], "b", "b"
                insns[addr] = (size, m, ops, cc); hist.append((b, ops, cc, addr, size))
                if b == "movw":
                    r, v = ops.split(", #"); half[r] = int(v, 0)
                elif b == "movt":
                    r, v = ops.split(", #")
                    if r in half: ptrs.add(half[r] | int(v, 0) << 16)
                if b in ("cbz", "cbnz"): todo.append((int(ops.split("#")[1], 0), hist[-16:]))
                elif b == "b" and ops[0] == "#":
                    t = int(ops.lstrip("#"), 0); todo.append((t, hist[-16:]))
                    if cc == "al": done = True; break
                elif b in ("bl", "blx") and ops[0] == "#": calls.add((addr, int(ops[1:], 0), b))
                elif b in ("tbb", "tbh"):
                    reg = ops.strip("[]").split(", ")[1]; n = bound_of(hist[:-1], reg, addr)
                    p = addr + 4 - BASE; w = 1 if b == "tbb" else 2; off = []
                    while n is None or len(off) < n:         # the table ends where its nearest target begins
                        if off and w * len(off) >= 2 * min(off): break
                        x = int.from_bytes(code[p + w * len(off):p + w * len(off) + w], "little")
                        if addr + 4 + 2 * x >= hi or 2 * x < w * (len(off) + 1): break
                        off.append(x)
                    if not off: odd["empty table"] += 1; undecoded.append((addr, "table"))
                    elif n and len(off) < n: odd["table shorter than its compare"] += 1
                    tables[addr] = [addr + 4 + 2 * x for x in off]
                    todo += [(t, []) for t in set(tables[addr])]; done = True; break
                elif cc == "al" and (b == "bx" or (b in ("pop", "ldm", "ldmia", "ldr", "ldmdb") and re.search(r"\bpc\}|^pc\b", ops)) or b in ("udf", "bkpt") and b == "udf"):
                    if b == "ldr": odd["ldr pc"] += 1; undecoded.append((addr, "ldr " + ops))
                    if b == "bx" and ops != "lr": odd["bx register"] += 1
                    done = True; break
                elif arm and b == "ldr" and ops.startswith("pc, [pc, ") and "lsl #2" in ops:      # ldrls pc, [pc, r, lsl #2]: a table of addresses
                    n = bound_of(hist[:-1], ops.split(", ")[2], addr); p = addr + 8 - BASE
                    if n is None: undecoded.append((addr, "ldr " + ops)); done = True; break
                    tables[addr] = list(struct.unpack_from("<%dI" % n, code, p)); todo += [(x, []) for x in set(tables[addr])]
                    if cc == "al": done = True; break
                    hist = []; todo.append((addr + 4, [])); done = True; break
                elif arm and b in ("mov",) and ops == "pc, lr" and cc == "al": done = True; break
                elif b in ("mov", "add") and ops.startswith("pc,") and not (arm and ops == "pc, lr"):
                    odd[b + " pc"] += 1; undecoded.append((addr, b + " " + ops)); done = True; break
            if not got:
                undecoded.append((a, "undecodable " + code[a - BASE:a - BASE + 4].hex())); odd["undecodable"] += 1; done = True
    return leave

t0 = time.time()
for M in MODS:
    code, data, BASE, TEXT_END, ex, ptrs = M["code"], M["data"], M["base"][0], M["text_end"], M["ex"], M["ptrs"]
    stub = set(M["imports"]); STUB_LO, STUB_HI = (min(stub), max(stub) + 16) if stub else (0, 0)
    inside = lambda a: BASE <= a < TEXT_END and not STUB_LO <= a < STUB_HI
    mode = {}                                                # start -> 1 for ARM, 0 for Thumb
    for a in M["known"]: mode[a & ~1] = 1 - (a & 1)
    for k in range(0, len(M["scan"]) // 4 * 4, 4):
        v, = struct.unpack_from("<I", M["scan"], k)
        if v & 1 and inside(v): ptrs.add(v)
    starts = {a for a in ex if inside(a)} | {a for a in mode if inside(a)}; traced = set(); first = len(calls)
    while True:
        new = {p & ~1 for p in ptrs if inside(p) and ((p & ~1) in ex or not linked["mods"][0]["name"] == M["name"])} if linked else set()
        for p in ptrs:
            if inside(p) and (p & ~1) in new and (p & 1 or not p & 3): mode.setdefault(p & ~1, 1 - (p & 1))
        if not M["scan"]: new = {a for a in new if a in mode and (a | 1) in ptrs or a in ex}      # even pointers into text are mostly constants
        for _, t, k in calls:
            if inside(t): new.add(t)
        starts |= new; todo_f = sorted(starts - traced)
        if not todo_f: break
        order = sorted(starts)
        for s in todo_f:
            traced.add(s); mode.setdefault(s, 0); i = bisect.bisect_right(order, s); hi = order[i] if i < len(order) else TEXT_END
            for x in trace(s, s, hi, mode[s]):
                if inside(x): starts.add(x); mode.setdefault(x, mode[s])
            # calls say what mode their target is in
        for a, t, k in calls:
            if inside(t): mode.setdefault(t, (a in armcode) ^ (k == "blx"))
        print(f"{M['name']}: {len(insns)} instructions, {len(starts)} starts, {time.time() - t0:.0f} s", flush=True)
    order = sorted(starts)
    funcs |= {s: (order[i + 1] if i + 1 < len(order) else TEXT_END) for i, s in enumerate(order)}
    for t in {t for a, t, k in calls if inside(t) and t in insns and (t in armcode) != ((a in armcode) ^ (k == "blx"))}:    # guessed wrong: once more
        want = 1 - (t in armcode); end = funcs[t]
        for a in range(t, end): insns.pop(a, None); blocks.discard(a); armcode.discard(a); tables.pop(a, None)
        calls -= {x for x in calls if t <= x[0] < end}; undecoded[:] = [u for u in undecoded if not t <= u[0] < end]
        mode[t] = want; trace(t, t, end, want)
    wrong = [(a, t) for a, t, k in calls if inside(t) and t in insns and (t in armcode) != ((a in armcode) ^ (k == "blx"))]
    print(f"  {sum(1 for s in starts if mode[s])} in ARM mode, {len(wrong)} calls into the wrong mode {[(hex(a), hex(b)) for a, b in wrong[:5]]}, text {BASE:#x}..{TEXT_END:#x}")
print("jump tables", len(tables), "| unusual:", dict(odd))
for a, w in undecoded[:40]: print("  ", hex(a), w)
pickle.dump(dict(funcs=funcs, insns=insns, tables=tables, arm=armcode, resolved=linked["resolved"] if linked else {}, imports=linked["host"] if linked else {},
                 calls=calls, undecoded=undecoded), open(out, "wb"))
c = collections.Counter(v[1] for v in insns.values())
print(len(insns), "instructions,", len(funcs), "functions,", len(c), "forms")