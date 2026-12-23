"""Functions of calls.log with the strings they use.  ran.py [all|now|never] [REGEX on strings]   or  ran.py -t FUNC... (call tree downwards: which callees ran)"""
import sys, re, pickle, bisect
sys.argv0 = sys.argv; from xref import *
X = pickle.load(open(C, "rb")); L = {}
for l in open(r"C:\ResistanceRecomp\recomp\run\calls.log"):
    a, n, s, f = (int(x, 16) for x in l.split()); L[a] = (n, s, f)
inv = {}
for k, v in X.items():
    for r in v:
        if r in I: inv.setdefault(func(r), []).append((r, k))
if sys.argv[1] == "-t":
    for x in sys.argv[2:]:
        a = int(x, 16); print("%x now %d first frame %s" % (a, *([L[a][0], L[a][2]] if a in L else [0, "never"])))
        for r, k in sorted(inv.get(a, [])):
            s = st(k); t = k in m["funcs"] and k != a
            if t or s: print("  %x %s %x %s" % (r, I[r][1], k, repr(s) if s and not t else "now %d, first %d" % (L[k][0], L[k][2]) if k in L else m["imports"].get(k) or "NEVER"))
else:
    for a in F:
        n = L[a][0] if a in L else 0; w = "never" if a not in L else "now" if n else "past"
        if sys.argv[1] != "all" and w != sys.argv[1]: continue
        s = [st(k) for r, k in sorted(inv.get(a, [])) if st(k) and k not in m["funcs"]]
        if s and (len(sys.argv) < 3 or any(re.search(sys.argv[2], q) for q in s)): print("%x %s %d first %s <- %x  %s" % (a, w, n, L[a][2] if a in L else "-", L[a][1] if a in L else 0, [q[:40] for q in s[:6]]))
