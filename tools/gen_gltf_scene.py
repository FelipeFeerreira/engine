#!/usr/bin/env python3
"""Gera as cenas glTF de teste do M4:

  assets/models/dois-meshes.gltf   dois meshes (vermelho, azul), câmera e luz direcional
  assets/models/embutido.gltf      um cubo com o buffer em data URI base64
  assets/models/externo.gltf       o MESMO cubo, com o buffer em .bin externo
  assets/models/externo.bin

Reprodutível: `python3 tools/gen_gltf_scene.py`. Só stdlib.
"""
import base64
import json
import struct

# Mesmo cubo do gen_gltf.py: 24 vértices (normal por face), 36 índices.
FACES = [
    ((0, 0, 1), [(-.5, -.5, .5), (.5, -.5, .5), (.5, .5, .5), (-.5, .5, .5)]),
    ((0, 0, -1), [(.5, -.5, -.5), (-.5, -.5, -.5), (-.5, .5, -.5), (.5, .5, -.5)]),
    ((1, 0, 0), [(.5, -.5, .5), (.5, -.5, -.5), (.5, .5, -.5), (.5, .5, .5)]),
    ((-1, 0, 0), [(-.5, -.5, -.5), (-.5, -.5, .5), (-.5, .5, .5), (-.5, .5, -.5)]),
    ((0, 1, 0), [(-.5, .5, .5), (.5, .5, .5), (.5, .5, -.5), (-.5, .5, -.5)]),
    ((0, -1, 0), [(-.5, -.5, -.5), (.5, -.5, -.5), (.5, -.5, .5), (-.5, -.5, .5)]),
]


def cubo_binario():
    pos, nor, idx = [], [], []
    for normal, corners in FACES:
        base = len(pos) // 3
        for c in corners:
            pos.extend(c)
            nor.extend(normal)
        idx.extend([base, base + 1, base + 2, base + 2, base + 3, base])
    binario = struct.pack("<%df" % len(pos), *pos)
    off_nor = len(binario)
    binario += struct.pack("<%df" % len(nor), *nor)
    off_idx = len(binario)
    binario += struct.pack("<%dH" % len(idx), *idx)
    return binario, off_nor, off_idx, len(pos) // 3, len(idx)


def views_e_accessors(off_nor, off_idx, n_pos, n_idx):
    views = [
        {"buffer": 0, "byteOffset": 0, "byteLength": n_pos * 12, "target": 34962},
        {"buffer": 0, "byteOffset": off_nor, "byteLength": n_pos * 12, "target": 34962},
        {"buffer": 0, "byteOffset": off_idx, "byteLength": n_idx * 2, "target": 34963},
    ]
    acessores = [
        {"bufferView": 0, "componentType": 5126, "count": n_pos, "type": "VEC3",
         "min": [-0.5, -0.5, -0.5], "max": [0.5, 0.5, 0.5]},
        {"bufferView": 1, "componentType": 5126, "count": n_pos, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5123, "count": n_idx, "type": "SCALAR"},
    ]
    return views, acessores


def dois_meshes():
    binario, off_nor, off_idx, n_pos, n_idx = cubo_binario()
    views, acessores = views_e_accessors(off_nor, off_idx, n_pos, n_idx)
    prim = {"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "mode": 4}
    return {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_scene.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, 1, 2]}],
        "nodes": [
            {"name": "vermelho", "mesh": 0, "translation": [-1.3, 0.0, 0.0]},
            {"name": "azul", "mesh": 1, "translation": [1.3, 0.0, 0.0]},
            {"name": "ambos", "mesh": 2, "translation": [0.0, 0.0, -2.5]},
        ],
        "meshes": [
            {"name": "cubo_vermelho", "primitives": [dict(prim, material=0)]},
            {"name": "cubo_azul", "primitives": [dict(prim, material=1)]},
            {"name": "dois_materiais", "primitives": [dict(prim, material=0),
                                                     dict(prim, material=1)]},
        ],
        "materials": [
            {"name": "vermelho", "pbrMetallicRoughness": {"baseColorFactor": [0.92, 0.12, 0.12, 1.0]}},
            {"name": "azul", "pbrMetallicRoughness": {"baseColorFactor": [0.12, 0.22, 0.95, 1.0]}},
        ],
        "cameras": [{"type": "perspective",
                     "perspective": {"yfov": 0.785398, "znear": 0.2, "zfar": 300.0}}],
        "extensionsUsed": ["KHR_lights_punctual"],
        "extensions": {"KHR_lights_punctual": {"lights": [
            {"type": "directional", "color": [1.0, 0.92, 0.80], "intensity": 1.4,
             "direction": [0.35, -1.0, -0.25]},
        ]}},
        "buffers": [{"byteLength": len(binario),
                     "uri": "data:application/octet-stream;base64,"
                            + base64.b64encode(binario).decode("ascii")}],
        "bufferViews": views,
        "accessors": acessores,
    }


def cubo_simples(uri, total, off_nor, off_idx, n_pos, n_idx):
    views, acessores = views_e_accessors(off_nor, off_idx, n_pos, n_idx)
    return {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf_scene.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "cubo", "mesh": 0}],
        "meshes": [{"name": "cubo", "primitives": [
            {"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "mode": 4}]}],
        "buffers": [{"byteLength": total, "uri": uri}],
        "bufferViews": views,
        "accessors": acessores,
    }


def main():
    binario, off_nor, off_idx, n_pos, n_idx = cubo_binario()

    with open("assets/models/dois-meshes.gltf", "w", encoding="utf-8") as f:
        json.dump(dois_meshes(), f, indent=2)
        f.write("\n")

    with open("assets/models/embutido.gltf", "w", encoding="utf-8") as f:
        uri = "data:application/octet-stream;base64," + base64.b64encode(binario).decode("ascii")
        json.dump(cubo_simples(uri, len(binario), off_nor, off_idx, n_pos, n_idx), f, indent=2)
        f.write("\n")

    with open("assets/models/externo.bin", "wb") as f:
        f.write(binario)
    with open("assets/models/externo.gltf", "w", encoding="utf-8") as f:
        json.dump(cubo_simples("externo.bin", len(binario), off_nor, off_idx, n_pos, n_idx), f,
                  indent=2)
        f.write("\n")

    print(f"dois-meshes.gltf (2 meshes, camera yfov 45, luz direcional), embutido.gltf, "
          f"externo.gltf + externo.bin ({len(binario)} B)")


if __name__ == "__main__":
    main()
