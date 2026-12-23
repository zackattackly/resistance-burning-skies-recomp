# Shows translated code: dis.py START [END]  (hex addresses)
import pickle, sys
m = pickle.load(open(r"C:\ResistanceRecomp\elf\map.pickle", "rb")); I = m["insns"]; a = int(sys.argv[1], 16); e = int(sys.argv[2], 16) if len(sys.argv) > 2 else m["funcs"].get(a, a + 64)
while a < e:
    if a in I:
        s, mn, o, c = I[a]; t = m["tables"].get(a); print(f"{a:x}  {mn}{'' if c == 'al' else '.' + c} {o}" + ("   -> " + " ".join(hex(x) for x in t) if t else "")
              + ("".join(f"   ; {n[0]} {n[1]}" for n in [m["imports"].get(int(o.lstrip('#'), 16))] if n) if mn in ("bl", "blx") and o[:1] == "#" else "")); a += s
    else: a += 2
