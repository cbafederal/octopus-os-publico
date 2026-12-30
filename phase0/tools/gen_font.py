#!/usr/bin/env python3
"""Convierte fuentes PSF2 (Terminus) a un encabezado C con glifos Latin-1 + símbolos de UI."""
import gzip, struct, sys

EXTRA = [0x2022, 0x25CF, 0x25CB, 0x2500, 0x25B8, 0x2192, 0x2713, 0x2717, 0x2026, 0x25B2, 0x25BC, 0x2191, 0x2190]

def load(path):
    d = gzip.open(path).read()
    if d[:2] == b"\x36\x04":
        return load_psf1(d)
    magic, ver, hsz, flags, n, cb, h, w = struct.unpack("<IIIIIIII", d[:32])
    assert magic == 0x864AB572
    glyphs = [d[hsz + i * cb: hsz + (i + 1) * cb] for i in range(n)]
    umap, pos, idx = {}, hsz + n * cb, 0
    while pos < len(d) and idx < n:
        end = d.index(b"\xff", pos)
        chunk, pos = d[pos:end], end + 1
        i = 0
        while i < len(chunk):
            if chunk[i] == 0xFE: break
            b = chunk[i]; l = 1 if b < 0x80 else 2 if b < 0xE0 else 3 if b < 0xF0 else 4
            umap.setdefault(chunk[i:i + l].decode("utf-8", "replace"), idx); i += l
        idx += 1
    return w, h, (w + 7) // 8, glyphs, umap

def load_psf1(d):
    mode, h = d[2], d[3]
    n = 512 if mode & 1 else 256
    glyphs = [d[4 + i * h: 4 + (i + 1) * h] for i in range(n)]
    umap, pos = {}, 4 + n * h
    for idx in range(n):
        while pos + 1 < len(d):
            v = struct.unpack("<H", d[pos:pos + 2])[0]; pos += 2
            if v == 0xFFFF: break
            if v != 0xFFFE: umap.setdefault(chr(v), idx)
    return 8, h, 1, glyphs, umap

def emit(name, path, out):
    w, h, bpr, glyphs, umap = load(path)
    cps = list(range(32, 127)) + list(range(160, 256)) + EXTRA
    out.write(f"static const unsigned char {name}_bits[{len(cps)}][{h * bpr}] = {{\n")
    for cp in cps:
        g = glyphs[umap.get(chr(cp), umap.get("?"))]
        out.write("{" + ",".join(str(b) for b in g) + "},\n")
    out.write("};\n")
    out.write(f"static const unsigned short {name}_cps[{len(cps)}] = {{" + ",".join(map(str, cps)) + "};\n")
    out.write(f"static const font_t {name} = {{{w},{h},{bpr},{len(cps)},&{name}_bits[0][0],{name}_cps}};\n\n")

with open(sys.argv[1], "w") as out:
    out.write("/* Generado por tools/gen_font.py desde Terminus (SIL OFL 1.1). No editar. */\n")
    out.write("typedef struct { int w, h, bpr, n; const unsigned char *bits; const unsigned short *cps; } font_t;\n\n")
    base = "/usr/share/consolefonts/Uni2-TerminusBold"
    emit("font_s", base + "16.psf.gz", out)
    emit("font_m", base + "20x10.psf.gz", out)
    emit("font_l", base + "32x16.psf.gz", out)
