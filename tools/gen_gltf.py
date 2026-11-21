#!/usr/bin/env python3
"""Gera assets/models/cubo.gltf (base64) e assets/models/cubo.glb (binário).

Cubo 1x1 com normal por face (24 vértices, 36 índices), glTF 2.0, um mesh indexado.
Reprodutível: `python3 tools/gen_gltf.py`. Sem dependência além da stdlib.
"""
import base64
import json
import struct

OUT_GLTF = "assets/models/cubo.gltf"
OUT_GLB = "assets/models/cubo.glb"

FACES = [
    ((0, 0, 1), [(-.5, -.5, .5), (.5, -.5, .5), (.5, .5, .5), (-.5, .5, .5)]),
    ((0, 0, -1), [(.5, -.5, -.5), (-.5, -.5, -.5), (-.5, .5, -.5), (.5, .5, -.5)]),
    ((1, 0, 0), [(.5, -.5, .5), (.5, -.5, -.5), (.5, .5, -.5), (.5, .5, .5)]),
    ((-1, 0, 0), [(-.5, -.5, -.5), (-.5, -.5, .5), (-.5, .5, .5), (-.5, .5, -.5)]),
    ((0, 1, 0), [(-.5, .5, .5), (.5, .5, .5), (.5, .5, -.5), (-.5, .5, -.5)]),
    ((0, -1, 0), [(-.5, -.5, -.5), (.5, -.5, -.5), (.5, -.5, .5), (-.5, -.5, .5)]),
]


def build():
    pos, nor, idx = [], [], []
    for normal, corners in FACES:
        base = len(pos) // 3
        for c in corners:
            pos.extend(c)
            nor.extend(normal)
        idx.extend([base, base + 1, base + 2, base + 2, base + 3, base])
    binario = b""
    binario += struct.pack("<%df" % len(pos), *pos)
    off_nor = len(binario)
    binario += struct.pack("<%df" % len(nor), *nor)
    off_idx = len(binario)
    binario += struct.pack("<%dH" % len(idx), *idx)
    return pos, nor, idx, binario, off_nor, off_idx


def documento(uri=None, total=None, off_nor=0, off_idx=0, n_pos=24, n_idx=36):
    buffer = {"byteLength": total}
    if uri:
        buffer["uri"] = uri
    return {
        "asset": {"version": "2.0", "generator": "tools/gen_gltf.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": "cubo"}],
        "meshes": [{
            "name": "cubo",
            "primitives": [{
                "attributes": {"POSITION": 0, "NORMAL": 1},
                "indices": 2,
                "mode": 4,
            }],
        }],
        "buffers": [buffer],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": n_pos * 3 * 4, "target": 34962},
            {"buffer": 0, "byteOffset": off_nor, "byteLength": n_pos * 3 * 4, "target": 34962},
            {"buffer": 0, "byteOffset": off_idx, "byteLength": n_idx * 2, "target": 34963},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": n_pos, "type": "VEC3",
             "min": [-0.5, -0.5, -0.5], "max": [0.5, 0.5, 0.5]},
            {"bufferView": 1, "componentType": 5126, "count": n_pos, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5123, "count": n_idx, "type": "SCALAR"},
        ],
    }


def main():
    pos, nor, idx, binario, off_nor, off_idx = build()
    n_pos, n_idx = len(pos) // 3, len(idx)

    uri = "data:application/octet-stream;base64," + base64.b64encode(binario).decode("ascii")
    doc = documento(uri=uri, total=len(binario), off_nor=off_nor, off_idx=off_idx,
                    n_pos=n_pos, n_idx=n_idx)
    with open(OUT_GLTF, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=2)
        f.write("\n")

    doc_glb = documento(total=len(binario), off_nor=off_nor, off_idx=off_idx,
                        n_pos=n_pos, n_idx=n_idx)
    texto = json.dumps(doc_glb, separators=(",", ":")).encode("utf-8")
    texto += b" " * ((4 - len(texto) % 4) % 4)          # chunk JSON alinhado a 4
    bin_pad = binario + b"\0" * ((4 - len(binario) % 4) % 4)
    total = 12 + 8 + len(texto) + 8 + len(bin_pad)
    with open(OUT_GLB, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(texto), 0x4E4F534A))
        f.write(texto)
        f.write(struct.pack("<II", len(bin_pad), 0x004E4942))
        f.write(bin_pad)

    print(f"{OUT_GLTF}: {n_pos} vertices, {n_idx} indices, buffer {len(binario)} B")
    print(f"{OUT_GLB}: {total} B")


if __name__ == "__main__":
    main()
