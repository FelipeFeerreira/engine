#!/usr/bin/env python3
"""Gera as cenas do M5 parte 1:

  assets/models/hierarquia.gltf    pai girado 30° em Y e escalado 2x, mesh no filho em (1,0,0)
  assets/models/texturizado.gltf   cubo com TEXCOORD_0 e baseColorTexture
  assets/models/textura-2x2.png    4 cores distintas (canto a canto)

A posição final do mesh do hierarquia.gltf é calculada à mão no teste:
R_y(30°) * (1,0,0) * 2 = (1.732, 0, -1.0).
Reprodutível: `python3 tools/gen_gltf_m5.py`.
"""
import base64
import json
import math
import struct

from PIL import Image

FACES = [
    ((0, 0, 1), [(-.5, -.5, .5), (.5, -.5, .5), (.5, .5, .5), (-.5, .5, .5)]),
    ((0, 0, -1), [(.5, -.5, -.5), (-.5, -.5, -.5), (-.5, .5, -.5), (.5, .5, -.5)]),
    ((1, 0, 0), [(.5, -.5, .5), (.5, -.5, -.5), (.5, .5, -.5), (.5, .5, .5)]),
    ((-1, 0, 0), [(-.5, -.5, -.5), (-.5, -.5, .5), (-.5, .5, .5), (-.5, .5, -.5)]),
    ((0, 1, 0), [(-.5, .5, .5), (.5, .5, .5), (.5, .5, -.5), (-.5, .5, -.5)]),
    ((0, -1, 0), [(-.5, -.5, -.5), (.5, -.5, -.5), (.5, -.5, .5), (-.5, -.5, .5)]),
]
QUADS = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]  # uv de cada canto, por face


def cubo(com_uv):
    pos, nor, uv, idx = [], [], [], []
    for normal, corners in FACES:
        base = len(pos) // 3
        for i, c in enumerate(corners):
            pos.extend(c)
            nor.extend(normal)
            uv.extend(QUADS[i])
        idx.extend([base, base + 1, base + 2, base + 2, base + 3, base])
    dados = struct.pack("<%df" % len(pos), *pos)
    off_nor = len(dados)
    dados += struct.pack("<%df" % len(nor), *nor)
    off_uv = len(dados)
    if com_uv:
        dados += struct.pack("<%df" % len(uv), *uv)
    off_idx = len(dados)
    dados += struct.pack("<%dH" % len(idx), *idx)
    n_pos, n_idx = len(pos) // 3, len(idx)
    views = [
        {"buffer": 0, "byteOffset": 0, "byteLength": n_pos * 12, "target": 34962},
        {"buffer": 0, "byteOffset": off_nor, "byteLength": n_pos * 12, "target": 34962},
    ]
    acessores = [
        {"bufferView": 0, "componentType": 5126, "count": n_pos, "type": "VEC3",
         "min": [-0.5, -0.5, -0.5], "max": [0.5, 0.5, 0.5]},
        {"bufferView": 1, "componentType": 5126, "count": n_pos, "type": "VEC3"},
    ]
    if com_uv:
        views.append({"buffer": 0, "byteOffset": off_uv, "byteLength": n_pos * 8,
                      "target": 34962})
        acessores.append({"bufferView": 2, "componentType": 5126, "count": n_pos,
                          "type": "VEC2"})
    views.append({"buffer": 0, "byteOffset": off_idx, "byteLength": n_idx * 2,
                  "target": 34963})
    idx_view = len(views) - 1
    acessores.append({"bufferView": idx_view, "componentType": 5123, "count": n_idx,
                      "type": "SCALAR"})
    attrs = {"POSITION": 0, "NORMAL": 1}
    if com_uv:
        attrs["TEXCOORD_0"] = 2
    return dados, views, acessores, attrs, len(views) - 1 if False else idx_view, len(acessores) - 1


def uri(dados):
    return "data:application/octet-stream;base64," + base64.b64encode(dados).decode("ascii")


def hierarquia():
    dados, views, acessores, attrs, _, idx_acc = cubo(False)
    ang = math.radians(30.0) * 0.5
    quat = [0.0, math.sin(ang), 0.0, math.cos(ang)]  # 30 graus em torno de Y
    return {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_m5.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [
            {"name": "pai", "translation": [0.0, 0.0, 0.0], "rotation": quat,
             "scale": [2.0, 2.0, 2.0], "children": [1]},
            {"name": "filho", "translation": [1.0, 0.0, 0.0], "mesh": 0},
        ],
        "meshes": [{"name": "cubo", "primitives": [
            {"attributes": attrs, "indices": idx_acc, "mode": 4}]}],
        "buffers": [{"byteLength": len(dados), "uri": uri(dados)}],
        "bufferViews": views,
        "accessors": acessores,
    }


def texturizado():
    dados, views, acessores, attrs, _, idx_acc = cubo(True)
    return {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_m5.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "cubo_texturizado", "mesh": 0, "scale": [3.0, 3.0, 3.0]}],
        "meshes": [{"name": "cubo", "primitives": [
            {"attributes": attrs, "indices": idx_acc, "mode": 4, "material": 0}]}],
        "materials": [{"name": "xadrez",
                       "pbrMetallicRoughness": {"baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                                                "baseColorTexture": {"index": 0}}}],
        "textures": [{"sampler": 0, "source": 0}],
        "images": [{"uri": "textura-2x2.png", "mimeType": "image/png"}],
        "samplers": [{"magFilter": 9728, "minFilter": 9728, "wrapS": 33071, "wrapT": 33071}],
        "buffers": [{"byteLength": len(dados), "uri": uri(dados)}],
        "bufferViews": views,
        "accessors": acessores,
    }


def textura():
    # 2x2 com quatro cores bem separadas (canto superior esquerdo = vermelho etc.)
    img = Image.new("RGBA", (2, 2))
    img.putpixel((0, 0), (230, 30, 30, 255))    # cima-esquerda: vermelho
    img.putpixel((1, 0), (30, 200, 60, 255))    # cima-direita: verde
    img.putpixel((0, 1), (40, 80, 230, 255))    # baixo-esquerda: azul
    img.putpixel((1, 1), (240, 220, 40, 255))   # baixo-direita: amarelo
    img.save("assets/models/textura-2x2.png", "PNG")


def main():
    with open("assets/models/hierarquia.gltf", "w", encoding="utf-8") as f:
        json.dump(hierarquia(), f, indent=2)
        f.write("\n")
    with open("assets/models/texturizado.gltf", "w", encoding="utf-8") as f:
        json.dump(texturizado(), f, indent=2)
        f.write("\n")
    textura()
    print("hierarquia.gltf (pai 30 deg Y, escala 2), texturizado.gltf (UV + PNG), textura-2x2.png")


if __name__ == "__main__":
    main()
