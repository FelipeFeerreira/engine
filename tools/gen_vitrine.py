#!/usr/bin/env python3
"""Gera assets/models/vitrine.gltf: a cena de vitrine do portfólio.

Chão texturizado com tiling (UV 0..8), 8 props com materiais distintos (metal, rugoso,
emissivo, normal map, colorido) e alguns empilhados/inclinados. Texturas em
assets/textures (geradas por tools/gen_texturas.py, embutidas aqui como data URI).
"""
import base64
import json
import struct

SAIDA = "assets/models/vitrine.gltf"
TEXTURAS = {
    "piso": "assets/textures/piso.png",
    "piso-normal": "assets/textures/piso-normal.png",
    "metal": "assets/textures/metal.png",
    "rugoso": "assets/textures/rugoso.png",
}

# (nome, tamanho (hx,hy,hz), pos, rot_z_graus, material)
PROPS = [
    ("caixa_metal", (0.9, 0.9, 0.9), (-2.2, 0.45, -1.0), 0.0, 1),
    ("caixa_metal_empilhada", (0.7, 0.7, 0.7), (-2.2, 1.25, -1.0), 18.0, 1),
    ("bloco_rugoso", (1.4, 0.6, 1.0), (1.8, 0.30, -1.8), 0.0, 2),
    ("pilar_emissivo", (0.3, 1.6, 0.3), (0.2, 0.80, -2.6), 0.0, 3),
    ("caixa_normal", (1.1, 1.1, 1.1), (2.6, 0.55, 1.2), 0.0, 4),
    ("caixa_colorida", (0.8, 0.8, 0.8), (-2.9, 0.40, 1.6), 12.0, 5),
    ("laje_inclinada", (1.6, 0.12, 1.0), (0.9, 0.55, 2.4), 22.0, 2),
    ("caixa_metal_pequena", (0.5, 0.5, 0.5), (2.6, 1.30, 1.2), 35.0, 1),
]


def cubo(hx, hy, hz):
    faces = [
        ((0, 0, 1), [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)]),
        ((1, 0, 0), [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)]),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)]),
        ((0, 1, 0), [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
    ]
    uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
    pos, nor, uvs, idx = [], [], [], []
    for n, corners in faces:
        base = len(pos) // 3
        for i, c in enumerate(corners):
            pos.extend(c); nor.extend(n); uvs.extend(uv[i])
        idx.extend([base, base + 1, base + 2, base + 2, base + 3, base])
    return pos, nor, uvs, idx


def chao(repeticoes=8.0):
    h = 6.0
    pos = [(-h, 0.0, -h), (h, 0.0, -h), (h, 0.0, h), (-h, 0.0, h)]
    nor = [(0.0, 1.0, 0.0)] * 4
    uvs = [0.0, repeticoes, repeticoes, repeticoes, repeticoes, 0.0, 0.0, 0.0]
    idx = [0, 3, 2, 2, 1, 0]
    return [c for p in pos for c in p], [c for n in nor for c in n], uvs, idx


def main():
    dados = b""
    views, acc = [], []

    def adicionar(pos, nor, uvs, idx, com_uv=True):
        nonlocal dados
        off_pos = len(dados)
        dados += struct.pack("<%df" % len(pos), *pos)
        off_nor = len(dados)
        dados += struct.pack("<%df" % len(nor), *nor)
        off_uv = len(dados)
        dados += struct.pack("<%df" % len(uvs), *uvs)
        off_idx = len(dados)
        dados += struct.pack("<%dH" % len(idx), *idx)
        vi = len(views)
        views.extend([
            {"buffer": 0, "byteOffset": off_pos, "byteLength": len(pos) * 4},
            {"buffer": 0, "byteOffset": off_nor, "byteLength": len(nor) * 4},
            {"buffer": 0, "byteOffset": off_uv, "byteLength": len(uvs) * 4},
            {"buffer": 0, "byteOffset": off_idx, "byteLength": len(idx) * 2},
        ])
        ai = len(acc)
        acc.extend([
            {"bufferView": vi, "componentType": 5126, "count": len(pos) // 3, "type": "VEC3"},
            {"bufferView": vi + 1, "componentType": 5126, "count": len(nor) // 3, "type": "VEC3"},
            {"bufferView": vi + 2, "componentType": 5126, "count": len(uvs) // 2, "type": "VEC2"},
            {"bufferView": vi + 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
        ])
        return ai, ai + 1, ai + 2, ai + 3

    imagens = []
    for nome, caminho in TEXTURAS.items():
        with open(caminho, "rb") as f:
            imagens.append({"uri": "data:image/png;base64,"
                                   + base64.b64encode(f.read()).decode("ascii")})
    indice_textura = {nome: i for i, nome in enumerate(TEXTURAS)}

    materiais = [
        {"name": "chao_ladrilho", "pbrMetallicRoughness": {
            "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.0,
            "roughnessFactor": 0.75, "baseColorTexture": {"index": indice_textura["piso"]}},
         "normalTexture": {"index": indice_textura["piso-normal"], "scale": 1.0}},
        {"name": "metal_escovado", "pbrMetallicRoughness": {
            "baseColorFactor": [0.85, 0.90, 1.0, 1.0], "metallicFactor": 1.0,
            "roughnessFactor": 0.18,
            "baseColorTexture": {"index": indice_textura["metal"]}}},
        {"name": "concreto", "pbrMetallicRoughness": {
            "baseColorFactor": [0.88, 0.66, 0.34, 1.0], "metallicFactor": 0.0,
            "roughnessFactor": 0.92,
            "baseColorTexture": {"index": indice_textura["rugoso"]}}},
        {"name": "emissivo_laranja", "pbrMetallicRoughness": {
            "baseColorFactor": [0.2, 0.12, 0.05, 1.0], "metallicFactor": 0.0,
            "roughnessFactor": 0.5}, "emissiveFactor": [6.0, 2.6, 0.6]},
        {"name": "bloco_relevo", "pbrMetallicRoughness": {
            "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.1,
            "roughnessFactor": 0.55, "baseColorTexture": {"index": indice_textura["rugoso"]}},
         "normalTexture": {"index": indice_textura["piso-normal"], "scale": 2.0}},
        {"name": "metal_azul", "pbrMetallicRoughness": {
            "baseColorFactor": [0.12, 0.28, 0.95, 1.0], "metallicFactor": 1.0,
            "roughnessFactor": 0.35}},
    ]

    meshes, nodes = [], []
    # chão
    ai, ni, ui, ii = adicionar(*chao())
    meshes.append({"name": "chao", "primitives": [{
        "attributes": {"POSITION": ai, "NORMAL": ni, "TEXCOORD_0": ui}, "indices": ii,
        "mode": 4, "material": 0}]})
    nodes.append({"name": "chao", "mesh": 0})

    for nome, tam, pos, rot_z, mat in PROPS:
        ai, ni, ui, ii = adicionar(*cubo(*[t / 2.0 for t in tam]))
        meshes.append({"name": nome, "primitives": [{
            "attributes": {"POSITION": ai, "NORMAL": ni, "TEXCOORD_0": ui}, "indices": ii,
            "mode": 4, "material": mat}]})
        import math
        a = math.radians(rot_z) * 0.5
        no = {"name": nome, "mesh": len(meshes) - 1, "translation": list(pos)}
        if rot_z:
            no["rotation"] = [0.0, 0.0, math.sin(a), math.cos(a)]
        nodes.append(no)

    doc = {
        "asset": {"version": "2.0", "generator": "tools/gen_vitrine.py"},
        "scene": 0,
        "scenes": [{"nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materiais,
        "textures": [{"source": i} for i in range(len(imagens))],
        "images": imagens,
        "buffers": [{"byteLength": len(dados),
                     "uri": "data:application/octet-stream;base64,"
                            + base64.b64encode(dados).decode("ascii")}],
        "bufferViews": views,
        "accessors": acc,
    }
    with open(SAIDA, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=1)
        f.write("\n")
    print(f"{SAIDA}: {len(meshes)} meshes ({len(PROPS)} props + chao), "
          f"{len(materiais)} materiais, buffer {len(dados)} B")


if __name__ == "__main__":
    main()
