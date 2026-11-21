#!/usr/bin/env python3
"""Gera assets/atlas.png — atlas 4x4 de tiles de 32 px (128x128) usado pelo jogo.

Reprodutível: mesma saída em qualquer máquina. Rodar da raiz do repo:
    python3 tools/gen_atlas.py
Só precisa de Pillow. Se o PNG não existir, a engine cai no atlas procedural
(render/atlas.cpp), então o PNG é um asset, não uma dependência de build.
"""
from PIL import Image, ImageDraw

TILE = 32
COLS = ROWS = 4
OUT = "assets/atlas.png"


def tile_white(img, ox, oy):
    ImageDraw.Draw(img).rectangle([ox, oy, ox + TILE - 1, oy + TILE - 1], fill=(255, 255, 255, 255))


def tile_paddle(img, ox, oy):
    d = ImageDraw.Draw(img)
    d.rectangle([ox, oy, ox + TILE - 1, oy + TILE - 1], fill=(0, 0, 0, 0))
    d.rounded_rectangle([ox + 6, oy + 1, ox + TILE - 7, oy + TILE - 2], radius=4,
                        fill=(120, 190, 255, 255), outline=(20, 40, 80, 255))


def tile_ball(img, ox, oy):
    d = ImageDraw.Draw(img)
    d.rectangle([ox, oy, ox + TILE - 1, oy + TILE - 1], fill=(0, 0, 0, 0))
    d.ellipse([ox + 5, oy + 5, ox + TILE - 6, oy + TILE - 6],
              fill=(255, 245, 210, 255), outline=(90, 60, 10, 255))
    d.ellipse([ox + 9, oy + 9, ox + 14, oy + 14], fill=(255, 255, 255, 255))


def tile_colored(img, ox, oy, rgb):
    d = ImageDraw.Draw(img)
    for y in range(TILE):
        for x in range(TILE):
            borda = x in (0, TILE - 1) or y in (0, TILE - 1)
            xadrez = ((x // 8) + (y // 8)) % 2 == 0
            k = 0.45 if borda else (1.0 if xadrez else 0.78)
            d.point((ox + x, oy + y), fill=(int(rgb[0] * k), int(rgb[1] * k), int(rgb[2] * k), 255))


TILES = [
    tile_white,
    tile_paddle,
    tile_ball,
    lambda i, x, y: tile_colored(i, x, y, (80, 200, 120)),
    lambda i, x, y: tile_colored(i, x, y, (240, 200, 70)),
    lambda i, x, y: tile_colored(i, x, y, (200, 100, 220)),
    lambda i, x, y: tile_colored(i, x, y, (90, 220, 220)),
    lambda i, x, y: tile_colored(i, x, y, (240, 140, 60)),
    lambda i, x, y: tile_colored(i, x, y, (250, 120, 170)),
    lambda i, x, y: tile_colored(i, x, y, (120, 240, 170)),
    lambda i, x, y: tile_colored(i, x, y, (120, 170, 250)),
    lambda i, x, y: tile_colored(i, x, y, (250, 230, 130)),
    lambda i, x, y: tile_colored(i, x, y, (180, 130, 240)),
    lambda i, x, y: tile_colored(i, x, y, (130, 240, 240)),
    lambda i, x, y: tile_colored(i, x, y, (250, 180, 130)),
    lambda i, x, y: tile_colored(i, x, y, (210, 210, 220)),
]


def main():
    img = Image.new("RGBA", (TILE * COLS, TILE * ROWS), (0, 0, 0, 0))
    for i, fn in enumerate(TILES):
        ox = (i % COLS) * TILE
        oy = (i // COLS) * TILE
        fn(img, ox, oy)
    img.save(OUT, "PNG", optimize=True)
    print(f"{OUT}: {img.size[0]}x{img.size[1]}, {len(TILES)} tiles de {TILE}px")


if __name__ == "__main__":
    main()
