#!/usr/bin/env python3
"""Build the case's files from aember-clock.scad (needs `openscad`).

  cad/stl/front.stl, back.stl    the two shells, laid flat for printing
  cad/aember-clock.glb           the assembled clock in colour, with the
                                 clock face on the screen (cad/screen.png)
  cad/aember-clock.gltf          the same as one text glTF, data embedded:
                                 VS Code's glTF Tools previews .gltf only
                                 (open it, then "glTF: Preview 3D Model")

Standard library only: OpenSCAD writes ASCII STL, this script turns the
placed parts into one glTF 2.0 binary (meters, Y up).
"""

from __future__ import annotations

import base64
import json
import math
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

CAD = Path(__file__).resolve().parent
SCAD = CAD / "aember-clock.scad"

# part → (RGBA base colour, metallic, roughness)
PARTS: dict[str, tuple[tuple[float, float, float, float], float, float]] = {
    "case-front": ((0.16, 0.17, 0.19, 1), 0.0, 0.6),
    "case-back": ((1.0, 0.54, 0.24, 1), 0.0, 0.55),
    "display": ((0.06, 0.07, 0.08, 1), 0.1, 0.4),
    "pi": ((0.1, 0.45, 0.2, 1), 0.2, 0.5),
    "speaker": ((0.35, 0.35, 0.38, 1), 0.6, 0.4),
    "amp": ((0.1, 0.25, 0.55, 1), 0.2, 0.5),
    "rtc": ((0.1, 0.25, 0.55, 1), 0.2, 0.5),
}


def scad_value(name: str) -> float:
    """A top-level `name = <number>;` from the .scad file."""
    for line in SCAD.read_text().splitlines():
        for stmt in line.split(";"):
            key, _, value = stmt.partition("=")
            if key.strip() == name:
                return float(value.strip())
    raise KeyError(name)


def openscad(part: str, out: Path) -> None:
    subprocess.run(
        ["openscad", "-q", "-o", str(out), "-D", f'part="{part}"', str(SCAD)],
        check=True,
    )


def read_stl(path: Path) -> list[tuple[float, float, float]]:
    """The triangles' vertices of an ASCII STL, three per triangle."""
    verts = []
    for line in path.read_text().splitlines():
        words = line.split()
        if words and words[0] == "vertex":
            verts.append((float(words[1]), float(words[2]), float(words[3])))
    return verts


def to_gltf(v: tuple[float, float, float], center: tuple[float, float, float]):
    """mm, Z up, screen towards -Y → meters, Y up, screen towards +Z."""
    x, y, z = (v[i] - center[i] for i in range(3))
    return (x / 1000, z / 1000, -y / 1000)


def normal(a, b, c):
    u = [b[i] - a[i] for i in range(3)]
    w = [c[i] - a[i] for i in range(3)]
    n = [
        u[1] * w[2] - u[2] * w[1],
        u[2] * w[0] - u[0] * w[2],
        u[0] * w[1] - u[1] * w[0],
    ]
    length = math.sqrt(sum(x * x for x in n)) or 1.0
    return tuple(x / length for x in n)


class Glb:
    """A minimal glTF 2.0 binary writer: meshes, materials, one texture."""

    def __init__(self) -> None:
        self.bin = bytearray()
        self.doc: dict = {
            "asset": {"version": "2.0", "generator": "aember-clock cad/build.py"},
            "scene": 0,
            "scenes": [{"nodes": []}],
            "nodes": [],
            "meshes": [],
            "materials": [],
            "accessors": [],
            "bufferViews": [],
            "buffers": [],
        }

    def view(self, data: bytes, target: int | None = None) -> int:
        while len(self.bin) % 4:
            self.bin.append(0)
        entry = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)}
        if target:
            entry["target"] = target
        self.bin += data
        self.doc["bufferViews"].append(entry)
        return len(self.doc["bufferViews"]) - 1

    def accessor(self, values: list[tuple[float, ...]], kind: str) -> int:
        n = len(values[0])
        data = b"".join(struct.pack(f"<{n}f", *v) for v in values)
        acc = {
            "bufferView": self.view(data, 34962),
            "componentType": 5126,
            "count": len(values),
            "type": kind,
        }
        if kind == "VEC3":
            acc["min"] = [min(v[i] for v in values) for i in range(3)]
            acc["max"] = [max(v[i] for v in values) for i in range(3)]
        self.doc["accessors"].append(acc)
        return len(self.doc["accessors"]) - 1

    def material(self, name: str, rgba, metallic: float, rough: float, tex=None) -> int:
        pbr = {
            "baseColorFactor": list(rgba),
            "metallicFactor": metallic,
            "roughnessFactor": rough,
        }
        if tex is not None:
            pbr["baseColorTexture"] = {"index": tex}
        mat = {"name": name, "pbrMetallicRoughness": pbr}
        if tex is not None:
            mat["emissiveTexture"] = {"index": tex}  # a lit screen
            mat["emissiveFactor"] = [1, 1, 1]
        self.doc["materials"].append(mat)
        return len(self.doc["materials"]) - 1

    def mesh(self, name: str, tris, material: int, uvs=None) -> None:
        normals = []
        for i in range(0, len(tris), 3):
            n = normal(*tris[i : i + 3])
            normals += [n, n, n]
        attrs = {
            "POSITION": self.accessor(tris, "VEC3"),
            "NORMAL": self.accessor(normals, "VEC3"),
        }
        if uvs:
            attrs["TEXCOORD_0"] = self.accessor(uvs, "VEC2")
        self.doc["meshes"].append(
            {"name": name, "primitives": [{"attributes": attrs, "material": material}]}
        )
        self.doc["nodes"].append({"name": name, "mesh": len(self.doc["meshes"]) - 1})
        self.doc["scenes"][0]["nodes"].append(len(self.doc["nodes"]) - 1)

    def texture(self, png: bytes) -> int:
        self.doc.setdefault("images", []).append(
            {"bufferView": self.view(png), "mimeType": "image/png"}
        )
        self.doc.setdefault("samplers", []).append(
            {"magFilter": 9729, "minFilter": 9729}
        )
        self.doc.setdefault("textures", []).append({"source": 0, "sampler": 0})
        return 0

    def _padded(self) -> None:
        while len(self.bin) % 4:
            self.bin.append(0)

    def write_gltf(self, path: Path) -> None:
        """The same model as a .gltf, the buffer embedded as base64."""
        self._padded()
        data = base64.b64encode(bytes(self.bin)).decode()
        doc = dict(self.doc)
        doc["buffers"] = [
            {
                "byteLength": len(self.bin),
                "uri": "data:application/octet-stream;base64," + data,
            }
        ]
        path.write_text(json.dumps(doc, separators=(",", ":")) + "\n")

    def write(self, path: Path) -> None:
        self._padded()
        doc = dict(self.doc)
        doc["buffers"] = [{"byteLength": len(self.bin)}]
        js = json.dumps(doc, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        total = 12 + 8 + len(js) + 8 + len(self.bin)
        out = struct.pack("<III", 0x46546C67, 2, total)
        out += struct.pack("<II", len(js), 0x4E4F534A) + js
        out += struct.pack("<II", len(self.bin), 0x004E4942) + bytes(self.bin)
        path.write_bytes(out)


def main() -> int:
    (CAD / "stl").mkdir(exist_ok=True)
    for part in ("front", "back"):
        openscad(part, CAD / "stl" / f"{part}.stl")
        print(f"cad/stl/{part}.stl")

    W, H, D, t = (scad_value(k) for k in ("W", "H", "D", "t"))
    center = (W / 2, D / 2, H / 2)
    glb = Glb()
    with tempfile.TemporaryDirectory() as tmp:
        for part, (rgba, metallic, rough) in PARTS.items():
            stl = Path(tmp) / f"{part}.stl"
            openscad(part, stl)
            tris = [to_gltf(v, center) for v in read_stl(stl)]
            glb.mesh(part, tris, glb.material(part, rgba, metallic, rough))

    # The clock face on the screen: a quad just behind the bezel's front.
    screen = CAD / "screen.png"
    if screen.exists():
        tex = glb.texture(screen.read_bytes())
        mat = glb.material("screen", (1, 1, 1, 1), 0.0, 0.3, tex)
        vw, vh = scad_value_pair("disp_view")
        x0 = view_origin("x")
        z0 = view_origin("z")
        y = t - 0.6
        corners = [
            (x0, y, z0),
            (x0 + vw, y, z0),
            (x0 + vw, y, z0 + vh),
            (x0, y, z0 + vh),
        ]
        uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
        quad = [to_gltf(corners[i], center) for i in (0, 1, 2, 0, 2, 3)]
        glb.mesh("screen", quad, mat, [uv[i] for i in (0, 1, 2, 0, 2, 3)])
    glb.write(CAD / "aember-clock.glb")
    glb.write_gltf(CAD / "aember-clock.gltf")
    print("cad/aember-clock.glb, cad/aember-clock.gltf")
    return 0


def scad_value_pair(name: str) -> tuple[float, float]:
    for line in SCAD.read_text().splitlines():
        key, _, rest = line.partition("=")
        if key.strip() == name:
            inside = rest.split("[", 1)[1].split("]", 1)[0]
            a, b = (float(x) for x in inside.split(",")[:2])
            return a, b
    raise KeyError(name)


def view_origin(axis: str) -> float:
    """view_x / view_z as the .scad file computes them."""
    W, H = scad_value("W"), scad_value("H")
    pcb = scad_value_pair("disp_pcb")
    panel = scad_value_pair("disp_panel")
    off = scad_value_pair("disp_panel_off")
    view = scad_value_pair("disp_view")
    if axis == "x":
        return (W - pcb[0]) / 2 + off[0] + (panel[0] - view[0]) / 2
    return (H - pcb[1]) / 2 + off[1] + (panel[1] - view[1]) / 2


if __name__ == "__main__":
    sys.exit(main())
