import pickle, struct, sys, collections
sys.path.insert(0, r"C:\ResistanceRecomp\tools")
from usse_bits import INSTS
T = []
for n, p, f in INSTS:
    mask = val = 0; fl = {}
    for i, ch in enumerate(p):
        b = 63 - i
        if ch in "01": mask |= 1 << b; val |= int(ch) << b
        elif ch in f: fl.setdefault(f[ch], []).append(b)
    T.append((n, mask, val, fl))
def dec(w):
    for n, m, v, fl in T:
        if w & m == v:
            return n, {k: sum(((w >> b) & 1) << (len(bs) - 1 - i) for i, b in enumerate(bs)) for k, bs in fl.items()}
    return "??", {}
if __name__ == "__main__":
    P = pickle.load(open(r"C:\ResistanceRecomp\elf\gxps.pickle", "rb")); C = collections.Counter(); S = collections.Counter(); X = collections.defaultdict(collections.Counter); ex = {}
    for g, nm in P:
        h = struct.unpack_from("<I", g, 20)[0]; S["vertex" if not h & 1 else "fragment"] += 1
        for b, t in ((1,"perinst"),(3,"discard"),(4,"depth"),(5,"sprite"),(6,"nativecolor"),(7,"fragcolor"),(14,"store"),(17,"index"),(18,"instance")):
            if h >> b & 1: S[t] += 1
        u = struct.unpack_from("<I", g, 0x20 - 8 + 0)[0]
        def U(o): return struct.unpack_from("<I", g, o)[0]
        for k, o in (("scratch", 0x50), ("thread", 0x54), ("literalbuf", 0x58), ("databuf", 0x5C), ("texbuf", 0x60), ("literals", 0x70), ("ubufs", 0x78), ("depsamplers", 0x80)):
            if U(o): S[k] += 1
        if g[0x3A] > 1: S["phases>1"] += 1
        for a, b in ((0x40 + U(0x40), U(0x3C)), (0x48 + U(0x48), (0x4C + U(0x4C) - 0x48 - U(0x48)) // 8)):
            for i in range(b):
                w = struct.unpack_from("<Q", g, a + i * 8)[0]; n, f = dec(w); C[n] += 1; ex.setdefault(n, (nm, i))
                def note(*ks): X[n][" ".join(f"{k}={f[k]}" for k in ks)] += 1
                if n in ("v32nmad", "v16nmad"): note("op2")
                if n == "vmad" or n == "vdp": note("opcode2", "repeat_count", "repeat_mode")
                if n == "vcomp": note("op2", "src_type", "dest_type", "repeat_count")
                if n == "vmov": note("move_type", "move_data_type", "repeat_count")
                if n == "vpck": note("src_fmt", "dest_fmt", "scale", "repeat_count")
                if n == "vtst": note("alu_sel", "alu_op", "prec", "chan_cc", "rpt_count")
                if n == "vtstmsk": note("alu_sel", "alu_op", "prec", "tst_mask_type")
                if n == "vbw": note("op1", "op2", "repeat_count", "repeat_sel", "bitwise_partial")
                if n == "smp": note("fconv_type", "mask_count", "dim", "lod_mode", "sb_mode", "src0_type", "dest_use_pa", "minpack")
                if n == "br": note("br_type", "pred", "save_link", "exception"); X["br"]["back" if f["br_off"] >> 19 else "fwd"] += 1
                if n == "vldst": note("op1", "mode", "addr_mode", "data_type", "moe_expand", "increment_or_decrement", "range_enable")
                if n == "vdual": note("dual_op1", "dual_op1_ext_vec3_or_has_w_vec4", "dual_op2", "dual_op2_ext", "comp_count_type", "type_f16")
                if n == "i32mad": note("src2_type", "is_signed", "repeat_count")
                if n == "i16mad": note("mode", "src1_format", "src2_format")
                if n == "sop2": note("cop", "aop", "count")
                if n == "sop3": note("cop", "aop")
                if n == "spec": note("category")
                if n == "smlsi": note("dest_inc_mode","src0_inc_mode","src1_inc_mode","src2_inc_mode","dest_inc","src0_inc","src1_inc","src2_inc")
    print(S); print(C); print(ex)
    for n in X: print(n, len(X[n]), ["%s:%d" % a for a in X[n].most_common(45)])
