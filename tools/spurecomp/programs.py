"""Locates every SPU program inside the game's PPU executable (read only)."""
import hashlib, re, struct

class Program:
    def __init__(s):
        s.name = ''; s.kind = ''; s.file_off = 0; s.base = 0; s.image = b''; s.entry = 0
        s.text = []; s.ro = []; s.pic = False; s.mem_size = 0; s.guid = b''; s.label = ''
        s.img_off = 0       # offset of image[0] inside the EBOOT
        s.roots = []
    def word(s, a):
        o = a - s.base
        return struct.unpack_from('>I', s.image, o)[0] if 0 <= o <= len(s.image) - 4 else None
    def in_text(s, a):
        return any(b <= a < e for b, e in s.text)
    def in_ro(s, a):
        return any(b <= a and a + 16 <= e for b, e in s.ro)

def _elf(d, off, idx):
    ty, m, _, entry, ph, sh, _, _, _, pn, _, sn, sx = struct.unpack('>HHIIIIIHHHHHH', d[off + 16:off + 52])
    if ty != 2 or m != 23: return None
    S = [struct.unpack('>10I', d[off + sh + k * 40:off + sh + k * 40 + 40]) for k in range(sn)]
    P = [struct.unpack('>8I', d[off + ph + k * 32:off + ph + k * 32 + 32]) for k in range(pn)]
    name = lambda s: d[off + S[sx][4] + s[0]:].split(b'\0', 1)[0].decode()
    p = Program(); p.kind = 'elf'; p.file_off = off; p.entry = entry
    load = [x for x in P if x[0] == 1]
    p.base = min(x[2] for x in load); end = max(x[2] + x[4] for x in load)
    p.mem_size = max(x[2] + x[5] for x in load) - p.base
    img = bytearray(end - p.base)
    for x in load: img[x[2] - p.base:x[2] - p.base + x[4]] = d[off + x[1]:off + x[1] + x[4]]
    p.image = bytes(img); p.img_off = off + load[0][1]
    p.file_end = off + max([sh + sn * 40] + [s[4] + (s[5] if s[1] != 8 else 0) for s in S])
    for s in S:
        n = name(s)
        if n == '.text': p.text.append((s[3], s[3] + s[5]))
        if n == '.rodata': p.ro.append((s[3], s[3] + s[5]))
        if n == '.SpuGUID': p.guid = d[off + s[4]:off + s[4] + 16]
        if n.startswith(('.ctors', '.dtors')) and s[1] == 1:
            for a in range(s[3], s[3] + s[5], 4):
                w = p.word(a)
                if w not in (0, 0xffffffff): p.roots.append(w)
        if s[1] == 7:
            p.label = d[off + s[4] + 20:off + s[4] + s[5]].split(b'\0')[0].decode('latin1')
    p.ro_exact = True
    p.name = f'elf{idx:02d}'
    return p

def scan(path):
    d = open(path, 'rb').read()
    progs, i = [], 0
    while (i := d.find(b'\x7fELF\x01\x02', i)) >= 0:
        p = _elf(d, i, len(progs))
        if p: progs.append(p)
        i += 4
    elfs = list(progs)
    inside = lambda o: any(p.file_off <= o < p.file_end for p in elfs)
    # Raw images start with the 16-byte SPU GUID (four "ila $2" words), 128-byte aligned.
    guid = re.compile(rb'[\x42\x43]..\x02[\x42\x43]..\x82[\x42\x43]..\x02[\x42\x43]..\x82', re.S)
    starts = [m.start() for m in guid.finditer(d) if m.start() % 128 == 0 and not inside(m.start())]
    bounds = sorted(starts + [p.file_off for p in elfs] + [0xe40000 if len(d) > 0xe40000 else len(d)])
    # A WWS job says how long its code is. Only another program or the end of the file may cut it short, not 0xE40000 (the end of the
    # programs in 1.01's EBOOT): in 1.29 wws31 starts at 0xE3BB00 with 0x137A0 bytes of code, and was cut to 0x4500 ("branch to an
    # address that was not recompiled" at its calls past that, 0xFD50 after the bridge in Corinth Sands).
    real_bounds = sorted(starts + [p.file_off for p in elfs] + [len(d)])
    n = 0
    for o in starts:
        nxt = next(b for b in bounds if b > o)
        hdr = struct.unpack('>8I', d[o + 16:o + 48])
        p = Program(); p.file_off = p.img_off = o; p.guid = d[o:o + 16]
        if hdr[4] == 0xc0dec0de:
            p.kind = 'wws'; p.base = hdr[6]
            # Modules linked at the job area base (0x4000) use absolute addresses; those linked at 0 relocate.
            p.pic = p.base == 0
            size = min(hdr[1], next(b for b in real_bounds if b > o) - o); p.mem_size = hdr[1] + hdr[2]
            p.entry = p.base + hdr[0]; p.text = [(p.base + 0x30, p.base + size)]
            p.name = f'wws{n:02d}'; n += 1
        elif hdr[0] == 0x4400a850:                  # SPURS job chain binary, linked at 0
            p.kind = 'spursjob'; p.pic = True; p.base = 0; size = nxt - o; p.mem_size = size
            p.entry = 0x10; p.text = [(0x10, size)]; p.name = 'spursjob'
        else:                                       # SPURS policy modules run at 0xA00
            p.kind = 'policy'; p.base = 0xa00; size = nxt - o; p.mem_size = size
            p.entry = 0xa10; p.text = [(0xa10, 0xa00 + size)]
            p.name = f'policy{sum(q.kind == "policy" for q in progs)}'
            # The WWS job manager builds "bra 0xa2c" in a register and stores it at address 0 as its interrupt vector.
            if p.name == 'policy0': p.roots = [0xa2c]
        p.image = d[o:o + size]
        progs.append(p)
    for p in progs:
        p.hash = hashlib.sha1(p.image).hexdigest()
    return progs
