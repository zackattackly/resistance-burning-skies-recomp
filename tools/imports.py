import pickle,re,collections
m=pickle.load(open(r"C:\ResistanceRecomp\elf\map.pickle","rb"))
N={int(b,16):a for a,b in re.findall(r"\b\w*NID\w*\((\w+),\s*0x([0-9A-Fa-f]+)\)",open(r"C:\ResistanceRecomp\tools\vita3k_src\nids.inc").read())}
cnt=collections.Counter(t for _,t,k in m["calls"]); L=collections.defaultdict(list); miss=0
for a,(lib,nid) in m["imports"].items():
    n=N.get(nid); miss+=n is None; L[lib].append((n or f"?{nid:08X}")+(f"*{cnt[a]}" if cnt[a] else "*0"))
print("named",len(m["imports"])-miss,"unnamed",miss)
for lib in L: print(f"== {lib}:", " ".join(L[lib]))
print("== variables", {hex(a):(l,N.get(n,hex(n))) for a,(l,n) in m["impvars"].items()})
