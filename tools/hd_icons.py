"""Upscales HUD pictures saved by F8 (run\\hud\\HASH_WxH.raw) 4x with Real-ESRGAN into run\\hd\\HASH.raw, which the game loads instead.
Made from the player's own game on this PC: never distribute run\\hud or run\\hd.  Usage: python hd_icons.py HASH [HASH ...]"""
import sys, os, struct, zlib, subprocess, glob, tempfile
RUN = r'C:\ResistanceRecomp\recomp\run'
ESR = os.environ.get('REALESRGAN') or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'realesrgan')      # the folder of realesrgan-ncnn-vulkan
def png_write(fn, w, h, rgba):
    raw = b''.join(b'\0' + rgba[y*w*4:(y+1)*w*4] for y in range(h))
    ck = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ck(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + ck(b'IDAT', zlib.compress(raw, 9)) + ck(b'IEND', b''))
def png_read(fn):
    d = open(fn, 'rb').read(); p = 8; idat = b''
    while p < len(d):
        n, t = struct.unpack('>I4s', d[p:p+8]); c = d[p+8:p+8+n]; p += 12 + n
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', c[:10])
        elif t == b'IDAT': idat += c
    assert bd == 8 and ct in (2, 6), (bd, ct)
    bpp = 4 if ct == 6 else 3; s = zlib.decompress(idat); out = bytearray(); prev = bytearray(w * bpp); i = 0
    for y in range(h):
        f = s[i]; row = bytearray(s[i+1:i+1+w*bpp]); i += 1 + w*bpp
        for x in range(len(row)):
            a = row[x-bpp] if x >= bpp else 0; b = prev[x]; c = prev[x-bpp] if x >= bpp else 0
            if f == 1: row[x] = (row[x] + a) & 255
            elif f == 2: row[x] = (row[x] + b) & 255
            elif f == 3: row[x] = (row[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2*c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        out += row; prev = row
    if bpp == 3: out = bytearray(b''.join(bytes(out[k:k+3]) + b'\xff' for k in range(0, len(out), 3)))
    return w, h, bytes(out)
os.makedirs(RUN + r'\hd', exist_ok=True); tmp = tempfile.mkdtemp()
for hsh in sys.argv[1:]:
    src = glob.glob(RUN + r'\hud\%s_*.raw' % hsh)[0]; d = open(src, 'rb').read(); w, h = struct.unpack('<II', d[:8])
    png_write(tmp + r'\in.png', w, h, d[8:8+w*h*4])
    subprocess.run([ESR + r'\realesrgan-ncnn-vulkan.exe', '-i', tmp + r'\in.png', '-o', tmp + r'\out.png', '-n', 'realesrgan-x4plus', '-s', '4', '-f', 'png'], check=True, capture_output=True)
    W, H, px = png_read(tmp + r'\out.png')
    open(RUN + r'\hd\%s.raw' % hsh, 'wb').write(struct.pack('<II', W, H) + px); print(hsh, '%dx%d -> %dx%d' % (w, h, W, H))
