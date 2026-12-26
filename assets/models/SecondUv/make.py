"""Writes second_uv.gltf and first_uv.gltf, which test the second UV set.

Three upright panels, 2 m square, facing +Z, their centres 10 m apart along +X:

  tiled   at  0 m: a checker, and a roughness map of another size, tiling on
          TEXCOORD_0; baked occlusion on TEXCOORD_1.
  second  at 10 m: no colour map; the same occlusion on TEXCOORD_1.
  packed  at 20 m: the same again, with those UVs as TEXCOORD_0 and the
          occlusion read with that, the path every other model takes.

`second` and `packed` must draw alike to the byte, but only at the same place, as
positions round otherwise elsewhere. So first_uv.gltf is the same file with those
two swapped, to be put where the other was. The occlusion's atlas has
the panel's two halves swapped, one of them upside down, so the F on it is whole
only where the right UVs are used.

Run it from anywhere; it needs Python 3 and nothing else.
"""

import base64
import json
import pathlib
import struct
import zlib

CELLS = 8          # quads along a panel's side, an even number
SIZE = 2.0         # metres
ATLAS = 256        # texels
MARGIN = 8 / ATLAS # around each half in the atlas
TILES = 4

# The F, in panel units from the lower left: (x0, y0, x1, y1).
STROKES = [(0.3, 0.2, 0.42, 0.8), (0.3, 0.68, 0.75, 0.8), (0.3, 0.45, 0.65, 0.57)]


def png(width, height, texel):
    rows = b"".join(
        b"\0" + b"".join(bytes(texel(x, y)) for x in range(width)) for y in range(height))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def to_atlas(half, x, y):
    """A panel point (0..1, y up) on its left (0) or right (1) half, as a UV."""
    along = (x - 0.5 * half) * 2.0
    down = 1.0 - y
    if half == 1:
        along, down = 1.0 - along, 1.0 - down
    left = 0.5 if half == 0 else 0.0
    return (left + MARGIN + along * (0.5 - 2.0 * MARGIN), MARGIN + down * (1.0 - 2.0 * MARGIN))


def from_atlas(u, v):
    half = 0 if u >= 0.5 else 1
    left = 0.5 if half == 0 else 0.0
    along = (u - left - MARGIN) / (0.5 - 2.0 * MARGIN)
    down = (v - MARGIN) / (1.0 - 2.0 * MARGIN)
    if half == 1:
        along, down = 1.0 - along, 1.0 - down
    return (0.5 * half + 0.5 * along, 1.0 - down)


def occlusion(column, row):
    x, y = from_atlas((column + 0.5) / ATLAS, (row + 0.5) / ATLAS)
    # Darker toward the panel's edges, as a bake in a corner is.
    edge = max(0.0, min(x, y, 1.0 - x, 1.0 - y))
    value = 0.45 + 0.55 * min(1.0, edge / 0.15)
    if any(x0 <= x <= x1 and y0 <= y <= y1 for x0, y0, x1, y1 in STROKES):
        value = 0.1
    grey = round(255 * value)
    return (grey, grey, grey)


def checker(column, row):
    if column < 8 and row < 8:
        return (200, 40, 40)   # the tile's upper left
    return (205, 205, 200) if (column // 32 + row // 32) % 2 == 0 else (120, 135, 160)


blob = bytearray()
views = []
accessors = []


def add(data, components, floats=True):
    raw = struct.pack(f"<{len(data)}{'f' if floats else 'I'}", *data)
    views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(raw)})
    blob.extend(raw)
    accessor = {
        "bufferView": len(views) - 1,
        "componentType": 5126 if floats else 5125,
        "count": len(data) // components,
        "type": {1: "SCALAR", 2: "VEC2", 3: "VEC3"}[components],
    }
    if components == 3:
        accessor["min"] = [min(data[axis::3]) for axis in range(3)]
        accessor["max"] = [max(data[axis::3]) for axis in range(3)]
    accessors.append(accessor)
    return len(accessors) - 1


positions, normals, tiling, atlas, indices = [], [], [], [], []
for half in range(2):
    first = len(positions) // 3
    columns = CELLS // 2 + 1
    for row in range(CELLS + 1):
        for column in range(columns):
            x = 0.5 * half + column / CELLS
            y = row / CELLS
            positions += [(x - 0.5) * SIZE, (y - 0.5) * SIZE, 0.0]
            normals += [0.0, 0.0, 1.0]
            tiling += [x * TILES, (1.0 - y) * TILES]
            atlas += to_atlas(half, x, y)
    for row in range(CELLS):
        for column in range(columns - 1):
            at = first + row * columns + column
            indices += [at, at + 1, at + columns + 1, at, at + columns + 1, at + columns]

position = add(positions, 3)
normal = add(normals, 3)
tiling_uv = add(tiling, 2)
atlas_uv = add(atlas, 2)
index = add(indices, 1, floats=False)


def uri(kind, data):
    return f"data:{kind};base64," + base64.b64encode(data).decode()


def panel(name, material, first_uv, second_uv=None):
    attributes = {"POSITION": position, "NORMAL": normal, "TEXCOORD_0": first_uv}
    if second_uv is not None:
        attributes["TEXCOORD_1"] = second_uv
    return {"name": name,
            "primitives": [{"attributes": attributes, "indices": index, "material": material}]}


STRENGTH = 0.9
flat = {"metallicFactor": 0.0, "roughnessFactor": 0.8}
model = {
    "asset": {"version": "2.0", "generator": "assets/models/SecondUv/make.py"},
    "scene": 0,
    "scenes": [{"nodes": [0, 1, 2]}],
    "nodes": [
        {"name": "tiled", "mesh": 0},
        {"name": "second", "mesh": 1, "translation": [10.0, 0.0, 0.0]},
        {"name": "packed", "mesh": 2, "translation": [20.0, 0.0, 0.0]},
    ],
    "meshes": [
        panel("tiled", 0, tiling_uv, atlas_uv),
        panel("second", 1, tiling_uv, atlas_uv),
        panel("packed", 2, atlas_uv),
    ],
    "materials": [
        {"name": "tiled",
         "pbrMetallicRoughness": {"baseColorTexture": {"index": 1},
                                  "metallicRoughnessTexture": {"index": 2}},
         "occlusionTexture": {"index": 0, "texCoord": 1, "strength": STRENGTH}},
        {"name": "second", "pbrMetallicRoughness": flat,
         "occlusionTexture": {"index": 0, "texCoord": 1, "strength": STRENGTH}},
        {"name": "packed", "pbrMetallicRoughness": flat,
         "occlusionTexture": {"index": 0, "strength": STRENGTH}},
    ],
    "textures": [{"source": 0}, {"source": 1}, {"source": 2}],
    "images": [
        {"name": "occlusion", "uri": uri("image/png", png(ATLAS, ATLAS, occlusion))},
        {"name": "checker", "uri": uri("image/png", png(64, 64, checker))},
        # Roughness 0.8 in G, no metal in B, and R, which must not be read, black.
        {"name": "roughness", "uri": uri("image/png", png(4, 4, lambda x, y: (0, 204, 0)))},
    ],
    "accessors": accessors,
    "bufferViews": views,
    "buffers": [{"byteLength": len(blob), "uri": uri("application/octet-stream", bytes(blob))}],
}


def write(name):
    out = pathlib.Path(__file__).with_name(name)
    out.write_text(json.dumps(model, indent=4) + "\n", encoding="utf-8", newline="\n")
    print(f"{out}: {out.stat().st_size} bytes")


write("second_uv.gltf")

# `packed` where `second` was, and the other way round.
second, packed = model["nodes"][1:]
second["translation"], packed["translation"] = packed["translation"], second["translation"]
write("first_uv.gltf")
