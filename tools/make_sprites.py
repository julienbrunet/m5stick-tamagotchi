#!/usr/bin/env python3
"""Génère src/sprites.h : sprites indexés 8 bits (palette RGB565 partagée,
index 0 = transparent) pour les 10 créatures de Pico.

Usage :
    python3 tools/make_sprites.py <planche-rose-evolutions.webp> \
        <planche-rose-expressions.webp> <planche-renard-lapin-chat.webp> \
        <planche-ours-panda-cochon.webp> <planche-souris-pingouin-chien.webp>

Les planches sources ne sont pas versionnées : seul le header généré l'est.
- Rose : bébé dans l'œuf, enfant, adulte ; expressions heureux/triste/fatigué.
- Animaux : grilles 3 lignes (espèces) x 4 colonnes (naissance, bébé,
  enfant, adulte) sur fond noir. Chaque case est recadrée sur sa plus
  grande composante connexe pour éviter les bouts des voisins.

La palette est en valeurs RGB565 "normales" (non inversées) ; le firmware
décode les indices vers un tampon RGB565 puis pousse l'image avec
canvas.setSwapBytes(true), ce qui indique à M5GFX que les données sont en
rgb565_t et non en swap565_t (sinon les couleurs sont fausses à l'écran).
"""
import sys
from PIL import Image, ImageDraw

# Boîtes maximales (largeur, hauteur) par stade : naissance, bébé, enfant, adulte
STAGE_BOXES = [(92, 92), (98, 100), (106, 108), (114, 114)]

# Rose : (planche, boîte) par stade. Stade 2 = adulte moyen, stade 3 = adulte
# en grand (même source, boîte plus grande).
ROSE_STAGES = [
    (0, (8, 669, 514, 1159)),      # bébé blob dans l'œuf
    (0, (521, 570, 985, 1164)),    # enfant
    (0, (988, 333, 1626, 1164)),   # adulte
    (0, (988, 333, 1626, 1164)),   # adulte en grand
]
ROSE_EXPRESSIONS = {
    "kSpriteSad": (1, (475, 510, 1082, 1115)),
    "kSpriteTired": (1, (1089, 488, 1630, 1121)),
}
# Lignes des planches animaux, dans l'ordre des espèces 1..9
ANIMAL_SHEETS = [2, 3, 4]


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


def fit(im, box):
    im = im.copy()
    im.thumbnail(box, Image.LANCZOS)
    return im


def make_egg(w=92, h=104):
    """Œuf crème à taches pastel, fissure en zigzag, dessiné en PIL."""
    scale = 4
    im = Image.new("RGB", (w * scale, h * scale), (0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w * scale / 2, h * scale / 2
    ew, eh = w * scale * 0.42, h * scale * 0.47
    import math
    pts = []
    for i in range(121):
        a = math.pi * 2 * i / 120
        taper = 1 - 0.16 * max(0, -math.sin(a))
        pts.append((cx + ew * taper * math.cos(a), cy + eh * math.sin(a)))
    d.polygon(pts, fill=(250, 242, 220))
    for x, y, r, c in [(-0.45, -0.55, 0.13, (170, 230, 210)),
                       (0.35, -0.7, 0.11, (255, 190, 210)),
                       (0.55, -0.1, 0.15, (170, 220, 245)),
                       (-0.6, 0.2, 0.11, (255, 190, 210)),
                       (0.2, 0.55, 0.13, (255, 230, 150)),
                       (-0.25, 0.75, 0.10, (170, 220, 245))]:
        px, py, pr = cx + x * ew, cy + y * eh, r * ew
        d.ellipse([px - pr, py - pr, px + pr, py + pr], fill=c)
    crack = []
    n = 7
    for i in range(n + 1):
        x = cx - ew * 0.95 + 2 * ew * 0.95 * i / n
        crack.append((x, cy - eh * 0.25 + (-1 if i % 2 else 1) * eh * 0.09))
    d.line(crack, fill=(205, 180, 145), width=3 * scale, joint="curve")
    return im.resize((w, h), Image.LANCZOS)


def collect(sheets):
    """Retourne (sprites espèces [10][4], extras dict nom->image)."""
    species = []
    rose = [fit(largest_component_crop(sheets[s].crop(box)), STAGE_BOXES[i])
            for i, (s, box) in enumerate(ROSE_STAGES)]
    species.append(rose)
    for sheet_idx in ANIMAL_SHEETS:
        sheet = sheets[sheet_idx]
        W, H = sheet.size
        for row in range(3):
            stages = []
            for col in range(4):
                # Marge autour de la case : certains adultes débordent de la
                # grille ; la plus grande composante reste la cible.
                cell = sheet.crop((max(0, int(W * col / 4) - 45),
                                   max(0, int(H * row / 3) - 15),
                                   min(W, int(W * (col + 1) / 4) + 45),
                                   min(H, int(H * (row + 1) / 3) + 15)))
                stages.append(fit(largest_component_crop(cell), STAGE_BOXES[col]))
            species.append(stages)
    extras = {name: fit(largest_component_crop(sheets[s].crop(box)), (114, 114))
              for name, (s, box) in ROSE_EXPRESSIONS.items()}
    extras["kSpriteEgg"] = make_egg()
    return species, extras


def quantize_all(images):
    """Palette partagée 255 couleurs (index 0 réservé au transparent)."""
    strip_w = sum(im.width for im in images)
    strip_h = max(im.height for im in images)
    strip = Image.new("RGB", (strip_w, strip_h), (0, 0, 0))
    x = 0
    for im in images:
        strip.paste(im, (x, 0))
        x += im.width
    # Exclure le fond noir de l'apprentissage de palette : on le remplace
    # par du magenta, absent des personnages, puis on l'ignore ensuite.
    px = strip.load()
    for yy in range(strip_h):
        for xx in range(strip_w):
            r, g, b = px[xx, yy]
            if r + g + b < 36:
                px[xx, yy] = (255, 0, 255)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    palette = q.getpalette()[:255 * 3]
    pal_img = Image.new("P", (1, 1))
    pal_img.putpalette(palette + [0] * (768 - len(palette)))
    return palette, pal_img


def indices(im, pal_img):
    """Indices 1..255, 0 = transparent (fond noir)."""
    rgb = im.convert("RGB")
    q = rgb.quantize(palette=pal_img, dither=Image.NONE)
    out = []
    for (r, g, b), idx in zip(rgb.getdata(), q.getdata()):
        out.append(0 if r + g + b < 36 else idx + 1)
    return out


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def main():
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    sheets = [Image.open(p).convert("RGB") for p in sys.argv[1:]]
    species, extras = collect(sheets)
    flat = [im for stages in species for im in stages] + list(extras.values())
    palette, pal_img = quantize_all(flat)

    chunks = ["// Généré par tools/make_sprites.py - ne pas éditer à la main.",
              "// Sprites indexés 8 bits, palette RGB565 partagée, index 0 = transparent.",
              "// 10 espèces x 4 stades (naissance, bébé, enfant, adulte) + expressions rose + œuf.",
              "#pragma once", "#include <cstdint>", "",
              "struct SpriteDef { uint8_t w; uint8_t h; const uint8_t* data; };", ""]
    pal565 = [0] + [rgb565(palette[i * 3], palette[i * 3 + 1], palette[i * 3 + 2])
                    for i in range(255)]
    chunks.append("static const uint16_t kPalette[256] = {")
    for i in range(0, 256, 12):
        chunks.append("    " + ",".join(f"0x{v:04X}" for v in pal565[i:i + 12]) + ",")
    chunks.append("};\n")

    total = 0

    def emit(name, im):
        nonlocal total
        vals = indices(im, pal_img)
        total += len(vals)
        chunks.append(f"static const uint8_t {name}Data[{len(vals)}] = {{")
        for i in range(0, len(vals), 24):
            chunks.append("    " + ",".join(str(v) for v in vals[i:i + 24]) + ",")
        chunks.append("};")
        return f"{{{im.width}, {im.height}, {name}Data}}"

    rows = []
    for sp, stages in enumerate(species):
        defs = [emit(f"kSp{sp}St{st}", im) for st, im in enumerate(stages)]
        rows.append("    {" + ", ".join(defs) + "},")
    extra_defs = {name: emit(name, im) for name, im in extras.items()}
    chunks.append("")
    chunks.append("constexpr int kSpeciesCount = 10;")
    chunks.append("static const SpriteDef kSpeciesSprites[kSpeciesCount][4] = {")
    chunks.extend(rows)
    chunks.append("};")
    for name, d in extra_defs.items():
        chunks.append(f"static const SpriteDef {name} = {d};")
    with open("src/sprites.h", "w") as f:
        f.write("\n".join(chunks) + "\n")
    print(f"src/sprites.h écrit : {len(flat)} sprites, {total} octets d'indices "
          f"+ palette 512 octets")


if __name__ == "__main__":
    main()
