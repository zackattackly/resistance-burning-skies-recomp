"""Installer step: takes the player's own copy of the game (a .vpk / .zip or an unpacked folder, and the update separately if it is not in there)
and places it for the port: TARGET\\game\\updated and the four unpacked programs in TARGET\\elf.

usage: gamefiles.py check SOURCE [SOURCE ...]            only looks; exit 0 = complete, 2 = the update is missing, 1 = not usable
       gamefiles.py place TARGET SOURCE [SOURCE ...]     looks, then writes

Programs inside a VPK are plain (only packed), so they are just unpacked here. Programs still locked by the Vita's copy protection are refused:
nothing in this file can open them, on purpose. Later sources go over earlier ones (game first, then update). Standard library only.
"""
import hashlib, os, re, shutil, struct, sys, zipfile, zlib

TITLE = "PCSA00008"
PSA_SIZE = 2351942348
# The four programs of version 1.02: entry point, object type, then per segment (type, file offset, address, size in file, size in memory, flags, alignment, SHA-256 or None).
# The offsets are where make.ps1 expects them, so that the result is the same file whatever tool packed the game.
PROGRAMS = {
    "eboot_updated": (0x715bd8, 0xfe00, (
        (0x1, 0x1000, 0x81000000, 0x85ca34, 0x85ca40, 0x5, 0x1000, "2d50e375ec6378eb04523192798287c992d1e821f3c48517f7b12c0250db831f"),
        (0x1, 0x85e000, 0x8185d000, 0x5542c, 0x7dcea4, 0x6, 0x1000, "1d3b132c5afbec912238f64fc49a1fc81e1acf31019be50b1b7fda1a86a8cbfa"),
        (0x6fffff01, 0x8b3430, 0x0, 0x3a67, 0x0, 0x0, 0x10, None),
    )),
    "libc": (0x2dd1c, 0xfe04, (
        (0x1, 0x1000, 0x81000000, 0x3c23c, 0x3c23c, 0x5, 0x1000, "7ed7fb97a836af2d40ba83095f56872b169058496def979f6ff3f9929e4b3609"),
        (0x1, 0x3e000, 0x8103d000, 0x15a4, 0x2344, 0x6, 0x1000, "120c82a0c2657a4117e61bf5a2436afa937d86de17548dc0a85eca21324fd601"),
        (0x60000000, 0x3f5d0, 0x0, 0x118c8, 0x0, 0x0, 0x10, "60d32177d3eed98a732ea8117281addd9e24e29782e0b1ab600175ad018f49ef"),
        (0x60000000, 0x50ea0, 0x0, 0x414, 0x0, 0x10000, 0x10, "fa258ddf9889d6107426baaf785a27fa09271d831b72e2e666dd724672ad8fd4"),
        (0x6fffff01, 0x3f5b0, 0x0, 0x20, 0x0, 0x0, 0x10, None),
    )),
    "libfios2": (0x1bca8, 0xfe04, (
        (0x1, 0x1000, 0x81000000, 0x221a8, 0x221a8, 0x5, 0x1000, "e7bd4d8870ef50aa502a75523a10c53551c0fa05fcba7c688117f00feba20356"),
        (0x1, 0x24000, 0x81023000, 0x48b0, 0x51b8, 0x6, 0x1000, "3149683c4cd861ac2dd2447d77b864fbf62d95249a066c71f8ceac2d18b8f746"),
        (0x60000000, 0x288d0, 0x0, 0xffc0, 0x0, 0x0, 0x10, "4659f08a274057f04476ae0b2bd6a87dea880d98f0fb08cf7cb391252913dde5"),
        (0x60000000, 0x38890, 0x0, 0x42c, 0x0, 0x10000, 0x10, "498d79bd54a08c9d3caf6f716d441ed90a5a9a8238729d3fa93cca769b23909c"),
        (0x6fffff01, 0x288b0, 0x0, 0x20, 0x0, 0x0, 0x10, None),
    )),
    "libult": (0x10b40, 0xfe04, (
        (0x1, 0x1000, 0x81000000, 0x14044, 0x14044, 0x300005, 0x1000, "a8961b62da5d470ec881501cd2777cdf4b7b5fb80db3c0b34e7e30ad8c8b4529"),
        (0x1, 0x16000, 0x81015000, 0x800, 0x814, 0x700006, 0x1000, "bde339f0277d5e2eb13d37e25531dd737d3df7890a2a5ebed2eba1383e54aa92"),
        (0x60000000, 0x16820, 0x0, 0xbd78, 0x0, 0x0, 0x10, "b0db4fa48a5b64ef3d7b16cd84cde17ade69e852d42ad651e914ef8d6a454f13"),
        (0x60000000, 0x225a0, 0x0, 0x48, 0x0, 0x10000, 0x10, "246ef0246f6eda0ad9d86092959c5b69446f0888d29888f6c0de077b29560438"),
        (0x6fffff01, 0x16800, 0x0, 0x20, 0x0, 0x0, 0x10, None),
    )),
}


class Bad(Exception):
    pass


class Folder:
    def __init__(self, path):
        self.path = path
        self.names = {}
        for d, _, fs in os.walk(path):
            for f in fs:
                self.names[os.path.relpath(os.path.join(d, f), path).replace("\\", "/")] = None

    def full(self, n): return os.path.join(self.path, n)
    def size(self, n): return os.path.getsize(self.full(n))
    def open(self, n): return open(self.full(n), "rb")


class Zip:
    def __init__(self, path):
        self.path = path
        self.z = zipfile.ZipFile(path)
        self.names = {}
        for i in self.z.infolist():
            n = i.filename.replace("\\", "/")
            if n.endswith("/"):
                continue
            if n.startswith("/") or ":" in n or ".." in n.split("/"):
                raise Bad("This archive has unsafe file names in it: " + n)
            if i.flag_bits & 1:
                raise Bad("This archive has a password.")
            self.names[n] = i

    def size(self, n): return self.names[n].file_size
    def open(self, n): return self.z.open(self.names[n])


def source(path):
    if os.path.isdir(path):
        return Folder(path)
    if not os.path.isfile(path):
        raise Bad("Not found: " + path)
    try:
        return Zip(path)
    except zipfile.BadZipFile:
        raise Bad(os.path.basename(path) + " is damaged or not a VPK / ZIP file.")


def title_of(s, name):
    try:
        with s.open(name) as f:
            d = f.read()
        k, v, n = struct.unpack_from("<III", d, 8)
        for i in range(n):
            a, _, ln, _, o = struct.unpack_from("<HHIII", d, 20 + 16 * i)
            if d[k + a:d.index(b"\0", k + a)] == b"TITLE_ID":
                return d[v + o:v + o + ln].strip(b"\0").decode()
    except Exception:
        pass
    return ""


def roots(s):
    """The folders in a source that hold (a part of) the game, the update after the game."""
    low = {n.lower(): n for n in s.names}
    found = set()
    for n in low:
        for mark in ("build.psa", "eboot.bin", "frontend/hud.gfx"):
            if n == mark or n.endswith("/" + mark):
                found.add(n[:-len(mark)])
    out = []
    for r in found:
        t = title_of(s, low[r + "sce_sys/param.sfo"]) if r + "sce_sys/param.sfo" in low else ""
        if t and t != TITLE:
            print("  Not used: this is %s, not %s (%s)" % (t, TITLE, r or "the main folder"))
            continue
        if not t and re.search(r"pcs[a-z]\d{5}", r) and TITLE.lower() not in r:
            continue
        rank = 2 if "repatch" in r else 1 if "patch" in r or "update" in r else 0
        out.append((rank, "build.psa" not in [x[len(r):] for x in low if x.startswith(r) and x.count("/") == r.count("/")], r))
    return [r for _, _, r in sorted(out)]


def segments(b):
    """The segments of an ELF or of a program packed as SELF without encryption: [(type, address, data)]"""
    if b[:4] == b"\x7fELF":
        po, = struct.unpack_from("<I", b, 28)
        ps, n = struct.unpack_from("<HH", b, 42)
        return [(p[0], p[2], b[p[1]:p[1] + p[4]]) for p in (struct.unpack_from("<8I", b, po + ps * i) for i in range(n))]
    if b[:4] != b"SCE\0":
        raise Bad("not a program")
    _, _, _, _, elfo, phdro, _, sego = struct.unpack_from("<8Q", b, 32)
    n, = struct.unpack_from("<H", b, elfo + 44)
    out = []
    for i in range(n):
        p = struct.unpack_from("<8I", b, phdro + 32 * i)
        off, size, comp, _, plain, _ = struct.unpack_from("<QQIIII", b, sego + 32 * i)
        d = b[off:off + size]
        if plain == 1 and p[4]:
            raise Bad("locked")
        if comp == 2 and p[4]:
            d = zlib.decompressobj().decompress(d, p[4] + 1)
        out.append((p[0], p[2], d[:p[4]]))
    return out


def build(name, b):
    """The unpacked program, or None if this is not the version the port is made for."""
    entry, etype, want = PROGRAMS[name]
    have = segments(b)
    out = bytearray(b"\x7fELF" + bytes([1, 1, 1]) + bytes(9) + struct.pack("<HHIIIIIHHHHHH", etype, 40, 1, entry, 52, 0, 0x5000000, 52, 32, len(want), 0, 0, 0))
    for t, off, addr, fs, ms, fl, al, _ in want:
        out += struct.pack("<8I", t, off, addr, 0, fs, ms, fl, al)
    for t, off, addr, fs, ms, fl, al, sha in want:
        d = next((x for ht, ha, x in have if ht == t and len(x) == fs and (sha is None or hashlib.sha256(x).hexdigest() == sha)), None)
        if d is None:
            if sha is not None:
                return None
            d = bytes(fs)          # a note of Sony's tools; not every packer keeps it and the port does not read it
        if len(out) < off + fs:
            out.extend(bytes(off + fs - len(out)))
        out[off:off + fs] = d
    return bytes(out)


def plan(paths):
    files, programs, locked, other, cands = {}, {}, set(), set(), []
    for p in paths:
        s = source(p)
        rs = roots(s)
        for r in rs:
            for n in s.names:
                if n.lower().startswith(r) and not any(q != r and q.startswith(r) and n.lower().startswith(q) for q in rs):
                    files[n[len(r):].lower()] = (s, n, n[len(r):])
        cands += [(s, n) for n in s.names if re.search(r"\.(bin|suprx|elf|self|velf)$", n.lower())]
    # the newest copy of each program first, then any other file with a fitting name
    for name in PROGRAMS:
        base = "eboot" if name == "eboot_updated" else name
        main = files.get("eboot.bin" if base == "eboot" else "sce_module/%s.suprx" % base)
        tries = ([main[:2]] if main else []) + [c for c in reversed(cands) if base in c[1].lower().rsplit("/", 1)[-1]]
        for s, n in tries:
            if s.size(n) > 64 << 20:
                continue
            try:
                with s.open(n) as f:
                    b = f.read()
                e = build(name, b)
            except Bad as x:
                if str(x) == "locked":
                    locked.add(base)
                continue
            except (struct.error, zlib.error, zipfile.BadZipFile, IndexError):
                continue
            if e:
                programs[name] = e
                break
            other.add(base)
    if not files:
        raise Bad("The game was not found in there. Pick the VPK of Resistance: Burning Skies (%s), or the folder it was unpacked to." % TITLE)
    psa = files.get("build.psa")
    if psa:
        with psa[0].open(psa[1]) as f:
            head = f.read(4)
        if head != b"PSAR":
            raise Bad("build.psa is still locked by the Vita's copy protection. The installer needs an unlocked copy, as in a VPK.")
        if psa[0].size(psa[1]) != PSA_SIZE:
            raise Bad("build.psa is not complete or is from another version (%d bytes, it should be %d)." % (psa[0].size(psa[1]), PSA_SIZE))
    missing = [m for m in ("build.psa", "hud_settings.ini", "misc/commandlineargs.txt") if m not in files]
    missing += [m for m in ("audio/kl/", "audio/lx/", "audio/mf/", "audio/vo/", "video/") if not any(f.startswith(m) for f in files)]
    no_update = not any(f.startswith("frontend/") for f in files) or ("eboot_updated" not in programs and "eboot" not in locked)
    if not missing and not no_update:
        lost = [n for n in PROGRAMS if n not in programs]
        if lost:
            names = ", ".join("eboot.bin" if n == "eboot_updated" else n + ".suprx" for n in lost)
            if any(("eboot" if n == "eboot_updated" else n) in locked for n in lost):
                raise Bad("Still locked by the Vita's copy protection: %s. The installer needs an unlocked copy, as in a VPK." % names)
            raise Bad("Missing or from another version: %s. The port needs %s with update 1.02." % (names, TITLE))
    return files, programs, missing, no_update


def place(target, files, programs):
    g = os.path.join(target, "game", "updated")
    total = sum(s.size(n) for s, n, _ in files.values())
    done, shown = 0, -1
    for s, n, rel in files.values():
        dst = os.path.join(g, *rel.split("/"))
        size = s.size(n)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not (size > 50 << 20 and os.path.isfile(dst) and os.path.getsize(dst) == size):
            tmp = dst + ".part"
            if os.path.lexists(tmp):
                os.remove(tmp)
            linked = False
            if isinstance(s, Folder):
                if os.path.exists(dst) and os.path.samefile(dst, s.full(n)):
                    linked = None          # already there
                else:
                    try:
                        os.link(s.full(n), tmp)
                        linked = True
                    except OSError:
                        pass
            if linked is False:
                with s.open(n) as a, open(tmp, "wb") as b:
                    while True:
                        d = a.read(8 << 20)
                        if not d:
                            break
                        b.write(d)
                        done += len(d)
                        p = done * 100 // max(total, 1)
                        if p // 10 != shown:
                            shown = p // 10
                            print("  %d%%" % (shown * 10), flush=True)
                done -= size
            if linked is not None:
                os.replace(tmp, dst)          # never writes into an old file: it may be a link to the player's own copy
        done += size
    os.makedirs(os.path.join(target, "elf"), exist_ok=True)
    for name, b in programs.items():
        p = os.path.join(target, "elf", name + ".elf")
        with open(p + ".part", "wb") as f:
            f.write(b)
        os.replace(p + ".part", p)


def main(a):
    if len(a) < 2 or a[0] not in ("check", "place"):
        print(__doc__)
        return 1
    try:
        files, programs, missing, no_update = plan(a[1:] if a[0] == "check" else a[2:])
        if missing and "build.psa" in missing and not no_update:
            raise Bad("This is only the update. The game itself (build.psa) is missing.")
        if missing:
            raise Bad("Missing from the game files: " + ", ".join(missing))
        if no_update:
            print("  The game was found, but update 1.02 is not in there.")
            return 2
        if a[0] == "place":
            place(a[1], files, programs)
        print("  Game files: complete, %s with update 1.02 (%d files)" % (TITLE, len(files)))
        return 0
    except Bad as x:
        print("  " + str(x))
    except (OSError, zipfile.BadZipFile, zlib.error, EOFError) as x:
        print("  The game files could not be read or written: %s" % x)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
