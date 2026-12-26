"""Writes grated_floors.gltf: three grated floors round a column, one over another.

A mock-up of a ship's maintenance floors, to see lamps shine through gratings and
gratings through each other. Metres, +Y up, its origin in the middle of the solid
floor:

  floor     5 m square, solid, its top at y 0
  wall      along its -Z side, solid, 7.6 m high
  column    round the middle, eight-sided, 0.8 m in radius
  grating_1 to grating_3, at y 2.4, 4.8 and 7.2: one flat layer each, 5 m square
            with a hole for the column, seen from both sides
  beams     round each grating's edges and its hole, solid

The grating's tile is 0.12 m: four bars 6 mm wide along Z, and a rod across.

Run it from anywhere; it needs Python 3 and nothing else.
"""

import base64
import json
import math
import pathlib
import struct
import zlib

TEXELS = 256
TILE = 0.12
BARS = 4            # along one tile
BAR = 0.006         # metres wide, the rod's width too
HALF = 2.5          # metres, the floors' half width
HOLE = 0.9          # metres, the half width of the hole round the column
LEVELS = (2.4, 4.8, 7.2)
STEEL = (140, 142, 145)


def png(texel):
    rows = b"".join(
        b"\0" + b"".join(bytes(texel(x, y)) for x in range(TEXELS)) for y in range(TEXELS))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    header = struct.pack(">IIBBBBB", TEXELS, TEXELS, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def grate(column, row):
    u, v = (column + 0.5) / TEXELS * TILE, (row + 0.5) / TEXELS * TILE
    pitch = TILE / BARS
    from_bar = abs(u % pitch - 0.5 * pitch)
    from_rod = abs(v - 0.5 * TILE)
    # One texel of slope at the edge. The holes keep the bars' colour, which
    # mipmaps would mix into them.
    inside = (0.5 * BAR - min(from_bar, from_rod)) / TILE * TEXELS
    return STEEL + (round(255 * min(1.0, max(0.0, 0.5 + inside))),)


blob = bytearray()
views = []
accessors = []
meshes = []
nodes = []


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


def mesh(name, material, quads, height=0.0):
    """Quads, each four corners counter-clockwise, a normal and four UVs, on a node `height` up."""
    positions, normals, uvs, indices = [], [], [], []
    for corners, normal, coordinates in quads:
        first = len(positions) // 3
        for corner, uv in zip(corners, coordinates):
            positions += corner
            normals += normal
            uvs += uv
        indices += [first, first + 1, first + 2, first, first + 2, first + 3]
    attributes = {"POSITION": add(positions, 3), "NORMAL": add(normals, 3), "TEXCOORD_0": add(uvs, 2)}
    meshes.append({"name": name, "primitives": [
        {"attributes": attributes, "indices": add(indices, 1, floats=False), "material": material}]})
    nodes.append({"name": name, "mesh": len(meshes) - 1, "translation": [0.0, height, 0.0]})


UNIT = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]


def box(centre, size):
    quads = []
    for axis in range(3):
        for sign in (-1.0, 1.0):
            # u, v and the normal right-handed, so the winding is outward.
            u, v = (axis + 1) % 3, (axis + 2) % 3
            corners = []
            for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                point = list(centre)
                point[axis] += 0.5 * sign * size[axis]
                point[u] += 0.5 * a * sign * size[u]
                point[v] += 0.5 * b * size[v]
                corners.append(point)
            quads.append((corners, [sign if other == axis else 0.0 for other in range(3)], UNIT))
    return quads


def grating():
    """The square less its hole, as four rectangles, facing up."""
    quads = []
    for x0, z0, x1, z1 in ((-HALF, -HALF, HALF, -HOLE), (-HALF, HOLE, HALF, HALF),
                           (-HALF, -HOLE, -HOLE, HOLE), (HOLE, -HOLE, HALF, HOLE)):
        corners = [(x0, 0.0, z1), (x1, 0.0, z1), (x1, 0.0, z0), (x0, 0.0, z0)]
        quads.append((corners, (0.0, 1.0, 0.0), [(x / TILE, z / TILE) for x, _, z in corners]))
    return quads


def frame():
    """Beams 5 mm under a grating, clear of its plane: round its edge and its hole."""
    quads = []
    for half in (HALF, HOLE):
        for sign in (-1.0, 1.0):
            quads += box((0.0, -0.065, sign * half), (2.0 * half + 0.06, 0.12, 0.06))
            quads += box((sign * half, -0.065, 0.0), (0.06, 0.12, 2.0 * half - 0.06))
    return quads


def column(radius, height, sides=8):
    quads = []
    for side in range(sides):
        a, b = (2.0 * math.pi * (side + end - 0.5) / sides for end in (0, 1))
        middle = 0.5 * (a + b)
        # Turning from +X toward +Z runs clockwise seen from above.
        p, q = ((radius * math.cos(t), radius * math.sin(t)) for t in (b, a))
        corners = [(p[0], 0.0, p[1]), (q[0], 0.0, q[1]), (q[0], height, q[1]), (p[0], height, p[1])]
        quads.append((corners, (math.cos(middle), 0.0, math.sin(middle)), UNIT))
    return quads


mesh("floor", 1, box((0.0, -0.05, 0.0), (2.0 * HALF, 0.1, 2.0 * HALF)))
mesh("wall", 1, box((0.0, 3.8, -HALF - 0.1), (2.0 * HALF, 7.6, 0.1)))
mesh("column", 2, column(0.8, 7.6))
for number, level in enumerate(LEVELS, 1):
    mesh(f"grating_{number}", 0, grating(), level)
    mesh(f"beams_{number}", 3, frame(), level)


def uri(kind, data):
    return f"data:{kind};base64," + base64.b64encode(data).decode()


def paint(name, *rgb):
    return {"name": name, "pbrMetallicRoughness": {"baseColorFactor": [*rgb, 1.0],
                                                   "metallicFactor": 0.0, "roughnessFactor": 0.8}}


model = {
    "asset": {"version": "2.0", "generator": "assets/models/GratedFloors/make.py"},
    "scene": 0,
    "scenes": [{"nodes": list(range(len(nodes)))}],
    "nodes": nodes,
    "meshes": meshes,
    "materials": [
        {"name": "grating", "alphaMode": "MASK", "alphaCutoff": 0.5, "doubleSided": True,
         "pbrMetallicRoughness": {"baseColorTexture": {"index": 0},
                                  "metallicFactor": 0.0, "roughnessFactor": 0.6}},
        paint("plate", 0.42, 0.42, 0.4), paint("column", 0.5, 0.2, 0.06), paint("beam", 0.12, 0.13, 0.15)],
    "textures": [{"source": 0}],
    "images": [{"name": "grating", "uri": uri("image/png", png(grate))}],
    "accessors": accessors,
    "bufferViews": views,
    "buffers": [{"byteLength": len(blob), "uri": uri("application/octet-stream", bytes(blob))}],
}

out = pathlib.Path(__file__).with_name("grated_floors.gltf")
out.write_text(json.dumps(model, indent=4) + "\n", encoding="utf-8", newline="\n")
print(f"{out}: {out.stat().st_size} bytes")
