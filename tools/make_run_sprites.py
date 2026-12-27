#!/usr/bin/env python3
"""Génère src/run_sprites.h : sprites de PROFIL (tournés vers la droite)
pour la course aux cactus, 2 poses de course par stade (bébé, enfant,
adulte) pour les 10 créatures. Le stade naissance (dans l'œuf) réutilise
le sprite de face de sprites.h, sans animation de jambes.

Usage :
    python3 tools/make_run_sprites.py <planche-renard-lapin-chat.webp> \
        <planche-ours-panda-cochon.webp> <planche-souris-pingouin-chien.webp> \
        <planche-rose-profil.webp>

Planches animaux : grille 3 lignes (espèces) x 6 colonnes (bébé A/B,
enfant A/B, adulte A/B) sur fond noir. La planche souris/pingouin/chien
n'a que 5 colonnes : bébé A/B, enfant A/B, adulte A, et la pose adulte B
réutilise l'enfant B (même dessin, jambes opposées).
Planche rose : 2 lignes (enfant, adulte) x 4 colonnes (course A, course B,
saut, baissé). Le stade 3 réutilise l'adulte.

Les indices utilisent la palette EXISTANTE de src/sprites.h (couleur la
plus proche) pour ne pas dégrader les sprites de face déjà validés.
"""
import re
import sys

from PIL import Image

# Boîtes (largeur, hauteur) par stade affiché : bébé, enfant, adulte.
# La course affiche ~40-48 px de haut, inutile de stocker plus grand.
STAGE_BOXES = [(62, 44), (68, 48), (74, 52)]


def largest_component_crop(im):
    """Recadre sur la plus grande composante connexe non noire."""
    mask = im.convert("L").point(lambda p: 255 if p > 18 else 0)
    try:
        import numpy as np
        from scipy import ndimage
        arr = np.array(mask) > 0
        lab, n = ndimage.label(arr)
        if n == 0:
            return im
        sizes = ndimage.sum(arr, lab, range(1, n + 1))
        keep = 1 + int(sizes.argmax())
        ys, xs = np.where(lab == keep)
        out = Image.new("RGB", im.size, (0, 0, 0))
        keep_mask = Image.fromarray((lab == keep).astype("uint8") * 255)
        out.paste(im, (0, 0), keep_mask)
        return out.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    except ImportError:
        bbox = mask.getbbox()
        return im.crop(bbox) if bbox else im


def cell(sheet, cols, rows, col, row):
    W, H = sheet.size
    return sheet.crop((int(W * col / cols), int(H * row / rows),
                       int(W * (col + 1) / cols), int(H * (row + 1) / rows)))


def fit(im, box):
    im = im.copy()
    im.thumbnail(box, Image.LANCZOS)
    return im


def collect(sheets):
    """Retourne (run[10][3][2] images ou None si réutilisation, extras rose).

    run[espèce][stade 0=bébé,1=enfant,2=adulte][pose 0/1].
    None = réutiliser l'image déjà émise désignée par reuse[(sp,st,pose)].
    """
    run = [[None] * 3 for _ in range(10)]
    reuse = {}
    # Rose (espèce 0) : ligne 0 = enfant (stade bébé de la course),
    # ligne 1 = adulte (stades enfant et adulte, même dessin).
    rose = sheets[3]
    child = [fit(largest_component_crop(cell(rose, 4, 2, c, 0)), STAGE_BOXES[0])
             for c in range(2)]
    adult = [fit(largest_component_crop(cell(rose, 4, 2, c, 1)), STAGE_BOXES[2])
             for c in range(2)]
    run[0] = [child, adult, adult]
    extras = {
        "kRunRoseJumpChild": fit(largest_component_crop(cell(rose, 4, 2, 2, 0)), STAGE_BOXES[0]),
        "kRunRoseDuckChild": fit(largest_component_crop(cell(rose, 4, 2, 3, 0)), (74, 40)),
        "kRunRoseJumpAdult": fit(largest_component_crop(cell(rose, 4, 2, 2, 1)), STAGE_BOXES[2]),
        "kRunRoseDuckAdult": fit(largest_component_crop(cell(rose, 4, 2, 3, 1)), (80, 42)),
    }
    # Animaux espèces 1..9, 3 planches de 3 lignes.
    for sheet_idx in range(3):
        sheet = sheets[sheet_idx]
        cols = 5 if sheet_idx == 2 else 6
        for row in range(3):
            sp = 1 + sheet_idx * 3 + row
            stages = []
            for st in range(3):
                poses = []
                for pose in range(2):
                    col = st * 2 + pose
                    if col >= cols:  # adulte B absent : réutilise enfant B
                        poses.append(None)
                        reuse[(sp, st, pose)] = (sp, 1, 1)
                        continue
                    poses.append(fit(largest_component_crop(
                        cell(sheet, cols, 3, col, row)), STAGE_BOXES[st]))
                stages.append(poses)
            run[sp] = stages
    return run, extras, reuse


def load_palette():
    src = open("src/sprites.h").read()
    vals = re.search(r"kPalette\[256\] = \{(.*?)\};", src, re.S).group(1)
    pal565 = [int(x, 16) for x in vals.replace("\n", " ").split(",") if x.strip()]
    assert len(pal565) == 256, len(pal565)
    return [(((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63,
             (c & 31) * 255 // 31) for c in pal565]


def indices(im, palette, cache):
    out = []
    for r, g, b in im.convert("RGB").getdata():
        if r + g + b < 36:
            out.append(0)
            continue
        key = (r >> 3, g >> 3, b >> 3)
        idx = cache.get(key)
        if idx is None:
            idx = min(range(1, 256),
                      key=lambda i: (palette[i][0] - r) ** 2
                      + (palette[i][1] - g) ** 2 + (palette[i][2] - b) ** 2)
            cache[key] = idx
        out.append(idx)
    return out


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    sheets = [Image.open(p).convert("RGB") for p in sys.argv[1:]]
    run, extras, reuse = collect(sheets)
    palette = load_palette()
    cache = {}
    chunks = ["// Généré par tools/make_run_sprites.py - ne pas éditer à la main.",
              "// Sprites de profil pour la course, indices dans la palette de sprites.h.",
              "// kRunSprites[espèce][stade][pose] : stade 0 = naissance (œuf, de face),",
              "// 1 = bébé, 2 = enfant, 3 = adulte ; pose 0/1 = jambes opposées.",
              "#pragma once", ""]
    total = 0
    emitted = {}

    def emit(name, im):
        nonlocal total
        if name in emitted:
            return emitted[name]
        vals = indices(im, palette, cache)
        total += len(vals)
        chunks.append(f"static const uint8_t {name}Data[{len(vals)}] = {{")
        for i in range(0, len(vals), 24):
            chunks.append("    " + ",".join(str(v) for v in vals[i:i + 24]) + ",")
        chunks.append("};")
        emitted[name] = f"{{{im.width}, {im.height}, {name}Data}}"
        return emitted[name]

    defs = {}
    for sp in range(10):
        for st in range(3):
            for pose in range(2):
                im = run[sp][st][pose]
                if im is None:
                    rsp, rst, rpose = reuse[(sp, st, pose)]
                    defs[(sp, st, pose)] = defs[(rsp, rst, rpose)]
                else:
                    defs[(sp, st, pose)] = emit(f"kRun{sp}St{st + 1}P{pose}", im)
    extra_defs = {name: emit(name, im) for name, im in extras.items()}
    chunks.append("")
    chunks.append("static const SpriteDef kRunSprites[kSpeciesCount][4][2] = {")
    for sp in range(10):
        rows = [f"{{kSpeciesSprites[{sp}][0], kSpeciesSprites[{sp}][0]}}"]
        for st in range(3):
            rows.append("{" + defs[(sp, st, 0)] + ", " + defs[(sp, st, 1)] + "}")
        chunks.append("    {" + ", ".join(rows) + "},")
    chunks.append("};")
    for name, d in extra_defs.items():
        chunks.append(f"static const SpriteDef {name} = {d};")
    with open("src/run_sprites.h", "w") as f:
        f.write("\n".join(chunks) + "\n")
    print(f"src/run_sprites.h écrit : {len(emitted)} sprites uniques, "
          f"{total} octets d'indices")


if __name__ == "__main__":
    main()
