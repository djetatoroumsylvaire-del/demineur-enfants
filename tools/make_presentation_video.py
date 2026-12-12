#!/usr/bin/env python3
"""make_presentation_video.py : genere une video-slideshow GIF du projet.

Aucune dependance : les diapositives sont dessinees avec les polices bitmap
du jeu (assets/font_num.png, assets/font_ui.png) et assemblees en GIF
anime (8 secondes par diapositive, boucle infinie).

Usage :  python3 tools/make_presentation_video.py
Sortie : docs/demineur-presentation.gif
"""
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, 'assets')
OUT = os.path.join(ROOT, 'docs', 'demineur-presentation.gif')

W, H = 1280, 720          # taille finale
S = 2                     # supersampling : rendu en W*S x H*S
SECONDS_PER_SLIDE = 8

BG = (10, 12, 34)
PANEL = (22, 27, 62)
INK = (238, 241, 255)
MUTED = (150, 162, 214)
GOLD = (255, 200, 92)
BLUE = (110, 193, 255)
GREEN = (94, 230, 168)
PINK = (255, 107, 122)
PURPLE = (181, 146, 255)

# ---------------------------------------------------------------- PNG decoder
def load_alpha(path):
    d = open(path, 'rb').read()
    pos, idat = 8, b''
    while pos < len(d):
        ln, typ = struct.unpack('>I4s', d[pos:pos + 8])
        data = d[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            w, h, bitd, ctype = struct.unpack('>IIBB', data[:10])
        elif typ == b'IDAT':
            idat += data
        pos += 12 + ln
    assert bitd == 8 and ctype == 6
    ch = 4
    raw = zlib.decompress(idat)
    stride = w * ch
    alpha = bytearray(w * h)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]; p += 1
        line = bytearray(raw[p:p + stride]); p += stride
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
            alpha[y * w + x] = line[x * ch + 3]
        prev = line
    return w, h, alpha

class Font:
    def __init__(self, name):
        png = os.path.join(ASSETS, name + '.png')
        tbl = os.path.join(ASSETS, name + '.tbl')
        self.w, self.h, self.alpha = load_alpha(png)
        vals = open(tbl).read().split()
        self.cw, self.chh, self.cols, self.first, self.count, \
            self.baseline, self.pad, self.em = [int(v) for v in vals[:8]]
        self.widths = [int(v) for v in vals[8:8 + self.count]]

    def glyph(self, cp):
        i = cp - self.first
        if i < 0 or i >= self.count:
            i = ord('?') - self.first
        r, c = divmod(i, self.cols)
        x0, y0 = c * self.cw, r * self.chh
        return x0, y0

# ------------------------------------------------------------------ dessin
def utf8_text(s):
    out = []
    for ch in s:
        cp = ord(ch)
        out.append(cp)
    return out

def draw_text(cv, x, y_base, size, color, s, font):
    """Dessine du texte a l'echelle size/em ; (x, y_base) = debut de ligne de base."""
    scale = size / font.em
    for cp in utf8_text(s):
        i = cp - font.first
        if i < 0 or i >= font.count:
            i = ord('?') - font.first
        gx, gy = font.glyph(cp)
        adv = font.widths[i] * scale
        dw = int(round(font.cw * scale))
        dh = int(round(font.chh * scale))
        dx0 = int(round(x - font.pad * scale))
        dy0 = int(round(y_base - font.baseline * scale))
        fr, fg, fb = color
        for dy in range(dh):
            sy = gy + int(dy / scale)
            sy = min(sy, font.h - 1)
            row = dy0 + dy
            if row < 0 or row >= H * S:
                continue
            base_row = row * W * S
            for dx in range(dw):
                sx = gx + min(int(dx / scale), font.cw - 1)
                a = font.alpha[sy * font.w + sx]
                if a <= 8:
                    continue
                px = dx0 + dx
                if px < 0 or px >= W * S:
                    continue
                o = (base_row + px) * 3
                t = a / 255.0
                cv[o] = int(cv[o] + (fr - cv[o]) * t)
                cv[o + 1] = int(cv[o + 1] + (fg - cv[o + 1]) * t)
                cv[o + 2] = int(cv[o + 2] + (fb - cv[o + 2]) * t)
        x += adv
    return x

def text_width(s, size, font):
    scale = size / font.em
    w = 0
    for cp in utf8_text(s):
        i = cp - font.first
        if i < 0 or i >= font.count:
            i = ord('?') - font.first
        w += font.widths[i] * scale
    return w

def wrap(s, size, font, max_w):
    words = s.split(' ')
    lines, cur = [], ''
    for word in words:
        test = word if not cur else cur + ' ' + word
        if text_width(test, size, font) <= max_w or not cur:
            cur = test
        else:
            lines.append(cur)
            cur = word
    if cur:
        lines.append(cur)
    return lines

def fill_rect(cv, x, y, w, h, color):
    x, y = max(0, x), max(0, y)
    x2, y2 = min(W * S, x + w), min(H * S, y + h)
    r, g, b = color
    for row in range(y, y2):
        base = (row * W * S + x) * 3
        for px in range(x, x2):
            o = base + (px - x) * 3
            cv[o] = r; cv[o + 1] = g; cv[o + 2] = b

# --------------------------------------------------------------- contenu
UI = Font('font_ui')       # Fredoka One   : titres
NUM = Font('font_num')     # Roboto Bold   : corps

MARGIN = 130
CONTENT_W = W * S - 2 * MARGIN

def new_canvas():
    cv = bytearray(W * S * H * S * 3)
    fill_rect(cv, 0, 0, W * S, H * S, BG)
    return cv

def begin_slide(cv, title):
    y = 150
    draw_text(cv, MARGIN, y, 96, GOLD, title, UI)
    tw = text_width(title, 96, UI)
    fill_rect(cv, MARGIN, y + 26, int(tw), 10, GOLD)
    return y + 26 + 90

def render_blocks(cv, y, blocks):
    for blk in blocks:
        kind = blk[0]
        if kind == 'h3':
            y += 30
            draw_text(cv, MARGIN, y, 58, BLUE, blk[1], NUM)
            y += 34
        elif kind == 'li':
            size = 52
            lines = wrap(blk[1], size, NUM, CONTENT_W - 60)
            for k, ln in enumerate(lines):
                if k == 0:
                    fill_rect(cv, MARGIN + 6, y - size // 2 + 8, 16, 16, GOLD)
                draw_text(cv, MARGIN + 50, y, size, INK, ln, NUM)
                y += int(size * 1.35)
        elif kind == 'card':
            title, body = blk[1], blk[2]
            size_t, size_b = 46, 42
            blines = wrap(body, size_b, NUM, CONTENT_W - 90)
            hgt = int(size_b * 1.35) * len(blines) + 130
            fill_rect(cv, MARGIN, y, CONTENT_W, hgt, PANEL)
            draw_text(cv, MARGIN + 36, y + 62, size_t, GOLD, title, NUM)
            yy = y + 62 + int(size_t * 1.4)
            for ln in blines:
                draw_text(cv, MARGIN + 36, yy, size_b, INK, ln, NUM)
                yy += int(size_b * 1.35)
            y += hgt + 26
        elif kind == 'code':
            size = 44
            lines = blk[1]
            hgt = int(size * 1.5) * len(lines) + 56
            fill_rect(cv, MARGIN, y, CONTENT_W, hgt, (13, 17, 48))
            yy = y + 66
            for ln in lines:
                draw_text(cv, MARGIN + 36, yy, size, GREEN, ln, NUM)
                yy += int(size * 1.5)
            y += hgt + 26
        elif kind == 'cols3':
            items = blk[1]
            gap = 30
            bw = (CONTENT_W - 2 * gap) // 3
            for k, (t, body) in enumerate(items):
                bx = MARGIN + k * (bw + gap)
                blines = wrap(body, 38, NUM, bw - 50)
                hgt = 200 + int(38 * 1.4) * len(blines)
                fill_rect(cv, bx, y, bw, hgt, PANEL)
                draw_text(cv, bx + 26, y + 64, 46, GOLD, t, NUM)
                yy = y + 64 + 66
                for ln in blines:
                    draw_text(cv, bx + 26, yy, 38, MUTED, ln, NUM)
                    yy += int(38 * 1.4)
            y += 320
        elif kind == 'note':
            draw_text(cv, MARGIN, y, 46, MUTED, blk[1], NUM)
            y += 70
        elif kind == 'space':
            y += blk[1]
    return y

def footer(cv, idx, total):
    draw_text(cv, MARGIN, H * S - 60, 38, MUTED,
              'Demineur en C - projet de bout en bout', NUM)
    s = '%d / %d' % (idx + 1, total)
    draw_text(cv, W * S - MARGIN - text_width(s, 38, NUM), H * S - 60, 38, MUTED, s, NUM)

def slide_title():
    cv = new_canvas()
    draw_text(cv, MARGIN, 300, 60, MUTED, 'Projet de programmation en C11', NUM)
    draw_text(cv, MARGIN, 480, 120, GOLD, 'Un Demineur moderne', UI)
    draw_text(cv, MARGIN, 640, 120, GOLD, 'pour les enfants', UI)
    chips = [('C11', GREEN), ('SDL3', BLUE), ('CMake', PURPLE),
             ('Tests unitaires', PINK), ('Logique / Affichage separes', GOLD)]
    x = MARGIN
    for label, col in chips:
        wpx = int(text_width(label, 46, NUM)) + 70
        fill_rect(cv, x, 800, wpx, 90, PANEL)
        draw_text(cv, x + 35, 862, 46, col, label, NUM)
        x += wpx + 28
    draw_text(cv, MARGIN, 1120, 48, MUTED,
              'Interface graphique . animations . sons . indice . tests', NUM)
    return cv

def slide_game():
    cv = new_canvas()
    y = begin_slide(cv, 'Le jeu en 30 secondes')
    y = render_blocks(cv, y, [
        ('li', 'Decouvrir toutes les cases sans mine d une grille'),
        ('li', 'Un chiffre = nombre de mines dans les 8 cases voisines'),
        ('li', 'Clic gauche : decouvrir  .  Clic droit : drapeau'),
        ('li', 'Jamais de perte au premier clic : mines placees apres'),
        ('li', '4 niveaux : Petit 7x7 (5 mines), Facile 9x9, Moyen 16x16, Geant 30x16'),
        ('li', 'Meilleurs temps sauvegardes par niveau'),
        ('space', 20),
        ('card', 'Special enfants',
         'Grandes cases (44 px) sur les petits niveaux, bouton Indice (touche H) '
         'qui fait briller une case sure, messages encourageants, confettis a la victoire.'),
    ])
    return cv

def slide_structure():
    cv = new_canvas()
    y = begin_slide(cv, 'Structure du projet')
    render_blocks(cv, y, [
        ('code', [
            'demineur-enfants/',
            '|-- CMakeLists.txt        construction : logique + app + tests',
            '|-- src/  board.c  scores.c  font.c  audio.c  render.c  main.c',
            '|-- assets/               images + tables de polices (.tbl)',
            '|-- tools/make_font_tables.py    regenere les tables de largeurs',
            '‘-- tests/test_board.c    tests unitaires de la logique (ctest)',
        ]),
        ('note', ' Idee directrice : la logique ne connait pas l ecran, l ecran ne connait pas les regles.'),
    ])

    return cv
def slide_archi():
    cv = new_canvas()
    y = begin_slide(cv, 'Architecture : trois couches etanches')
    y = render_blocks(cv, y, [
        ('cols3', [
            ('board.c', 'Grille, mines, propagation, drapeaux, indice. 100 % C standard, sans SDL.'),
            ('main.c', 'Souris, clavier, chronometre, records. Traduit les evenements en appels.'),
            ('render + audio', 'Sprites, animations, texte, sons. Lit l etat, ne le modifie jamais.'),
        ]),
        ('card', 'Pourquoi cette separation',
         'La logique se compile et se teste sans ecran ; on peut refaire l interface sans '
         'toucher aux regles ; chaque bogue se situe dans une seule couche.'),
    ])
    return cv

def slide_logic():
    cv = new_canvas()
    y = begin_slide(cv, 'La logique du jeu (board.c)')
    render_blocks(cv, y, [
        ('h3', 'Premier clic toujours sur'),
        ('li', 'Les mines sont placees apres le clic, en evitant tout le carre 3x3.'),
        ('h3', 'Propagation recursive'),
        ('li', 'Une case vide (0 voisine) decouvre ses voisines... qui peuvent etre vides aussi.'),
        ('h3', 'Hasard reproductible'),
        ('li', 'xorshift32 maison : --seed N rejoue exactement la meme partie, partout.'),
        ('h3', 'Grille en 1 dimension'),
        ('li', 'cells[y * largeur + x] : un tableau dynamique indexe comme une grille 2D.'),
    ])

    return cv
def slide_hint():
    cv = new_canvas()
    y = begin_slide(cv, 'L indice : aider sans jouer a la place')
    y = render_blocks(cv, y, [
        ('li', '1. Case sure prouvee : toutes les mines d un chiffre sont drapelees.'),
        ('li', '2. Mine certaine : toutes les cases cachees restantes sont des mines.'),
        ('li', '3. Filet de securite : une case sans mine pres des zones ouvertes.'),
        ('li', 'La case est surlignee par un halo pulsant pendant 6 secondes.'),
        ('space', 10),
        ('card', 'Verifie par simulation',
         '300 parties aleatoires joueues en suivant les indices : 13 245 indices, '
         'zero erreur. Une case « sure » n a jamais ete une mine.'),
    ])
    return cv

def slide_render():
    cv = new_canvas()
    y = begin_slide(cv, 'L affichage (render.c)')
    y = render_blocks(cv, y, [
        ('li', 'Un seul atlas d images (atlas.png) : tuiles, mines, drapeaux, smileys.'),
        ('li', 'Decoupe en 9 morceaux : les panneaux s etirent sans deformer leurs coins.'),
        ('li', 'Mise en page calculee : cases de 44 px (petits niveaux) ou 32 px.'),
        ('h3', 'Animations'),
        ('li', 'Apparition des cases, drapeau qui se plante, secousse a la defaite,'),
        ('li', 'confettis a la victoire (150 particules de geometrie SDL).'),
    ])
    return cv

def slide_audio():
    cv = new_canvas()
    y = begin_slide(cv, 'Le son : tout est synthetise')
    y = render_blocks(cv, y, [
        ('li', 'Aucun fichier .wav, aucune bibliotheque de plus : notes de sinus generees a la volee.'),
        ('code', [
            'decouverte   660 -> 880 Hz, 70 ms      drapeau   520 -> 980 Hz',
            'victoire     do mi sol do (arpege)     defaite   420 -> 160 Hz',
        ]),
        ('li', 'Flux SDL3 : conversion automatique vers la carte son.'),
        ('card', 'Degradation gracieuse',
         'Pas de carte son ? Le jeu continue sans audio : le son est un plus, jamais un blocage.'),
    ])
    return cv

def slide_fonts():
    cv = new_canvas()
    y = begin_slide(cv, 'Polices bitmap et tables .tbl')
    y = render_blocks(cv, y, [
        ('li', 'Deux grilles de 224 glyphes Latin-1 : chiffres (Roboto Bold) et interface (Fredoka One).'),
        ('code', [
            '38 46 16 32 224 34 2 30',
            '12 9 12 21 20 25 23 7 ...',
        ]),
        ('li', 'Case 38x46, 16 colonnes, codes 32 a 255, ligne de base 34, em 30.'),
        ('card', 'Anecdote de debogage',
         'Ces tables manquaient dans la premiere version : le jeu refusait de demarrer. '
         'Elles ont ete reconstruites en analysant les PNG pixel par pixel.'),
    ])
    return cv

def slide_tests():
    cv = new_canvas()
    y = begin_slide(cv, 'Verifier avant de jouer')
    y = render_blocks(cv, y, [
        ('h3', 'Tests unitaires (tests/test_board.c)'),
        ('li', 'Premier clic sur (50 graines), propagation, drapeaux, chord, indice, victoire.'),
        ('h3', 'Simulation a grande echelle'),
        ('li', '300 parties aleatoires sous AddressSanitizer + UBSan : aucune erreur.'),
        ('card', 'Pourquoi c est possible',
         'board.c ne depend pas de SDL : les tests tournent partout, sans ecran, en quelques millisecondes.'),
    ])
    return cv

def slide_build():
    cv = new_canvas()
    y = begin_slide(cv, 'Compiler et jouer')
    y = render_blocks(cv, y, [
        ('code', [
            'cmake -B build . -DSDL3_DIR=C:/dev/SDL3/cmake',
            'cmake --build build --config Release',
            '.\\build\\Release\\Demineur.exe',
        ]),
        ('li', 'Seule dependance : SDL3 (chargement PNG integre).'),
        ('li', 'Raccourcis : H indice . R nouvelle partie . 1-4 niveaux . F drapeau.'),
        ('li', 'Options : --level, --seed N, --play "r4:4 f0:0" pour rejouer des coups.'),
    ])
    return cv

def slide_lessons():
    cv = new_canvas()
    y = begin_slide(cv, 'Les notions de C mises en pratique')
    render_blocks(cv, y, [
        ('li', 'Allocation dynamique et gestion d echec : board_create, renderer_create'),
        ('li', 'Structures, enumerations, tableau 1D indexe en 2D : Cell, Board'),
        ('li', 'Recursivite : flood(), la propagation des cases vides'),
        ('li', 'Pointeurs et const : const Cell *board_cell(const Board *, ...)'),
        ('li', 'Fichiers binaires et texte, validation : scores_load, font_load'),
        ('li', 'Generateur pseudo-aleatoire reproductible : rng_next (xorshift32)'),
        ('li', 'Decodage UTF-8 : next_codepoint dans font.c'),
        ('li', 'Signal numerique elementaire : audio.c (sinus, enveloppes)'),
    ])

    return cv
def slide_end():
    cv = new_canvas()
    y = begin_slide(cv, 'Bilan et suites possibles')
    y = render_blocks(cv, y, [
        ('h3', 'Ce qui est acquis'),
        ('li', 'Jeu complet, fluide, pense pour les enfants (niveau facile, indice, sons).'),
        ('li', 'Code teste : unitaires + simulation + sanitizers. Architecture claire.'),
        ('h3', 'Pistes d evolution'),
        ('li', 'Mode deux joueurs, sauvegarde de partie, version navigateur (WebAssembly).'),
        ('space', 30),
        ('note', 'Merci ! Le code est sur GitHub : djetatoroumsylvaire-del/demineur-enfants'),
    ])
    return cv

# ---------------------------------------------------------------- GIF encoder
def median_cut(counts, max_colors):
    """Decoupage median pondere : counts = {(r,g,b): nb_occurrences}."""
    items = sorted(counts.items())
    boxes = [items]
    while len(boxes) < max_colors:
        boxes.sort(key=lambda b: sum(c for _, c in b), reverse=True)
        chosen = None
        for i, b in enumerate(boxes):
            if len(b) > 1:
                chosen = i
                break
        if chosen is None:
            break
        b = boxes.pop(chosen)
        ranges = [(max(p[0][c] for p in b) - min(p[0][c] for p in b), c) for c in range(3)]
        ranges.sort(reverse=True)
        ch = ranges[0][1]
        b.sort(key=lambda p: p[0][ch])
        total = sum(c for _, c in b)
        acc, mid = 0, 1
        for i, (_, c) in enumerate(b):
            acc += c
            if acc >= total / 2:
                mid = max(1, min(len(b) - 1, i + 1))
                break
        boxes.append(b[:mid])
        boxes.append(b[mid:])
    palette = []
    for b in boxes:
        if not b:
            continue
        tw = sum(c for _, c in b)
        palette.append(tuple(round(sum(p[0][k] * p[1] for p in b) / tw) for k in range(3)))
    return palette

def build_frames():
    frames = [slide_title(), slide_game(), slide_structure(), slide_archi(),
              slide_logic(), slide_hint(), slide_render(), slide_audio(),
              slide_fonts(), slide_tests(), slide_build(), slide_lessons(),
              slide_end()]
    total = len(frames)
    for i, cv in enumerate(frames):
        footer(cv, i, total)
    down = []
    for cv in frames:
        small = bytearray(W * H * 3)
        for y in range(H):
            r0 = (2 * y) * W * S * 3
            r1 = (2 * y + 1) * W * S * 3
            o = y * W * 3
            for x in range(W):
                a = r0 + x * 6
                b = r0 + x * 6 + 3
                c = r1 + x * 6
                d = r1 + x * 6 + 3
                small[o] = (cv[a] + cv[b] + cv[c] + cv[d]) // 4
                small[o + 1] = (cv[a + 1] + cv[b + 1] + cv[c + 1] + cv[d + 1]) // 4
                small[o + 2] = (cv[a + 2] + cv[b + 2] + cv[c + 2] + cv[d + 2]) // 4
                o += 3
        down.append(small)
    return down

def to_gif(frames, path):
    from collections import Counter
    cnt = Counter()
    for f in frames:
        for i in range(0, len(f), 9):
            cnt[(f[i], f[i + 1], f[i + 2])] += 1
    pal = median_cut(cnt, 255)
    if len(pal) < 2:
        pal.append((0, 0, 0))
    lookup = {}
    indexed = []
    for f in frames:
        row = bytearray(W * H)
        for i in range(W * H):
            o = i * 3
            key = (f[o], f[o + 1], f[o + 2])
            idx = lookup.get(key)
            if idx is None:
                r, g, b = key
                best, bd = 0, 1 << 30
                for k, p in enumerate(pal):
                    d = (p[0] - r) ** 2 + (p[1] - g) ** 2 + (p[2] - b) ** 2
                    if d < bd:
                        best, bd = k, d
                lookup[key] = idx = best
            row[i] = idx
        indexed.append(bytes(row))
    # palette exacte au multiple de 2
    size = 1
    while size < len(pal):
        size <<= 1
    gpal = pal + [(0, 0, 0)] * (size - len(pal))

    out = bytearray(b'GIF89a')
    out += struct.pack('<HH', W, H)
    out.append(0xF0 | (size.bit_length() - 2))
    out.append(0)
    out.append(0)
    for p in gpal:
        out += bytes(p)
    out += b'!\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00'
    delay = SECONDS_PER_SLIDE * 100
    for row in indexed:
        out += b'!\xF9\x04\x04' + struct.pack('<H', delay) + b'\x00\x00'
        out += b'\x2C' + struct.pack('<HHHH', 0, 0, W, H) + b'\x00'
        out.append(8)
        data = lzw(row)
        for i in range(0, len(data), 255):
            chunk = data[i:i + 255]
            out.append(len(chunk))
            out += chunk
        out.append(0)
    out += b'\x3B'
    open(path, 'wb').write(bytes(out))
    print('%s : %d diapositives, %.1f Mo' % (path, len(frames), len(out) / 1e6))

def lzw(data):
    clear, end = 256, 257
    dict_ = {(i,): i for i in range(256)}
    next_code = 258
    code_size = 9
    out = bytearray()
    bitbuf = bitcnt = 0

    def emit(code):
        nonlocal bitbuf, bitcnt
        bitbuf |= code << bitcnt
        bitcnt += code_size
        while bitcnt >= 8:
            out.append(bitbuf & 255)
            bitbuf >>= 8
            bitcnt -= 8

    emit(clear)
    cur = ()
    for px in data:
        nxt = cur + (px,)
        if nxt in dict_:
            cur = nxt
        else:
            emit(dict_[cur])
            if next_code <= 4095:
                dict_[nxt] = next_code
                next_code += 1
                if next_code > (1 << code_size) and code_size < 12:
                    code_size += 1
            else:
                emit(clear)
                dict_ = {(i,): i for i in range(256)}
                next_code = 258
                code_size = 9
            cur = (px,)
    if cur:
        emit(dict_[cur])
    emit(end)
    if bitcnt:
        out.append(bitbuf & 255)
    return bytes(out)

def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    frames = build_frames()
    to_gif(frames, OUT)

if __name__ == '__main__':
    main()
