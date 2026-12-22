#!/usr/bin/env python3
"""Génère src/sprites.h (RGB565, noir = transparent) depuis les planches
de personnage validées par Juju (monstre rose kawaii).

Usage :
    python3 tools/make_sprites.py <planche-evolutions.webp> <planche-expressions.webp>

Les planches sources (générées depuis l'image de référence de Juju) ne sont
pas versionnées : seul le header généré l'est. Pour régénérer, fournir les
deux planches 1632x1488 sur fond noir :
  - évolutions : bébé blob dans l'œuf, enfant, adulte (de gauche à droite)
  - expressions : heureux, triste (oreilles tombantes), fatigué
"""
import sys
from PIL import Image, ImageDraw

# (nom, planche, boîte de découpe, largeur, hauteur)
SPRITES = [
    ("kSpriteBaby", 0, (8, 669, 514, 1159), 116, 113),
    ("kSpriteChild", 0, (521, 570, 985, 1164), 102, 130),
    ("kSpriteAdult", 0, (988, 333, 1626, 1164), 108, 136),
    ("kSpriteSad", 1, (475, 510, 1082, 1115), 118, 118),
    ("kSpriteTired", 1, (1089, 488, 1630, 1121), 110, 129),
    ("kSpriteChildSmall", 0, (521, 570, 985, 1164), 40, 51),
    ("kSpriteBabySmall", 0, (8, 669, 514, 1159), 48, 47),
]


def make_egg(w=92, h=112):
    """Œuf crème à taches pastel, fissure en zigzag, dessiné en PIL."""
    scale = 4
    im = Image.new("RGB", (w * scale, h * scale), (0, 0, 0))
    d = ImageDraw.Draw(im)
    cx, cy = w * scale / 2, h * scale / 2
    ew, eh = w * scale * 0.42, h * scale * 0.47
    pts = []
    import math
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
    # fissure
    crack = []
    n = 7
    for i in range(n + 1):
        x = cx - ew * 0.95 + 2 * ew * 0.95 * i / n
        crack.append((x, cy - eh * 0.25 + (-1 if i % 2 else 1) * eh * 0.09))
    d.line(crack, fill=(205, 180, 145), width=3 * scale, joint="curve")
    return im.resize((w, h), Image.LANCZOS)


def to_rgb565(im):
    out = []
    for r, g, b in im.getdata():
        if r + g + b < 36:  # fond noir = transparent
            out.append(0)
        else:
            v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            out.append(v if v else 0x0841)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sheets = [Image.open(p).convert("RGB") for p in sys.argv[1:]]
    chunks = ["// Généré par tools/make_sprites.py - ne pas éditer à la main.",
              "// Sprites RGB565 du monstre rose Pico, noir (0x0000) = transparent.",
              "#pragma once", "#include <cstdint>", ""]
    items = [(name, sheets[sheet].crop(box).resize((w, h), Image.LANCZOS), w, h)
             for name, sheet, box, w, h in SPRITES]
    items.append(("kSpriteEgg", make_egg(), 92, 112))
    for name, im, w, h in items:
        vals = to_rgb565(im)
        chunks.append(f"constexpr int {name}W = {w};")
        chunks.append(f"constexpr int {name}H = {h};")
        chunks.append(f"static const uint16_t {name}[{w * h}] = {{")
        for i in range(0, len(vals), 16):
            chunks.append("    " + ",".join(f"0x{v:04X}" for v in vals[i:i + 16]) + ",")
        chunks.append("};")
        chunks.append("")
    with open("src/sprites.h", "w") as f:
        f.write("\n".join(chunks))
    print("src/sprites.h écrit")


if __name__ == "__main__":
    main()
