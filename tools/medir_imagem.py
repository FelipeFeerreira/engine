#!/usr/bin/env python3
"""Mede as imagens do portfólio: luminância média, desvio, saturação média (HSV S),
clipping (canal >= 250) e máximo por canal.

    python3 tools/medir_imagem.py docs/img/demo-tonemap.png docs/img/pbr.png
"""
import colorsys
import statistics
import sys

from PIL import Image


def medir(caminho):
    im = Image.open(caminho).convert("RGB")
    px = list(im.getdata())
    n = len(px)
    lum = [0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2] for p in px]
    sat = []
    for p in px:
        r, g, b = p[0] / 255.0, p[1] / 255.0, p[2] / 255.0
        mx, mn = max(r, g, b), min(r, g, b)
        sat.append(0.0 if mx <= 0 else (mx - mn) / mx * 100.0)
    clip = sum(1 for p in px if max(p) >= 250) / n * 100.0
    # clipe da CENA: ignora a faixa do HUD (canto superior esquerdo), onde branco é proposital
    w, h = im.size
    cena = [px[y * w + x] for y in range(h) for x in range(w)
            if not (x < int(w * 0.5) and y < int(h * 0.25))]
    clip_cena = sum(1 for p in cena if max(p) >= 250) / max(1, len(cena)) * 100.0
    estouro = sum(1 for p in px if p[0] >= 255 and p[1] >= 255 and p[2] >= 255) / n * 100.0
    return {
        "arquivo": caminho,
        "tamanho": im.size,
        "lum_media": statistics.mean(lum),
        "lum_desvio": statistics.pstdev(lum),
        "sat_media": statistics.mean(sat),
        "clip250": clip,
        "clip_cena": clip_cena,
        "branco_puro": estouro,
        "max_canal": (max(p[0] for p in px), max(p[1] for p in px), max(p[2] for p in px)),
    }


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    for caminho in sys.argv[1:]:
        m = medir(caminho)
        print(f"{m['arquivo']} {m['tamanho'][0]}x{m['tamanho'][1]}: "
              f"lum media {m['lum_media']:.1f} | desvio {m['lum_desvio']:.1f} | "
              f"saturacao {m['sat_media']:.1f} | clip>=250 {m['clip250']:.2f}% | "
              f"branco puro {m['branco_puro']:.2f}% | max por canal {m['max_canal']} | "
              f"saturacao (escala OpenCV 0-255) {m['sat_media'] * 2.55:.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
