#!/usr/bin/env python3
"""Gera assets/models/boneco-skin.gltf — modelo com SKIN (2 juntas) e ANIMAÇÃO.

Geometria: uma fita no plano xy, 3 colunas (x = 0, 1,5, 2) por 2 linhas (y = ±0,25).
Pesos: coluna x=0 toda na junta 0; coluna x=1,5 meio a meio; coluna x=2 toda na junta 1.

Juntas: nó 1 (j0) na origem, nó 2 (j1) filho de j0 em (1,0,0).
inverseBindMatrices: identidade para j0, T(-1,0,0) para j1 (pose de repouso).
Animação "levanta": rotação da junta 1 em Z de 0° a 180° em 2 s, LINEAR.

Conta à mão (usada no teste):
  skin(j1) = T(1,0,0) · Rz(θ) · T(-1,0,0)
  vértice (2, ±0,25, 0) com peso 1 em j1:
     θ=0   -> (2, ±0,25, 0)
     θ=90° -> (1, 1±0,25, 0)
     θ=180° -> (0, ±0,25, 0)
  vértice (1,5, ±0,25, 0) com 0,5/0,5:
     θ=0   -> (1,5, ±0,25, 0)
     θ=90° -> (1,25, 0,5±0,25, 0)
     θ=180° -> (1, ±0,25, 0)
Reprodutível: `python3 tools/gen_gltf_skin.py`.
"""
import base64
import json
import math
import struct

SAIDA = "assets/models/boneco-skin.gltf"

POS = [
    (0.0, -0.25, 0.0), (0.0, 0.25, 0.0),
    (1.5, -0.25, 0.0), (1.5, 0.25, 0.0),
    (2.0, -0.25, 0.0), (2.0, 0.25, 0.0),
]
# JOINTS_0: (j0, j1, 0, 0) por vértice
JOINTS = [(0, 0, 0, 0), (0, 0, 0, 0), (0, 1, 0, 0), (0, 1, 0, 0), (1, 0, 0, 0), (1, 0, 0, 0)]
WEIGHTS = [(1, 0, 0, 0), (1, 0, 0, 0), (0.5, 0.5, 0, 0), (0.5, 0.5, 0, 0),
           (1, 0, 0, 0), (1, 0, 0, 0)]
# Sentido horario visto de +z (a normal declarada e (0,0,1)): a ordem antiga gerava normal
# geometrica em -z e o back-face culling comia quase toda a fita (o boneco desenhava 0,78
# unidade em vez de 2,7). Conferido por produto escalar normal-geometrica x declarada.
IDX = [0, 3, 1, 0, 2, 3, 2, 5, 3, 2, 4, 5]


def main():
    dados = b""
    off_pos = len(dados)
    dados += struct.pack("<%df" % (len(POS) * 3), *[c for p in POS for c in p])
    off_nor = len(dados)
    dados += struct.pack("<%df" % (len(POS) * 3), *([0.0, 0.0, 1.0] * len(POS)))
    off_jnt = len(dados)
    dados += struct.pack("<%dB" % (len(JOINTS) * 4), *[j for v in JOINTS for j in v])
    off_wgt = len(dados)
    dados += struct.pack("<%df" % (len(WEIGHTS) * 4), *[w for v in WEIGHTS for w in v])
    off_idx = len(dados)
    dados += struct.pack("<%dH" % len(IDX), *IDX)
    off_ibm = len(dados)
    ident = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    t_menos = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -1, 0, 0, 1]  # T(-1,0,0) por coluna
    dados += struct.pack("<32f", *ident, *t_menos)
    off_tempo = len(dados)
    dados += struct.pack("<2f", 0.0, 2.0)
    off_quat = len(dados)
    dados += struct.pack("<8f", 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 0.0)  # xyzw: ident, Rz(180)

    views = [
        {"buffer": 0, "byteOffset": off_pos, "byteLength": len(POS) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": off_nor, "byteLength": len(POS) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": off_jnt, "byteLength": len(JOINTS) * 4, "target": 34962},
        {"buffer": 0, "byteOffset": off_wgt, "byteLength": len(WEIGHTS) * 16, "target": 34962},
        {"buffer": 0, "byteOffset": off_idx, "byteLength": len(IDX) * 2, "target": 34963},
        {"buffer": 0, "byteOffset": off_ibm, "byteLength": 32 * 4},
        {"buffer": 0, "byteOffset": off_tempo, "byteLength": 8},
        {"buffer": 0, "byteOffset": off_quat, "byteLength": 32},
    ]
    acessores = [
        {"bufferView": 0, "componentType": 5126, "count": len(POS), "type": "VEC3",
         "min": [0.0, -0.25, 0.0], "max": [2.0, 0.25, 0.0]},
        {"bufferView": 1, "componentType": 5126, "count": len(POS), "type": "VEC3"},
        {"bufferView": 2, "componentType": 5121, "count": len(JOINTS), "type": "VEC4"},
        {"bufferView": 3, "componentType": 5126, "count": len(WEIGHTS), "type": "VEC4"},
        {"bufferView": 4, "componentType": 5123, "count": len(IDX), "type": "SCALAR"},
        {"bufferView": 5, "componentType": 5126, "count": 2, "type": "MAT4"},
        {"bufferView": 6, "componentType": 5126, "count": 2, "type": "SCALAR"},
        {"bufferView": 7, "componentType": 5126, "count": 2, "type": "VEC4"},
    ]

    doc = {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_skin.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, 3]}],
        "nodes": [
            {"name": "raiz", "children": [1]},
            {"name": "j0", "children": [2], "translation": [0.0, 0.0, 0.0]},
            {"name": "j1", "translation": [1.0, 0.0, 0.0]},
            {"name": "malha", "mesh": 0, "skin": 0},
        ],
        "skins": [{"name": "bracos", "joints": [1, 2], "inverseBindMatrices": 5}],
        "meshes": [{"name": "fita", "primitives": [{
            "attributes": {"POSITION": 0, "NORMAL": 1, "JOINTS_0": 2, "WEIGHTS_0": 3},
            "indices": 4, "mode": 4}]}],
        "animations": [{
            "name": "levanta",
            "channels": [{"sampler": 0, "target": {"node": 2, "path": "rotation"}}],
            "samplers": [{"input": 6, "output": 7, "interpolation": "LINEAR"}],
        }],
        "buffers": [{"byteLength": len(dados),
                     "uri": "data:application/octet-stream;base64,"
                            + base64.b64encode(dados).decode("ascii")}],
        "bufferViews": views,
        "accessors": acessores,
    }
    with open(SAIDA, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=2)
        f.write("\n")
    print(f"{SAIDA}: {len(POS)} vertices, {len(IDX)//3} triangulos, 2 juntas, "
          f"animacao 'levanta' 0-2 s, buffer {len(dados)} B")


if __name__ == "__main__":
    main()
