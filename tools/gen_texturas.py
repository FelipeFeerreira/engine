#!/usr/bin/env python3
"""Gera as texturas da cena de vitrine (nada baixado):

  assets/textures/piso.png        256x256, ladrilho com junta e variação (tiling)
  assets/textures/piso-normal.png 256x256, normal map da junta (dá relevo ao chão)
  assets/textures/metal.png       128x128, chapa com rebites (cor)
  assets/textures/rugoso.png     128x128, concreto manchado (cor)
"""
import math
import random
import struct
import zlib

from PIL import Image, ImageDraw


def salvar_png(img, caminho):
    img.save(caminho, "PNG", optimize=True)


def piso():
    # 256x256 com 4x4 ladrilhos de 64: junta escura e variação por ladrilho.
    img = Image.new("RGB", (256, 256), (0, 0, 0))
    d = ImageDraw.Draw(img)
    random.seed(7)
    for ty in range(4):
        for tx in range(4):
            x0, y0 = tx * 64, ty * 64
            base = 150 + random.randint(-22, 22)
            d.rectangle([x0, y0, x0 + 63, y0 + 63], fill=(base, int(base * 0.86), int(base * 0.62)))
            # granulado leve para não ficar chapado
            for _ in range(60):
                px = x0 + random.randint(2, 60)
                py = y0 + random.randint(2, 60)
                k = base + random.randint(-18, 18)
                d.point((px, py), fill=(max(0, k), max(0, int(k * 0.86)), max(0, int(k * 0.62))))
            d.rectangle([x0, y0, x0 + 63, y0 + 63], outline=(70, 62, 55))
            d.line([x0 + 3, y0 + 63, x0 + 63, y0 + 63], fill=(210, 200, 185), width=1)
    salvar_png(img, "assets/textures/piso.png")


def piso_normal():
    # Normal do ladrilho: quase plano, com a junta "afundada" nas bordas de cada tile.
    img = Image.new("RGB", (256, 256), (128, 128, 255))
    d = ImageDraw.Draw(img)
    for ty in range(4):
        for tx in range(4):
            x0, y0 = tx * 64, ty * 64
            # borda de cima inclina para +y, a de baixo para -y, laterais para +-x
            d.line([x0, y0, x0 + 63, y0], fill=(128, 190, 235))
            d.line([x0, y0 + 63, x0 + 63, y0 + 63], fill=(128, 66, 235))
            d.line([x0, y0, x0, y0 + 63], fill=(66, 128, 235))
            d.line([x0 + 63, y0, x0 + 63, y0 + 63], fill=(190, 128, 235))
    salvar_png(img, "assets/textures/piso-normal.png")


def metal():
    img = Image.new("RGB", (128, 128), (150, 155, 165))
    d = ImageDraw.Draw(img)
    for y in range(0, 128, 8):  # escovado
        d.line([0, y, 127, y], fill=(140, 146, 158))
    for cy in (24, 104):
        for cx in (24, 104):
            d.ellipse([cx - 5, cy - 5, cx + 5, cy + 5], fill=(200, 205, 215),
                      outline=(90, 95, 105))
    salvar_png(img, "assets/textures/metal.png")


def rugoso():
    img = Image.new("RGB", (128, 128), (120, 116, 108))
    random.seed(11)
    for _ in range(2500):
        x, y = random.randint(0, 127), random.randint(0, 127)
        k = random.randint(-22, 22)
        img.putpixel((x, y), (max(0, min(255, 120 + k)), max(0, min(255, 116 + k)),
                              max(0, min(255, 108 + k))))
    salvar_png(img, "assets/textures/rugoso.png")


def main():
    piso()
    piso_normal()
    metal()
    rugoso()
    for nome in ("piso", "piso-normal", "metal", "rugoso"):
        print(f"assets/textures/{nome}.png ok")


if __name__ == "__main__":
    main()
