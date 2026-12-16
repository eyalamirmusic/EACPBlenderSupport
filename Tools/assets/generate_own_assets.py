#!/usr/bin/env python3
"""Deterministically generate EACPBlenderSupport's own glTF 2.0 (.glb) test assets."""

import json
import math
import struct
import zlib
from pathlib import Path

ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963
UNSIGNED_SHORT = 5123
FLOAT = 5126
NEAREST = 9728
LINEAR = 9729
REPEAT = 10497
CLAMP_TO_EDGE = 33071


def encode_png_rgba(width: int, height: int, pixels: bytes) -> bytes:
    assert len(pixels) == width * height * 4

    def chunk(chunk_type: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        row_start = y * stride
        raw.extend(pixels[row_start : row_start + stride])
    compressed = zlib.compress(bytes(raw), level=9)

    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", compressed)
        + chunk(b"IEND", b"")
    )


def make_checker_png(size: int = 8) -> bytes:
    warm = (245, 165, 55, 255)
    cool = (45, 130, 225, 255)
    pixels = bytearray()
    for y in range(size):
        for x in range(size):
            pixels.extend(warm if (x + y) % 2 == 0 else cool)
    return encode_png_rgba(size, size, bytes(pixels))


def make_alpha_mask_png(size: int = 16, hole: int = 6) -> bytes:
    yellow = (240, 200, 40, 255)
    transparent = (0, 0, 0, 0)
    margin = (size - hole) // 2
    pixels = bytearray()
    for y in range(size):
        for x in range(size):
            in_hole = margin <= x < margin + hole and margin <= y < margin + hole
            pixels.extend(transparent if in_hole else yellow)
    return encode_png_rgba(size, size, bytes(pixels))


def make_cube(
    center: tuple[float, float, float] = (0.0, 0.0, 0.0),
    size: float = 1.0,
) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float]], list[tuple[float, float]], list[int]]:
    cx, cy, cz = center
    h = size * 0.5
    faces = [
        (
            (0.0, 0.0, 1.0),
            [
                (cx - h, cy - h, cz + h),
                (cx + h, cy - h, cz + h),
                (cx + h, cy + h, cz + h),
                (cx - h, cy + h, cz + h),
            ],
        ),
        (
            (0.0, 0.0, -1.0),
            [
                (cx + h, cy - h, cz - h),
                (cx - h, cy - h, cz - h),
                (cx - h, cy + h, cz - h),
                (cx + h, cy + h, cz - h),
            ],
        ),
        (
            (1.0, 0.0, 0.0),
            [
                (cx + h, cy - h, cz + h),
                (cx + h, cy - h, cz - h),
                (cx + h, cy + h, cz - h),
                (cx + h, cy + h, cz + h),
            ],
        ),
        (
            (-1.0, 0.0, 0.0),
            [
                (cx - h, cy - h, cz - h),
                (cx - h, cy - h, cz + h),
                (cx - h, cy + h, cz + h),
                (cx - h, cy + h, cz - h),
            ],
        ),
        (
            (0.0, 1.0, 0.0),
            [
                (cx - h, cy + h, cz + h),
                (cx + h, cy + h, cz + h),
                (cx + h, cy + h, cz - h),
                (cx - h, cy + h, cz - h),
            ],
        ),
        (
            (0.0, -1.0, 0.0),
            [
                (cx - h, cy - h, cz - h),
                (cx + h, cy - h, cz - h),
                (cx + h, cy - h, cz + h),
                (cx - h, cy - h, cz + h),
            ],
        ),
    ]
    face_uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]

    positions: list[tuple[float, float, float]] = []
    normals: list[tuple[float, float, float]] = []
    uvs: list[tuple[float, float]] = []
    indices: list[int] = []

    for normal, corners in faces:
        base = len(positions)
        positions.extend(corners)
        normals.extend([normal] * 4)
        uvs.extend(face_uvs)
        indices.extend([base, base + 1, base + 2, base, base + 2, base + 3])

    return positions, normals, uvs, indices


def make_quad(
    half_extent: float = 0.8,
) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float]], list[tuple[float, float]], list[int]]:
    h = half_extent
    positions = [
        (-h, -h, 0.0),
        (h, -h, 0.0),
        (h, h, 0.0),
        (-h, h, 0.0),
    ]
    normals = [(0.0, 0.0, 1.0)] * 4
    uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
    indices = [0, 1, 2, 0, 2, 3]
    return positions, normals, uvs, indices


def make_box(
    center: tuple[float, float, float],
    size: tuple[float, float, float],
) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float]], list[tuple[float, float]], list[int]]:
    positions, normals, uvs, indices = make_cube()
    cx, cy, cz = center
    sx, sy, sz = size
    placed = [(cx + x * sx, cy + y * sy, cz + z * sz) for x, y, z in positions]
    return placed, normals, uvs, indices


def make_uv_sphere(
    center: tuple[float, float, float],
    radius: float,
    segments: int = 32,
    rings: int = 16,
) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float]], list[tuple[float, float]], list[int]]:
    cx, cy, cz = center
    positions: list[tuple[float, float, float]] = []
    normals: list[tuple[float, float, float]] = []
    uvs: list[tuple[float, float]] = []
    indices: list[int] = []

    for ring in range(rings + 1):
        v = ring / rings
        polar = math.pi * v
        for segment in range(segments + 1):
            u = segment / segments
            azimuth = 2.0 * math.pi * u
            nx = math.sin(polar) * math.cos(azimuth)
            ny = math.cos(polar)
            nz = -math.sin(polar) * math.sin(azimuth)
            positions.append((cx + nx * radius, cy + ny * radius, cz + nz * radius))
            normals.append((nx, ny, nz))
            uvs.append((u, v))

    stride = segments + 1
    for ring in range(rings):
        for segment in range(segments):
            a = ring * stride + segment
            b = a + stride
            indices.extend([a, b, a + 1, a + 1, b, b + 1])

    return positions, normals, uvs, indices


def normalized(v: tuple[float, float, float]) -> tuple[float, float, float]:
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / length, v[1] / length, v[2] / length)


def cross(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def look_rotation(direction: tuple[float, float, float]) -> list[float]:
    """The unit quaternion (x, y, z, w) turning a node's -Z onto direction,
    keeping its +Y as close to world up as it can: how glTF orients cameras,
    spot lights and directional lights."""
    forward = normalized(direction)
    back = (-forward[0], -forward[1], -forward[2])
    up_hint = (0.0, 0.0, 1.0) if abs(forward[1]) > 0.99 else (0.0, 1.0, 0.0)
    right = normalized(cross(up_hint, back))
    up = cross(back, right)

    m00, m10, m20 = right
    m01, m11, m21 = up
    m02, m12, m22 = back
    trace = m00 + m11 + m22
    if trace > 0.0:
        s = math.sqrt(trace + 1.0) * 2.0
        q = ((m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25 * s)
    elif m00 > m11 and m00 > m22:
        s = math.sqrt(1.0 + m00 - m11 - m22) * 2.0
        q = (0.25 * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s)
    elif m11 > m22:
        s = math.sqrt(1.0 + m11 - m00 - m22) * 2.0
        q = ((m01 + m10) / s, 0.25 * s, (m12 + m21) / s, (m02 - m20) / s)
    else:
        s = math.sqrt(1.0 + m22 - m00 - m11) * 2.0
        q = ((m02 + m20) / s, (m12 + m21) / s, 0.25 * s, (m10 - m01) / s)

    return [round(c, 6) for c in q]


def towards(
    origin: tuple[float, float, float], target: tuple[float, float, float]
) -> tuple[float, float, float]:
    return (target[0] - origin[0], target[1] - origin[1], target[2] - origin[2])


class GlbBuilder:
    def __init__(self) -> None:
        self.bin_data = bytearray()
        self.buffer_views: list[dict] = []
        self.accessors: list[dict] = []
        self.images: list[dict] = []
        self.samplers: list[dict] = []
        self.textures: list[dict] = []
        self.materials: list[dict] = []
        self.meshes: list[dict] = []
        self.nodes: list[dict] = []
        self.cameras: list[dict] = []
        self.lights: list[dict] = []
        self.animations: list[dict] = []
        self.extensions_used: list[str] = []

    def _align4(self) -> None:
        rem = len(self.bin_data) % 4
        if rem:
            self.bin_data.extend(b"\x00" * (4 - rem))

    def add_buffer_view(self, data: bytes, target: int | None = None) -> int:
        self._align4()
        offset = len(self.bin_data)
        self.bin_data.extend(data)
        view: dict = {
            "buffer": 0,
            "byteOffset": offset,
            "byteLength": len(data),
        }
        if target is not None:
            view["target"] = target
        index = len(self.buffer_views)
        self.buffer_views.append(view)
        return index

    def add_vec3_accessor(
        self,
        values: list[tuple[float, float, float]],
        include_bounds: bool = False,
    ) -> int:
        raw = b"".join(struct.pack("<3f", x, y, z) for x, y, z in values)
        bv = self.add_buffer_view(raw, ARRAY_BUFFER)
        acc: dict = {
            "bufferView": bv,
            "componentType": FLOAT,
            "count": len(values),
            "type": "VEC3",
        }
        if include_bounds:
            acc["min"] = [
                min(v[0] for v in values),
                min(v[1] for v in values),
                min(v[2] for v in values),
            ]
            acc["max"] = [
                max(v[0] for v in values),
                max(v[1] for v in values),
                max(v[2] for v in values),
            ]
        index = len(self.accessors)
        self.accessors.append(acc)
        return index

    def add_vec2_accessor(self, values: list[tuple[float, float]]) -> int:
        raw = b"".join(struct.pack("<2f", u, v) for u, v in values)
        bv = self.add_buffer_view(raw, ARRAY_BUFFER)
        index = len(self.accessors)
        self.accessors.append(
            {
                "bufferView": bv,
                "componentType": FLOAT,
                "count": len(values),
                "type": "VEC2",
            }
        )
        return index

    def add_u16_index_accessor(self, indices: list[int]) -> int:
        raw = struct.pack(f"<{len(indices)}H", *indices)
        bv = self.add_buffer_view(raw, ELEMENT_ARRAY_BUFFER)
        index = len(self.accessors)
        self.accessors.append(
            {
                "bufferView": bv,
                "componentType": UNSIGNED_SHORT,
                "count": len(indices),
                "type": "SCALAR",
                "min": [min(indices)],
                "max": [max(indices)],
            }
        )
        return index

    def add_float_accessor(self, values: list[float], type_name: str, width: int) -> int:
        """Animation data: a bufferView with no target, SCALAR inputs with
        the min and max glTF asks of a sampler's input."""
        raw = struct.pack(f"<{len(values)}f", *values)
        bv = self.add_buffer_view(raw)
        acc: dict = {
            "bufferView": bv,
            "componentType": FLOAT,
            "count": len(values) // width,
            "type": type_name,
        }
        if type_name == "SCALAR":
            acc["min"] = [min(values)]
            acc["max"] = [max(values)]
        index = len(self.accessors)
        self.accessors.append(acc)
        return index

    def add_mesh_node(
        self,
        name: str,
        geometry: tuple,
        material_index: int,
        rotation: list[float] | None = None,
    ) -> int:
        prim = self.add_primitive(*geometry, material_index=material_index)
        mesh_index = len(self.meshes)
        self.meshes.append({"name": name + "Mesh", "primitives": [prim]})
        node: dict = {"name": name, "mesh": mesh_index}
        if rotation is not None:
            node["rotation"] = rotation
        self.nodes.append(node)
        return len(self.nodes) - 1

    def add_light_node(
        self,
        name: str,
        light: dict,
        translation: tuple[float, float, float] | None = None,
        direction: tuple[float, float, float] | None = None,
    ) -> int:
        if "KHR_lights_punctual" not in self.extensions_used:
            self.extensions_used.append("KHR_lights_punctual")
        light_index = len(self.lights)
        self.lights.append(dict(light, name=name))
        node: dict = {"name": name, "extensions": {"KHR_lights_punctual": {"light": light_index}}}
        if translation is not None:
            node["translation"] = list(translation)
        if direction is not None:
            node["rotation"] = look_rotation(direction)
        self.nodes.append(node)
        return len(self.nodes) - 1

    def add_png_texture(
        self,
        name: str,
        png_bytes: bytes,
        mag_filter: int = NEAREST,
        min_filter: int = NEAREST,
        wrap_s: int = REPEAT,
        wrap_t: int = REPEAT,
    ) -> int:
        bv = self.add_buffer_view(png_bytes)
        image_index = len(self.images)
        self.images.append({"name": name, "bufferView": bv, "mimeType": "image/png"})
        sampler_index = len(self.samplers)
        self.samplers.append(
            {
                "magFilter": mag_filter,
                "minFilter": min_filter,
                "wrapS": wrap_s,
                "wrapT": wrap_t,
            }
        )
        texture_index = len(self.textures)
        self.textures.append({"sampler": sampler_index, "source": image_index})
        return texture_index

    def add_primitive(
        self,
        positions: list[tuple[float, float, float]],
        normals: list[tuple[float, float, float]],
        uvs: list[tuple[float, float]],
        indices: list[int],
        material_index: int,
    ) -> dict:
        pos_acc = self.add_vec3_accessor(positions, include_bounds=True)
        nrm_acc = self.add_vec3_accessor(normals, include_bounds=False)
        uv_acc = self.add_vec2_accessor(uvs)
        idx_acc = self.add_u16_index_accessor(indices)
        return {
            "attributes": {
                "POSITION": pos_acc,
                "NORMAL": nrm_acc,
                "TEXCOORD_0": uv_acc,
            },
            "indices": idx_acc,
            "material": material_index,
        }

    def build_glb(self) -> bytes:
        self._align4()
        bin_bytes = bytes(self.bin_data)

        doc: dict = {
            "asset": {
                "version": "2.0",
                "generator": "EACPBlenderSupport generate_own_assets.py",
            },
            "scene": 0,
            "scenes": [{"nodes": list(range(len(self.nodes)))}],
            "nodes": self.nodes,
            "meshes": self.meshes,
            "materials": self.materials,
        }
        if self.textures:
            doc["textures"] = self.textures
        if self.images:
            doc["images"] = self.images
        if self.samplers:
            doc["samplers"] = self.samplers
        if self.cameras:
            doc["cameras"] = self.cameras
        if self.animations:
            doc["animations"] = self.animations
        if self.lights:
            doc["extensions"] = {"KHR_lights_punctual": {"lights": self.lights}}
        if self.extensions_used:
            doc["extensionsUsed"] = self.extensions_used
        doc["accessors"] = self.accessors
        doc["bufferViews"] = self.buffer_views
        doc["buffers"] = [{"byteLength": len(bin_bytes)}]

        json_bytes = json.dumps(doc, separators=(",", ":")).encode("utf-8")
        json_pad = (4 - (len(json_bytes) % 4)) % 4
        json_chunk = json_bytes + (b" " * json_pad)

        total_length = 12 + 8 + len(json_chunk) + 8 + len(bin_bytes)
        header = struct.pack("<4sII", b"glTF", 2, total_length)
        json_header = struct.pack("<I4s", len(json_chunk), b"JSON")
        bin_header = struct.pack("<I4s", len(bin_bytes), b"BIN\x00")
        return header + json_header + json_chunk + bin_header + bin_bytes


def build_checker_cube() -> bytes:
    builder = GlbBuilder()
    tex_idx = builder.add_png_texture("Checker8x8", make_checker_png(8))
    builder.materials.append(
        {
            "name": "CheckerMaterial",
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": tex_idx},
                "metallicFactor": 0.0,
                "roughnessFactor": 0.7,
            },
        }
    )
    prim = builder.add_primitive(*make_cube(), material_index=0)
    builder.meshes.append({"name": "CheckerCubeMesh", "primitives": [prim]})
    builder.nodes.append({"name": "CheckerCube", "mesh": 0})
    return builder.build_glb()


def build_mirrored_node() -> bytes:
    builder = GlbBuilder()
    builder.materials.append(
        {
            "name": "MirroredGreen",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.2, 0.85, 0.3, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.6,
            },
        }
    )
    prim = builder.add_primitive(*make_cube(), material_index=0)
    builder.meshes.append({"name": "MirroredCubeMesh", "primitives": [prim]})
    builder.nodes.append(
        {
            "name": "MirroredRoot",
            "mesh": 0,
            "scale": [-1.0, 1.0, 1.0],
        }
    )
    return builder.build_glb()


def build_multi_material() -> bytes:
    builder = GlbBuilder()
    builder.materials.append(
        {
            "name": "LeftRed",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.9, 0.15, 0.15, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.5,
            },
        }
    )
    builder.materials.append(
        {
            "name": "RightBlue",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.15, 0.25, 0.9, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.5,
            },
        }
    )
    left_prim = builder.add_primitive(
        *make_cube(center=(-0.7, 0.0, 0.0), size=1.0),
        material_index=0,
    )
    right_prim = builder.add_primitive(
        *make_cube(center=(0.7, 0.0, 0.0), size=1.0),
        material_index=1,
    )
    builder.meshes.append(
        {
            "name": "MultiMaterialMesh",
            "primitives": [left_prim, right_prim],
        }
    )
    builder.nodes.append({"name": "MultiMaterialRoot", "mesh": 0})
    return builder.build_glb()


def build_alpha_mask_and_blend() -> bytes:
    builder = GlbBuilder()
    tex_idx = builder.add_png_texture(
        "AlphaMask16x16",
        make_alpha_mask_png(16, 6),
        mag_filter=NEAREST,
        min_filter=NEAREST,
        wrap_s=CLAMP_TO_EDGE,
        wrap_t=CLAMP_TO_EDGE,
    )
    builder.materials.append(
        {
            "name": "AlphaMaskMaterial",
            "alphaMode": "MASK",
            "alphaCutoff": 0.5,
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": tex_idx},
                "metallicFactor": 0.0,
                "roughnessFactor": 0.6,
            },
        }
    )
    prim = builder.add_primitive(*make_quad(0.8), material_index=0)
    builder.meshes.append({"name": "AlphaMaskQuadMesh", "primitives": [prim]})
    builder.nodes.append({"name": "AlphaMaskQuad", "mesh": 0})
    return builder.build_glb()


def build_double_sided() -> bytes:
    builder = GlbBuilder()
    builder.materials.append(
        {
            "name": "DoubleSidedCyan",
            "doubleSided": True,
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.15, 0.85, 0.9, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.5,
            },
        }
    )
    prim = builder.add_primitive(*make_quad(0.8), material_index=0)
    builder.meshes.append({"name": "DoubleSidedQuadMesh", "primitives": [prim]})
    builder.nodes.append({"name": "DoubleSidedQuad", "mesh": 0})
    return builder.build_glb()


def lit_room_material(
    builder: GlbBuilder,
    name: str,
    colour: tuple[float, float, float],
    roughness: float,
    metallic: float = 0.0,
    emissive: tuple[float, float, float] | None = None,
    emissive_strength: float | None = None,
) -> int:
    material: dict = {
        "name": name,
        "pbrMetallicRoughness": {
            "baseColorFactor": [colour[0], colour[1], colour[2], 1.0],
            "metallicFactor": metallic,
            "roughnessFactor": roughness,
        },
    }
    if emissive is not None:
        material["emissiveFactor"] = list(emissive)
    if emissive_strength is not None:
        material["extensions"] = {
            "KHR_materials_emissive_strength": {"emissiveStrength": emissive_strength}
        }
        if "KHR_materials_emissive_strength" not in builder.extensions_used:
            builder.extensions_used.append("KHR_materials_emissive_strength")
    builder.materials.append(material)
    return len(builder.materials) - 1


# The LitScene room: an 8 m square floor with a back and a left wall, a table
# with a brass ball and a red block on it, a pillar, a crate and an emissive
# panel on the back wall. The right and front sides are open, so the sun comes
# in low across the room. A warm point lamp hangs by the left wall, a cool spot
# light aims at the table, and the camera flies around the room in 8 s.
LIT_ROOM_TABLE = (0.4, 0.79, -1.0)
LIT_ROOM_CAMERA_KEYS = [
    (0.0, (3.2, 1.8, 4.2), (0.0, 0.9, -1.5)),
    (2.0, (0.0, 1.5, 3.6), (0.0, 0.9, -2.0)),
    (4.0, (-2.6, 1.7, 2.6), (0.5, 0.8, -1.5)),
    (6.0, (1.0, 2.6, 2.4), (0.0, 0.5, -1.5)),
    (8.0, (3.2, 1.8, 4.2), (0.0, 0.9, -1.5)),
]


def build_lit_room() -> bytes:
    builder = GlbBuilder()
    floor = lit_room_material(builder, "Floor", (0.62, 0.56, 0.5), 0.85)
    back_wall = lit_room_material(builder, "BackWall", (0.78, 0.78, 0.82), 0.9)
    left_wall = lit_room_material(builder, "LeftWall", (0.78, 0.52, 0.42), 0.9)
    wood = lit_room_material(builder, "Wood", (0.45, 0.28, 0.16), 0.6)
    brass = lit_room_material(builder, "Brass", (0.95, 0.8, 0.55), 0.3, metallic=1.0)
    red = lit_room_material(builder, "Red", (0.8, 0.12, 0.1), 0.5)
    plaster = lit_room_material(builder, "Plaster", (0.85, 0.85, 0.82), 0.8)
    green = lit_room_material(builder, "Crate", (0.3, 0.55, 0.35), 0.7)
    lamp = lit_room_material(
        builder,
        "LampPanel",
        (0.05, 0.05, 0.05),
        0.5,
        emissive=(1.0, 0.85, 0.6),
        emissive_strength=4.0,
    )

    tx, ty, tz = LIT_ROOM_TABLE
    builder.add_mesh_node("Floor", make_box((0.0, -0.05, 0.0), (8.0, 0.1, 8.0)), floor)
    builder.add_mesh_node("BackWall", make_box((0.0, 1.5, -4.05), (8.0, 3.0, 0.1)), back_wall)
    builder.add_mesh_node("LeftWall", make_box((-4.05, 1.5, 0.0), (0.1, 3.0, 8.2)), left_wall)
    builder.add_mesh_node("TableTop", make_box((tx, ty - 0.03, tz), (1.6, 0.06, 0.9)), wood)
    for index, (dx, dz) in enumerate([(-0.72, -0.38), (0.72, -0.38), (-0.72, 0.38), (0.72, 0.38)]):
        builder.add_mesh_node(
            f"TableLeg{index + 1}",
            make_box((tx + dx, 0.365, tz + dz), (0.07, 0.73, 0.07)),
            wood,
        )
    builder.add_mesh_node("BrassBall", make_uv_sphere((tx - 0.25, ty + 0.3, tz), 0.3), brass)
    builder.add_mesh_node("RedBlock", make_box((tx + 0.45, ty + 0.15, tz + 0.15), (0.3, 0.3, 0.3)), red)
    builder.add_mesh_node("Pillar", make_box((-2.4, 1.1, -2.6), (0.45, 2.2, 0.45)), plaster)
    crate_turn = math.radians(30.0) * 0.5
    builder.add_mesh_node(
        "Crate",
        make_box((0.0, 0.35, 0.0), (0.7, 0.7, 0.7)),
        green,
        rotation=[0.0, round(math.sin(crate_turn), 6), 0.0, round(math.cos(crate_turn), 6)],
    )
    builder.nodes[-1]["translation"] = [2.0, 0.0, 1.0]
    builder.add_mesh_node("LampPanel", make_box((1.6, 2.2, -3.98), (1.2, 0.35, 0.04)), lamp)

    builder.add_light_node(
        "Sun",
        {"type": "directional", "color": [1.0, 0.93, 0.82], "intensity": 4.0},
        direction=(-0.45, -0.75, -0.5),
    )
    builder.add_light_node(
        "WarmLamp",
        {"type": "point", "color": [1.0, 0.7, 0.4], "intensity": 10.0},
        translation=(-2.3, 2.3, 0.6),
    )
    spot_position = (2.2, 2.9, 0.2)
    builder.add_light_node(
        "TableSpot",
        {
            "type": "spot",
            "color": [0.65, 0.8, 1.0],
            "intensity": 25.0,
            "spot": {"innerConeAngle": 0.3, "outerConeAngle": 0.45},
        },
        translation=spot_position,
        direction=towards(spot_position, (tx, ty, tz)),
    )

    builder.cameras.append(
        {
            "name": "FlyThrough",
            "type": "perspective",
            "perspective": {"yfov": 0.9, "znear": 0.05, "zfar": 50.0},
        }
    )
    first_time, first_eye, first_target = LIT_ROOM_CAMERA_KEYS[0]
    camera_node = len(builder.nodes)
    builder.nodes.append(
        {
            "name": "FlyThroughCamera",
            "camera": 0,
            "translation": list(first_eye),
            "rotation": look_rotation(towards(first_eye, first_target)),
        }
    )

    times = [key[0] for key in LIT_ROOM_CAMERA_KEYS]
    translations: list[float] = []
    rotations: list[float] = []
    previous: list[float] | None = None
    for _, eye, target in LIT_ROOM_CAMERA_KEYS:
        translations.extend(eye)
        rotation = look_rotation(towards(eye, target))
        if previous is not None and sum(a * b for a, b in zip(previous, rotation)) < 0.0:
            rotation = [-c for c in rotation]
        rotations.extend(rotation)
        previous = rotation

    time_accessor = builder.add_float_accessor(times, "SCALAR", 1)
    translation_accessor = builder.add_float_accessor(translations, "VEC3", 3)
    rotation_accessor = builder.add_float_accessor(rotations, "VEC4", 4)
    builder.animations.append(
        {
            "name": "FlyThrough",
            "samplers": [
                {"input": time_accessor, "output": translation_accessor, "interpolation": "LINEAR"},
                {"input": time_accessor, "output": rotation_accessor, "interpolation": "LINEAR"},
            ],
            "channels": [
                {"sampler": 0, "target": {"node": camera_node, "path": "translation"}},
                {"sampler": 1, "target": {"node": camera_node, "path": "rotation"}},
            ],
        }
    )
    return builder.build_glb()


def main() -> None:
    repo_root = Path(__file__).resolve().parents[2]
    assets_dir = repo_root / "Assets"
    assets_dir.mkdir(parents=True, exist_ok=True)

    generators = {
        "CheckerCube.glb": build_checker_cube,
        "MirroredNode.glb": build_mirrored_node,
        "MultiMaterial.glb": build_multi_material,
        "AlphaMaskAndBlend.glb": build_alpha_mask_and_blend,
        "DoubleSided.glb": build_double_sided,
        "LitRoom.glb": build_lit_room,
    }

    for filename, build_fn in generators.items():
        output_path = assets_dir / filename
        data = build_fn()
        output_path.write_bytes(data)
        print(f"Wrote {output_path} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
