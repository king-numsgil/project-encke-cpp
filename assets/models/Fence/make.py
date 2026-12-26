"""Writes fence.gltf, a chain-link fence that tests holes cut by alpha (MASK).

It stands along X, its posts opaque and its mesh one quad a panel, facing +Z:

  double  x -2 to 2: seen from both sides.
  single  x  2 to 6: the same material without doubleSided, gone from behind.
  run     x  6 to 36: seen from both sides, long enough that at its far end a
          pixel covers whole diamonds.

Behind it, at -Z, are a red box and a blue one, and before it a green one, to
see through it. The mesh is a tile of one diamond, 10 cm wide, with a normal map
that rounds the wires.

Run it from anywhere; it needs Python 3 and nothing else.
"""

import base64
import json
import math
import pathlib
import struct
import zlib

TEXELS = 256
TILE = 0.1        # metres, one diamond
WIRE = 0.055      # half a wire's width, as a share of the tile
HEIGHT = 2.0      # metres
ZINC = (150, 155, 160)


def png(texel, channels):
    rows = b"".join(
        b"\0" + b"".join(bytes(texel(x, y)) for x in range(TEXELS)) for y in range(TEXELS))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    header = struct.pack(">IIBBBBB", TEXELS, TEXELS, 8, 6 if channels == 4 else 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def wires(column, row):
    """How far the texel is from each diagonal wire, signed, in tiles."""
    u, v = (column + 0.5) / TEXELS, (row + 0.5) / TEXELS

    def wrapped(value):
        return (value + 0.5) % 1.0 - 0.5

    return wrapped(u + v) / math.sqrt(2.0), wrapped(u - v) / math.sqrt(2.0)


def colour(column, row):
    # The holes keep the wire's colour, which mipmaps would mix into it.
    near = min(abs(distance) for distance in wires(column, row))
    alpha = 0.5 + (WIRE - near) * TEXELS
    return ZINC + (round(255 * min(1.0, max(0.0, alpha))),)


def normal(column, row):
    rising, falling = wires(column, row)
    # Along each wire's own width: v runs down the image, so its share of the
    # direction is turned over for a map whose green points up.
    distance, across = min((abs(rising), (rising, 1.0, -1.0)), (abs(falling), (falling, 1.0, 1.0)))
    slope = max(-0.8, min(0.8, across[0] / WIRE)) if distance < WIRE else 0.0
    x = slope * across[1] / math.sqrt(2.0)
    y = slope * across[2] / math.sqrt(2.0)
    z = math.sqrt(max(0.0, 1.0 - x * x - y * y))
    # The engine doubles a map's strength.
    x, y = 0.5 * x, 0.5 * y
    return tuple(round(127.5 + 127.5 * part) for part in (x, y, z))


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


def mesh(name, material, positions, normals, uvs, indices):
    attributes = {"POSITION": add(positions, 3), "NORMAL": add(normals, 3), "TEXCOORD_0": add(uvs, 2)}
    meshes.append({"name": name, "primitives": [
        {"attributes": attributes, "indices": add(indices, 1, floats=False), "material": material}]})
    nodes.append({"name": name, "mesh": len(meshes) - 1})


def panel(name, material, x0, x1):
    positions = [x0, 0.0, 0.0, x1, 0.0, 0.0, x1, HEIGHT, 0.0, x0, HEIGHT, 0.0]
    uvs = []
    for corner in range(4):
        uvs += [positions[3 * corner] / TILE, (HEIGHT - positions[3 * corner + 1]) / TILE]
    mesh(name, material, positions, [0.0, 0.0, 1.0] * 4, uvs, [0, 1, 2, 0, 2, 3])


def boxes(name, material, pieces):
    """Boxes, each a centre and a size, as one mesh."""
    positions, normals, uvs, indices = [], [], [], []
    for centre, size in pieces:
        for axis in range(3):
            for sign in (-1.0, 1.0):
                first = len(positions) // 3
                # u, v and the normal right-handed, so the winding is outward.
                u, v = (axis + 1) % 3, (axis + 2) % 3
                for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    point = list(centre)
                    point[axis] += 0.5 * sign * size[axis]
                    point[u] += 0.5 * a * sign * size[u]
                    point[v] += 0.5 * b * size[v]
                    positions += point
                    normals += [sign if other == axis else 0.0 for other in range(3)]
                    uvs += [0.5 + 0.5 * a, 0.5 - 0.5 * b]
                indices += [first, first + 1, first + 2, first, first + 2, first + 3]
    mesh(name, material, positions, normals, uvs, indices)


panel("double", 0, -2.0, 2.0)
panel("single", 1, 2.0, 6.0)
panel("run", 0, 6.0, 36.0)
posts = [((float(x), 0.5 * HEIGHT + 0.03, 0.0), (0.06, HEIGHT + 0.06, 0.06)) for x in (-2, 2, *range(6, 37, 3))]
boxes("posts", 2, posts + [((17.0, HEIGHT + 0.03, 0.0), (38.0, 0.05, 0.05))])
boxes("red", 3, [((-1.0, 0.5, -2.5), (1.0, 1.0, 1.0)), ((3.0, 0.5, -2.5), (1.0, 1.0, 1.0))])
boxes("blue", 4, [((1.0, 0.75, -2.5), (1.0, 1.5, 1.0)), ((5.0, 0.75, -2.5), (1.0, 1.5, 1.0))])
boxes("green", 5, [((0.0, 0.5, 2.5), (1.0, 1.0, 1.0)), ((4.0, 0.5, 2.5), (1.0, 1.0, 1.0))])


def uri(kind, data):
    return f"data:{kind};base64," + base64.b64encode(data).decode()


def link(name, double_sided):
    return {"name": name, "alphaMode": "MASK", "alphaCutoff": 0.5, "doubleSided": double_sided,
            "normalTexture": {"index": 1},
            "pbrMetallicRoughness": {"baseColorTexture": {"index": 0},
                                     "metallicFactor": 0.0, "roughnessFactor": 0.45}}


def paint(name, *rgb):
    return {"name": name, "pbrMetallicRoughness": {"baseColorFactor": [*rgb, 1.0],
                                                   "metallicFactor": 0.0, "roughnessFactor": 0.7}}


model = {
    "asset": {"version": "2.0", "generator": "assets/models/Fence/make.py"},
    "scene": 0,
    "scenes": [{"nodes": list(range(len(nodes)))}],
    "nodes": nodes,
    "meshes": meshes,
    "materials": [link("link", True), link("link_one_sided", False), paint("post", 0.2, 0.22, 0.25),
                  paint("red", 0.6, 0.05, 0.04), paint("blue", 0.05, 0.12, 0.6),
                  paint("green", 0.06, 0.45, 0.08)],
    "textures": [{"source": 0}, {"source": 1}],
    "images": [{"name": "link", "uri": uri("image/png", png(colour, 4))},
               {"name": "link_normal", "uri": uri("image/png", png(normal, 3))}],
    "accessors": accessors,
    "bufferViews": views,
    "buffers": [{"byteLength": len(blob), "uri": uri("application/octet-stream", bytes(blob))}],
}

out = pathlib.Path(__file__).with_name("fence.gltf")
out.write_text(json.dumps(model, indent=4) + "\n", encoding="utf-8", newline="\n")
print(f"{out}: {out.stat().st_size} bytes")
