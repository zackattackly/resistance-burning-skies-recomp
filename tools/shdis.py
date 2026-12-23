"""Lists one shader program: python shdis.py gxps.pickle HASH"""
import sys, pickle, struct
from gxp2glsl import decode, fnv
for g, nm in pickle.load(open(sys.argv[1], "rb")):
    if fnv(g) != int(sys.argv[2], 16): continue
    U = lambda o: struct.unpack_from("<I", g, o)[0]
    print(nm, "frag" if U(0x14) & 1 else "vert", hex(U(0x14)), "PA/SA", struct.unpack_from("<HH", g, 0x30), "temps", U(0x34), "phases", U(0x38) >> 16)
    print("cont", [struct.unpack_from("<4H", g, 0x94 + U(0x94) + 8 * i) for i in range(U(0x90))]); print("ub", [struct.unpack_from("<HHi", g, 0x7C + U(0x7C) + 8 * i) for i in range(U(0x78))]); print("dep", [struct.unpack_from("<HH", g, 0x84 + U(0x84) + 4 * i) for i in range(U(0x80))])
    for n, a, c in (("secondary", 0x48 + U(0x48), (0x4C + U(0x4C) - 0x48 - U(0x48)) // 8), ("primary", 0x40 + U(0x40), U(0x3C))):
        print(n)
        for i in range(c): k, f = decode(struct.unpack_from("<Q", g, a + 8 * i)[0]); print(i, k, {x: y for x, y in f.items() if y})
