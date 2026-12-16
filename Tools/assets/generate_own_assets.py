#!/usr/bin/env python3
"""Deterministically generate EACPBlenderSupport's own glTF 2.0 (.glb) test assets."""

import json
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
    }

    for filename, build_fn in generators.items():
        output_path = assets_dir / filename
        data = build_fn()
        output_path.write_bytes(data)
        print(f"Wrote {output_path} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
