#!/usr/bin/env python3
"""make_font_tables.py : regenere les tables de largeurs des polices bitmap.

font.c charge, pour chaque police, un PNG (grille de glyphes) et une table
.txt (.tbl) decrivant la grille et la largeur de chaque glyphe :

    cell_w cell_h cols first count baseline pad em
    w_0 w_1 ... w_(count-1)

Le PNG est une grille cols x rows de cases cell_w x cell_h ; la case i
contient le caractere Latin-1 (first + i).  Les largeurs sont mesurees
directement dans l'image (colonnes d'encre), avec tolerance des bords :
certaines capitales accentuees debordent legerement de leur case.

Usage :  python3 tools/make_font_tables.py   (depuis la racine du projet)
"""
import os
import struct
import sys
import zlib

# (fichier, cell_w, cell_h, cols, first, count, baseline, pad, em)
FONTS = [
    ("font_num.png", 72, 77, 16, 32, 224, 59, 2, 56),   # Roboto Bold, chiffres
    ("font_ui.png",  38, 46, 16, 32, 224, 34, 2, 30),   # Fredoka One, interface
]
ALPHA_MIN = 40      # seuil : au-dessus = encre
GAP_TOL = 2         # trous horizontaux tolérés dans un meme glyphe


def load_rgba(path):
    d = open(path, 'rb').read()
    pos = 8
    w = h = bitd = ctype = None
    idat = b''
    while pos < len(d):
        ln, typ = struct.unpack('>I4s', d[pos:pos + 8])
        data = d[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            w, h, bitd, ctype = struct.unpack('>IIBB', data[:10])
        elif typ == b'IDAT':
            idat += data
        pos += 12 + ln
    if bitd != 8 or ctype not in (2, 6):
        sys.exit(f"{path} : PNG non gere (profondeur {bitd}, type {ctype})")
    ch = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat)
    stride = w * ch
    alpha = bytearray(w * h)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if ft == 1:
            for i in range(ch, stride):
                line[i] = (line[i] + line[i - ch]) & 255
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:
            for i in range(stride):
                a = line[i - ch] if i >= ch else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - ch] if i >= ch else 0
                b = prev[i]
                c = prev[i - ch] if i >= ch else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        for x in range(w):
            alpha[y * w + x] = line[x * ch + (3 if ctype == 6 else 0)]
        prev = line
    return w, h, alpha


def ink_width(alpha, w, cw, chh, x0, y0):
    """Largeur d'encre du glyphe : plus long run de colonnes encrées."""
    colink = []
    for x in range(cw):
        n = 0
        for y in range(chh):
            if alpha[(y0 + y) * w + x0 + x] > ALPHA_MIN:
                n += 1
        colink.append(n)
    best = 0
    start = None
    gap = 0
    for x in range(cw):
        if colink[x] > 0:
            if start is None:
                start = x
            gap = 0
        elif start is not None:
            gap += 1
            if gap > GAP_TOL:
                best = max(best, x - gap - start + 1)
                start = None
                gap = 0
    if start is not None:
        best = max(best, cw - gap - start)
    return best


def make_table(png, out_tbl, cw, chh, cols, first, count, baseline, pad, em):
    w, h, alpha = load_rgba(png)
    rows = (count + cols - 1) // cols
    if w != cols * cw or h < rows * chh:
        sys.exit(f"{png} : taille {w}x{h} incompatible avec {cols}x{rows} cases de {cw}x{chh}")
    widths = []
    for i in range(count):
        r, c = divmod(i, cols)
        cp = first + i
        ink = ink_width(alpha, w, cw, chh, c * cw, r * chh)
        if ink == 0 and cp in (32, 160):        # espace et espace insecable
            ink = round(0.26 * em)
        widths.append(ink + 2 * pad)
    with open(out_tbl, 'w') as f:
        f.write(' '.join(str(v) for v in (cw, chh, cols, first, count, baseline, pad, em)))
        f.write('\n')
        f.write(' '.join(str(v) for v in widths))
        f.write('\n')
    print(f"{out_tbl} : {count} glyphes, cell {cw}x{chh}, em {em}, baseline {baseline}")


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    assets = os.path.join(root, 'assets')
    for name, cw, chh, cols, first, count, baseline, pad, em in FONTS:
        png = os.path.join(assets, name)
        stem = os.path.splitext(name)[0]
        make_table(png, os.path.join(assets, stem + '.tbl'),
                   cw, chh, cols, first, count, baseline, pad, em)


if __name__ == '__main__':
    main()
