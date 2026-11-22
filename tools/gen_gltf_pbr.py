#!/usr/bin/env python3
"""Gera assets/models/pbr.gltf: cubo com baseColorTexture, metallicRoughnessTexture
(G = roughness, B = metallic), normalTexture e emissiveFactor.

Texturas 4x4 geradas aqui (nada baixado):
  base:  xadrez claro/escuro
  mr:    metade esquerda rough 0,15 / metal 0;  direita rough 0,85 / metal 1
  normal: metade esquerda plana (128,128,255); direita inclinada 45 graus (218,128,218)
"""
import base64
import json
import struct

SAIDA = "assets/models/pbr.gltf"
FACES = [
    ((0, 0, 1), [(-.5, -.5, .5), (.5, -.5, .5), (.5, .5, .5), (-.5, .5, .5)]),
    ((0, 0, -1), [(.5, -.5, -.5), (-.5, -.5, -.5), (-.5, .5, -.5), (.5, .5, -.5)]),
    ((1, 0, 0), [(.5, -.5, .5), (.5, -.5, -.5), (.5, .5, -.5), (.5, .5, .5)]),
    ((-1, 0, 0), [(-.5, -.5, -.5), (-.5, -.5, .5), (-.5, .5, .5), (-.5, .5, -.5)]),
    ((0, 1, 0), [(-.5, .5, .5), (.5, .5, .5), (.5, .5, -.5), (-.5, .5, -.5)]),
    ((0, -1, 0), [(-.5, -.5, -.5), (.5, -.5, -.5), (.5, -.5, .5), (-.5, -.5, .5)]),
]
UV = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]


def cubo():
    pos, nor, uv, idx = [], [], [], []
    for n, corners in FACES:
        base = len(pos) // 3
        for i, c in enumerate(corners):
            pos.extend(c); nor.extend(n); uv.extend(UV[i])
        idx.extend([base, base + 1, base + 2, base + 2, base + 3, base])
    dados = struct.pack("<%df" % len(pos), *pos)
    off_nor = len(dados); dados += struct.pack("<%df" % len(nor), *nor)
    off_uv = len(dados); dados += struct.pack("<%df" % len(uv), *uv)
    off_idx = len(dados); dados += struct.pack("<%dH" % len(idx), *idx)
    views = [
        {"buffer": 0, "byteOffset": 0, "byteLength": len(pos) * 4},
        {"buffer": 0, "byteOffset": off_nor, "byteLength": len(nor) * 4},
        {"buffer": 0, "byteOffset": off_uv, "byteLength": len(uv) * 4},
        {"buffer": 0, "byteOffset": off_idx, "byteLength": len(idx) * 2},
    ]
    acc = [
        {"bufferView": 0, "componentType": 5126, "count": len(pos) // 3, "type": "VEC3",
         "min": [-0.5, -0.5, -0.5], "max": [0.5, 0.5, 0.5]},
        {"bufferView": 1, "componentType": 5126, "count": len(nor) // 3, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": len(uv) // 2, "type": "VEC2"},
        {"bufferView": 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
    ]
    return dados, views, acc


def png_bytes(px, w, h):
    import zlib
    bruto = b""
    for y in range(h):
        bruto += b"\x00"
        for x in range(w):
            p = px[y * w + x]
            bruto += bytes([p[0], p[1], p[2], 255])
    def chunk(tipo, dados):
        c = struct.pack(">I", len(dados)) + tipo + dados
        return c + struct.pack(">I", zlib.crc32(tipo + dados) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bruto))
            + chunk(b"IEND", b""))


def texturas():
    base, mr, normal = [], [], []
    for y in range(4):
        for x in range(4):
            claro = (200, 200, 205) if (x + y) % 2 == 0 else (90, 95, 105)
            base.append(claro)
            if x < 2:
                mr.append((0, int(0.15 * 255), 0))       # G = roughness, B = metallic
            else:
                mr.append((0, int(0.85 * 255), 255))
            normal.append((128, 128, 255) if x < 2 else (218, 128, 218))
    return base, mr, normal


def main():
    dados, views, acc = cubo()
    base, mr, normal = texturas()
    uri = "data:application/octet-stream;base64," + base64.b64encode(dados).decode("ascii")
    doc = {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_pbr.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "cubo_pbr", "mesh": 0}],
        "meshes": [{"name": "cubo", "primitives": [{
            "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
            "indices": 3, "mode": 4, "material": 0}]}],
        "materials": [{
            "name": "metal_xadrez",
            "pbrMetallicRoughness": {
                "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                "metallicFactor": 1.0, "roughnessFactor": 1.0,
                "baseColorTexture": {"index": 0},
                "metallicRoughnessTexture": {"index": 1},
            },
            "normalTexture": {"index": 2, "scale": 1.0},
            "emissiveFactor": [0.02, 0.02, 0.03],
        }],
        "textures": [{"source": 0}, {"source": 1}, {"source": 2}],
        "images": [
            {"uri": "data:image/png;base64," + base64.b64encode(png_bytes(base, 4, 4)).decode()},
            {"uri": "data:image/png;base64," + base64.b64encode(png_bytes(mr, 4, 4)).decode()},
            {"uri": "data:image/png;base64," + base64.b64encode(png_bytes(normal, 4, 4)).decode()},
        ],
        "buffers": [{"byteLength": len(dados), "uri": uri}],
        "bufferViews": views,
        "accessors": acc,
    }
    with open(SAIDA, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=2)
        f.write("\n")
    print(f"{SAIDA}: cubo com base+MR+normal+emissivo, buffer {len(dados)} B")


if __name__ == "__main__":
    main()
