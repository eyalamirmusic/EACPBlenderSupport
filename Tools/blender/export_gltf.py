import argparse
import contextlib
import json
import re
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

import bpy
import numpy as np


@dataclass
class CompactExport:
    """What the .glb carries and how small it is packed. The defaults are the
    pinned full export: float32, with tangents, every UV and vertex colour."""

    tangents: bool = True
    texture_coordinates: bool = True
    vertex_colours: bool = True

    # KHR_mesh_quantization: integer positions on a grid per mesh (the node
    # showing the mesh gains a child that scales them back), 8 or 16-bit
    # normals and tangents, 16-bit UVs and colours where they lie in 0 to 1.
    quantize: bool = False
    position_bits: int = 16
    normal_bits: int = 8

    # EXT_meshopt_compression. With quantize the quantised buffers are packed
    # by Blender's meshoptimizer here; without, Blender's exporter packs the
    # floats itself.
    meshopt: bool = False

COLLISION_COLLECTION = "collision"
COLLISION_PROPERTY = "collision"
COLLISION_COLLECTION_DEFAULT = "mesh"

# Levels of detail. An object named <Name>_LOD1, <Name>_LOD2, ... is a coarser
# stand-in for the object <Name> (or <Name>_LOD0): the .glb keeps it out of the
# scene and lists it in <Name>'s MSFT_lod extension, finest first. Levels can
# also be generated: an object's "eacp_lod_ratios" custom property (a list, or
# text such as "0.5, 0.25") or --lod-ratios exports a Decimate copy of it per
# ratio. An object's "eacp_lod_screen_coverage" custom property is its level's
# MSFT_screencoverage threshold, written when every level of a chain has one.
LEVEL_NAME_PATTERN = re.compile(r"^(?P<base>.+)_LOD(?P<level>\d+)$")
LOD_RATIOS_PROPERTY = "eacp_lod_ratios"
SCREEN_COVERAGE_PROPERTY = "eacp_lod_screen_coverage"
LOD_EXTENSION = "MSFT_lod"
SCREEN_COVERAGE_EXTRA = "MSFT_screencoverage"


def parse_lod_ratios(text: str) -> list[float]:
    ratios = [float(part) for part in str(text).replace(",", " ").split()]

    for ratio in ratios:
        if not 0.0 < ratio < 1.0:
            raise ValueError(f"Level of detail ratios lie between 0 and 1: {ratio}")

    return ratios


def parse_args(argv: list[str]) -> argparse.Namespace:
    if "--" not in argv:
        raise SystemExit(
            "Usage: blender -b in.blend --python Tools/blender/export_gltf.py -- "
            "out.glb [--selected-only] [--lod-ratios 0.5,0.25] [--no-tangents] "
            "[--no-uvs] [--no-vertex-colours] [--quantize] [--meshopt]"
        )

    script_args = argv[argv.index("--") + 1 :]
    parser = argparse.ArgumentParser(
        description="Export a Blender scene to glTF 2.0 binary (.glb) with pinned settings."
    )
    parser.add_argument("output", type=Path, help="Output .glb file path.")
    parser.add_argument(
        "--selected-only",
        action="store_true",
        help="Export only selected objects.",
    )
    parser.add_argument(
        "--lod-ratios",
        type=parse_lod_ratios,
        default=[],
        help="Generate a Decimate level of detail per ratio, such as 0.5,0.25, "
        "for every mesh object without levels of its own.",
    )
    parser.add_argument(
        "--provenance-file",
        type=Path,
        default=None,
        help="JSON object to record as asset.extras.eacpProvenance.",
    )
    add_compact_export_args(parser)
    return parser.parse_args(script_args)


def objects_in_collision_collections() -> list:
    found = []

    for collection in bpy.data.collections:
        if collection.name.lower() == COLLISION_COLLECTION:
            found.extend(obj for obj in collection.all_objects if obj not in found)

    return found


@contextlib.contextmanager
def collision_collection_properties():
    # Objects in a collection named "Collision" export with collision =
    # "mesh" unless they say otherwise. The property is only there while the
    # export runs, so a live-link export never changes the user's file.
    marked = []

    for obj in objects_in_collision_collections():
        if COLLISION_PROPERTY not in obj.keys() and obj.library is None:
            obj[COLLISION_PROPERTY] = COLLISION_COLLECTION_DEFAULT
            marked.append(obj)

    try:
        yield
    finally:
        for obj in marked:
            del obj[COLLISION_PROPERTY]


def is_collision_object(obj: bpy.types.Object) -> bool:
    return COLLISION_PROPERTY in obj.keys()


def export_glb(
    output_path: Path,
    selected_only: bool,
    lod_ratios: list[float] | None = None,
    compact: CompactExport | None = None,
) -> None:
    with collision_collection_properties():
        export_glb_with_pinned_settings(
            output_path, selected_only, lod_ratios, compact or CompactExport()
        )


def export_glb_with_pinned_settings(
    output_path: Path,
    selected_only: bool,
    lod_ratios: list[float] | None,
    compact: CompactExport,
) -> None:
    resolved = output_path.resolve()
    resolved.parent.mkdir(parents=True, exist_ok=True)
    generated_levels = add_generated_levels(lod_ratios or [])

    try:
        export_scene(resolved, selected_only, compact)
    finally:
        remove_objects(generated_levels)

    record_blender_version(resolved)
    link_levels_of_detail(resolved, gather_screen_coverages())
    compact_glb(resolved, compact)


def export_scene(resolved: Path, selected_only: bool, compact: CompactExport) -> None:
    bpy.ops.export_scene.gltf(
        filepath=str(resolved),
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_draco_mesh_compression_enable=False,
        export_image_format="AUTO",
        export_lights=True,
        # Standard (physically based) units: lux for sun lamps, candela for
        # point and spot lamps, which is what the renderer assumes.
        export_import_convert_lighting_mode="SPEC",
        export_cameras=True,
        export_animations=True,
        export_morph=True,
        # Custom properties as glTF extras: game data, markers and collision.
        export_extras=True,
        use_selection=selected_only,
        **compact_exporter_settings(compact),
    )


def record_blender_version(glb_path: Path) -> None:
    # The exporter's defaults drift between Blender versions, so every .glb
    # says which Blender wrote it: asset.extras.blenderVersion.
    document, rest = read_glb_document(glb_path)
    extras = document["asset"].setdefault("extras", {})
    extras["blenderVersion"] = bpy.app.version_string
    write_glb_document(glb_path, document, rest)


def record_provenance(glb_path: Path, provenance_path: Path) -> None:
    # blender_export_assets (CMake/BlenderExport.cmake) hashes the source, the
    # files it depends on and this script, and passes them here, so a stale
    # committed .glb can be found without Blender: asset.extras.eacpProvenance.
    provenance = json.loads(provenance_path.read_text(encoding="utf-8"))
    provenance["blenderVersion"] = bpy.app.version_string

    document, rest = read_glb_document(glb_path)
    extras = document["asset"].setdefault("extras", {})
    extras["eacpProvenance"] = provenance
    write_glb_document(glb_path, document, rest)


def level_of(name: str) -> tuple[str, int] | None:
    match = LEVEL_NAME_PATTERN.match(name)

    if not match:
        return None

    return match.group("base"), int(match.group("level"))


def object_lod_ratios(obj: bpy.types.Object, default: list[float]) -> list[float]:
    value = obj.get(LOD_RATIOS_PROPERTY)

    if value is None:
        return default

    if isinstance(value, str):
        return parse_lod_ratios(value)

    return parse_lod_ratios(" ".join(str(ratio) for ratio in value))


def can_decimate(obj: bpy.types.Object) -> bool:
    # The glTF exporter cannot apply modifiers to a mesh with shape keys.
    return obj.type == "MESH" and obj.data.shape_keys is None


def add_generated_levels(default_ratios: list[float]) -> list[bpy.types.Object]:
    objects = list(bpy.context.scene.objects)
    authored_bases = set()

    for obj in objects:
        if level := level_of(obj.name):
            authored_bases.add(level[0])

    added = []

    for obj in objects:
        if level_of(obj.name) or obj.name in authored_bases or not can_decimate(obj):
            continue

        # Collision needs its one exact shape, never coarser stand-ins.
        if is_collision_object(obj):
            continue

        for number, ratio in enumerate(object_lod_ratios(obj, default_ratios), 1):
            added.append(add_decimated_copy(obj, number, ratio))

    return added


def add_decimated_copy(
    obj: bpy.types.Object, number: int, ratio: float
) -> bpy.types.Object:
    copy = obj.copy()
    copy.name = f"{obj.name}_LOD{number}"

    for collection in obj.users_collection:
        collection.objects.link(copy)

    decimate = copy.modifiers.new("eacp level of detail", "DECIMATE")
    decimate.ratio = ratio

    if SCREEN_COVERAGE_PROPERTY in copy:
        del copy[SCREEN_COVERAGE_PROPERTY]

    copy.select_set(obj.select_get())
    return copy


def remove_objects(objects: list[bpy.types.Object]) -> None:
    for obj in objects:
        bpy.data.objects.remove(obj, do_unlink=True)


def gather_screen_coverages() -> dict[str, float]:
    return {
        obj.name: float(obj[SCREEN_COVERAGE_PROPERTY])
        for obj in bpy.data.objects
        if SCREEN_COVERAGE_PROPERTY in obj
    }


# Compact export: what the exporter leaves out, then quantisation and meshopt
# compression rewritten into the .glb it wrote. Normals are always Blender's
# corner normals, so flat faces, sharp edges, custom normals and the Smooth by
# Angle modifier (applied with the other modifiers) export as they shade.


def add_compact_export_args(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--no-tangents", action="store_true", help="Leave out TANGENT.")
    parser.add_argument(
        "--no-uvs", action="store_true", help="Leave out every TEXCOORD_n."
    )
    parser.add_argument(
        "--no-vertex-colours", action="store_true", help="Leave out every COLOR_n."
    )
    parser.add_argument(
        "--quantize",
        action="store_true",
        help="Store vertex attributes as integers (KHR_mesh_quantization).",
    )
    parser.add_argument(
        "--position-bits",
        type=int,
        default=CompactExport.position_bits,
        choices=range(8, 17),
        metavar="{8..16}",
        help="Bits per quantised position component (default %(default)s).",
    )
    parser.add_argument(
        "--normal-bits",
        type=int,
        default=CompactExport.normal_bits,
        choices=(8, 16),
        help="Bits per quantised normal and tangent component (default %(default)s).",
    )
    parser.add_argument(
        "--meshopt",
        action="store_true",
        help="Compress mesh data (EXT_meshopt_compression).",
    )


def compact_export_from_args(args: argparse.Namespace) -> CompactExport:
    return CompactExport(
        tangents=not args.no_tangents,
        texture_coordinates=not args.no_uvs,
        vertex_colours=not args.no_vertex_colours,
        quantize=args.quantize,
        position_bits=args.position_bits,
        normal_bits=args.normal_bits,
        meshopt=args.meshopt,
    )


def exporter_has_setting(name: str) -> bool:
    return name in bpy.ops.export_scene.gltf.get_rna_type().properties.keys()


def compact_exporter_settings(compact: CompactExport) -> dict:
    settings = {
        "export_normals": True,
        "export_tangents": compact.tangents,
        "export_texcoords": compact.texture_coordinates,
    }

    if not compact.vertex_colours:
        if exporter_has_setting("export_vertex_color"):
            settings["export_vertex_color"] = "NONE"
        else:
            settings["export_colors"] = False

    if compact.meshopt and not compact.quantize:
        if not exporter_has_setting("export_meshopt_compression_enable"):
            raise RuntimeError(
                f"Blender {bpy.app.version_string}'s glTF exporter has no meshopt "
                "compression: export without --meshopt"
            )
        settings["export_meshopt_compression_enable"] = True
        settings["export_meshopt_extension"] = MESHOPT

    return settings


def compact_glb(glb_path: Path, compact: CompactExport) -> None:
    if not compact.quantize:
        return

    document, rest = read_glb_document(glb_path)
    packer = GlbPacker(document, binary_chunk_of(rest), compact)
    packer.quantize_meshes()
    encoder = MeshoptEncoder() if compact.meshopt else None
    binary = packer.pack(encoder)
    write_glb_document(glb_path, document, as_binary_chunk(binary))


def binary_chunk_of(rest: bytes) -> bytes:
    if len(rest) < 8:
        return b""

    length, chunk_type = struct.unpack_from("<I4s", rest, 0)
    return rest[8 : 8 + length] if chunk_type == b"BIN\0" else b""


def as_binary_chunk(binary: bytes) -> bytes:
    if not binary:
        return b""

    binary += b"\0" * (-len(binary) % 4)
    return struct.pack("<I4s", len(binary), b"BIN\0") + binary


def read_glb_document(glb_path: Path) -> tuple[dict, bytes]:
    data = glb_path.read_bytes()
    magic, _, _ = struct.unpack_from("<4sII", data, 0)
    json_length, json_type = struct.unpack_from("<I4s", data, 12)

    if magic != b"glTF" or json_type != b"JSON":
        raise RuntimeError(f"{glb_path} is not a binary glTF file")

    return json.loads(data[20 : 20 + json_length]), data[20 + json_length :]


def write_glb_document(glb_path: Path, document: dict, rest: bytes) -> None:
    chunk = json.dumps(document, separators=(",", ":")).encode()
    chunk += b" " * (-len(chunk) % 4)
    total = 12 + 8 + len(chunk) + len(rest)

    glb_path.write_bytes(
        struct.pack("<4sII", b"glTF", 2, total)
        + struct.pack("<I4s", len(chunk), b"JSON")
        + chunk
        + rest
    )


def find_level_chains(nodes: list[dict]) -> dict[int, list[int]]:
    index_by_name = {node.get("name"): index for index, node in enumerate(nodes)}
    levels_by_base: dict[int, list[tuple[int, int]]] = {}

    for index, node in enumerate(nodes):
        level = level_of(node.get("name", ""))

        if not level or level[1] == 0:
            continue

        base_name, number = level
        base = index_by_name.get(base_name, index_by_name.get(f"{base_name}_LOD0"))

        if base is None:
            print(f"Level of detail {node['name']} has no {base_name} to stand in for")
            continue

        levels_by_base.setdefault(base, []).append((number, index))

    return {
        base: [index for _, index in sorted(levels)]
        for base, levels in levels_by_base.items()
    }


def screen_coverages_for(
    names: list[str], coverages: dict[str, float]
) -> list[float] | None:
    if all(name in coverages for name in names):
        return [coverages[name] for name in names]

    if any(name in coverages for name in names):
        print(f"Ignored {SCREEN_COVERAGE_PROPERTY}: not on every level of {names[0]}")

    return None


def take_out_of_scene(document: dict, level_nodes: set[int]) -> None:
    for scene in document.get("scenes", []):
        scene["nodes"] = [n for n in scene.get("nodes", []) if n not in level_nodes]

    for node in document["nodes"]:
        if "children" in node:
            node["children"] = [n for n in node["children"] if n not in level_nodes]

            if not node["children"]:
                del node["children"]


def link_levels_of_detail(glb_path: Path, coverages: dict[str, float]) -> None:
    document, rest = read_glb_document(glb_path)
    nodes = document.get("nodes", [])
    chains = find_level_chains(nodes)

    if not chains:
        return

    for base, levels in chains.items():
        node = nodes[base]
        node.setdefault("extensions", {})[LOD_EXTENSION] = {"ids": levels}
        names = [nodes[index].get("name", "") for index in [base, *levels]]

        if thresholds := screen_coverages_for(names, coverages):
            node.setdefault("extras", {})[SCREEN_COVERAGE_EXTRA] = thresholds

    take_out_of_scene(document, {index for levels in chains.values() for index in levels})
    used = document.setdefault("extensionsUsed", [])

    if LOD_EXTENSION not in used:
        used.append(LOD_EXTENSION)

    write_glb_document(glb_path, document, rest)


FLOAT = 5126
BYTE, UNSIGNED_BYTE, SHORT, UNSIGNED_SHORT, UNSIGNED_INT = 5120, 5121, 5122, 5123, 5125
ARRAY_BUFFER = 34962
TRIANGLES = 4
COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT2": 4, "MAT3": 9, "MAT4": 16}
NUMPY_TYPES = {
    BYTE: np.int8,
    UNSIGNED_BYTE: np.uint8,
    SHORT: np.int16,
    UNSIGNED_SHORT: np.uint16,
    UNSIGNED_INT: np.uint32,
    FLOAT: np.float32,
}
MESHOPT = "EXT_meshopt_compression"
QUANTIZATION = "KHR_mesh_quantization"
INSTANCING = "EXT_mesh_gpu_instancing"
DEQUANTIZING_NODE_EXTRA = "eacpDequantizesParentMesh"


@dataclass
class ViewContents:
    """A buffer view's bytes and, where meshopt can take it whole, how."""

    data: bytes
    stride: int = 0
    count: int = 0
    mode: str = ""
    filter: str = ""

    # For the octahedral filter: the unit vectors, float x, y, z, w.
    unit_vectors: np.ndarray | None = None


def element_size(accessor: dict) -> int:
    component = np.dtype(NUMPY_TYPES[accessor["componentType"]]).itemsize
    return COMPONENTS[accessor["type"]] * component


def padded_rows(values: np.ndarray, stride: int) -> np.ndarray:
    # Vertex attributes start on 4-byte boundaries, so a vec3 of bytes
    # takes 4 and a vec3 of shorts 8.
    columns = stride // values.dtype.itemsize
    rows = np.zeros((len(values), columns), dtype=values.dtype)
    rows[:, : values.shape[1]] = values
    return rows


class GlbPacker:
    def __init__(self, document: dict, binary: bytes, compact: CompactExport):
        if MESHOPT in document.get("extensionsUsed", []):
            raise RuntimeError("The .glb is already meshopt compressed")
        if len(document.get("buffers", [])) > 1:
            raise RuntimeError("Only a .glb with a single buffer can be quantised")

        self.document = document
        self.binary = binary
        self.compact = compact
        self.rewritten: dict[int, ViewContents] = {}

    def accessor(self, index: int) -> dict:
        return self.document["accessors"][index]

    def read_floats(self, index: int) -> np.ndarray | None:
        accessor = self.accessor(index)

        if accessor["componentType"] != FLOAT or "sparse" in accessor:
            return None
        if "bufferView" not in accessor:
            return None

        view = self.document["bufferViews"][accessor["bufferView"]]
        width = COMPONENTS[accessor["type"]]
        stride = view.get("byteStride", width * 4)
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        values = np.ndarray(
            shape=(accessor["count"], width),
            dtype=np.float32,
            buffer=self.binary,
            offset=start,
            strides=(stride, 4),
        )
        return np.array(values)

    def rewrite(self, index: int, values: np.ndarray, normalized: bool,
                stride: int, unit_vectors: np.ndarray | None = None) -> None:
        component_types = {np.int8: BYTE, np.int16: SHORT, np.uint16: UNSIGNED_SHORT}
        accessor = self.accessor(index)
        accessor["componentType"] = component_types[values.dtype.type]
        accessor.pop("byteOffset", None)
        accessor.pop("min", None)
        accessor.pop("max", None)

        if normalized:
            accessor["normalized"] = True
        else:
            accessor["min"] = values.min(axis=0).tolist()
            accessor["max"] = values.max(axis=0).tolist()

        self.rewritten[index] = ViewContents(
            data=padded_rows(values, stride).tobytes(),
            stride=stride,
            count=len(values),
            mode="ATTRIBUTES",
            filter="OCTAHEDRAL" if unit_vectors is not None else "",
            unit_vectors=unit_vectors,
        )

    def is_collision_mesh(self, mesh_index: int) -> bool:
        return any(
            COLLISION_PROPERTY in node.get("extras", {})
            for node in self.nodes_showing(mesh_index)
        )

    def collision_mesh_accessors(self) -> set[int]:
        # Collision shapes go through untouched, bit for bit: a game builds
        # its physics from them.
        found = set()
        for mesh_index, mesh in enumerate(self.document.get("meshes", [])):
            if not self.is_collision_mesh(mesh_index):
                continue
            for primitive in mesh["primitives"]:
                found.update(primitive["attributes"].values())
                if "indices" in primitive:
                    found.add(primitive["indices"])
        return found

    def quantize_meshes(self) -> None:
        for mesh_index, mesh in enumerate(self.document.get("meshes", [])):
            if self.is_collision_mesh(mesh_index):
                continue

            self.quantize_positions(mesh_index, mesh)

            for primitive in mesh["primitives"]:
                for name, index in primitive["attributes"].items():
                    if index in self.rewritten:
                        continue
                    if name in ("NORMAL", "TANGENT"):
                        self.quantize_directions(index)
                    elif name.startswith(("TEXCOORD_", "COLOR_")):
                        self.quantize_unit_range(index)

        if self.rewritten:
            self.declare(QUANTIZATION)

    def nodes_showing(self, mesh_index: int) -> list[dict]:
        nodes = self.document.get("nodes", [])
        return [node for node in nodes if node.get("mesh") == mesh_index]

    def is_read_by_another_mesh(self, mesh_index: int, positions: set) -> bool:
        for other_index, other in enumerate(self.document.get("meshes", [])):
            if other_index != mesh_index and any(
                p["attributes"].get("POSITION") in positions for p in other["primitives"]
            ):
                return True
        return False

    def is_in_level_of_detail_chain(self, node: dict) -> bool:
        if LOD_EXTENSION in node.get("extensions", {}):
            return True

        nodes = self.document["nodes"]
        index = next(i for i, candidate in enumerate(nodes) if candidate is node)
        return any(
            index in other.get("extensions", {}).get(LOD_EXTENSION, {}).get("ids", [])
            for other in nodes
        )

    def can_move_positions(self, mesh_index: int, mesh: dict) -> bool:
        # A skinned mesh ignores its node's transform, morph weights are
        # animated on the node holding the mesh, instancing belongs to it, and
        # MSFT_lod swaps the meshes of the nodes themselves, so those meshes
        # keep float positions.
        positions = {p["attributes"].get("POSITION") for p in mesh["primitives"]}
        nodes = self.nodes_showing(mesh_index)

        if None in positions or not nodes:
            return False
        if any("targets" in primitive for primitive in mesh["primitives"]):
            return False
        if any("skin" in n or INSTANCING in n.get("extensions", {}) for n in nodes):
            return False
        if any(self.is_in_level_of_detail_chain(node) for node in nodes):
            return False
        if any(self.read_floats(index) is None for index in positions):
            return False
        return not self.is_read_by_another_mesh(mesh_index, positions)

    def quantize_positions(self, mesh_index: int, mesh: dict) -> None:
        if not self.can_move_positions(mesh_index, mesh):
            return

        indices = sorted({p["attributes"]["POSITION"] for p in mesh["primitives"]})
        every = np.concatenate([self.read_floats(index) for index in indices])
        low, high = every.min(axis=0), every.max(axis=0)
        centre = (low + high) / 2.0
        levels = (1 << (self.compact.position_bits - 1)) - 1
        half_extent = float((high - low).max()) / 2.0
        step = half_extent / levels if half_extent > 0.0 else 1.0
        integer = np.int8 if self.compact.position_bits <= 8 else np.int16

        for index in indices:
            grid = np.rint((self.read_floats(index) - centre) / step)
            values = grid.astype(integer)
            self.rewrite(index, values, False, 4 * values.dtype.itemsize)

        self.place_dequantizing_nodes(mesh_index, centre.tolist(), step)

    def place_dequantizing_nodes(self, mesh_index: int, centre: list, step: float):
        nodes = self.document["nodes"]

        # The parent keeps its name, extras and animation. eacp's importer
        # folds the child back (DEQUANTIZING_NODE_EXTRA), so a model loads
        # with the same nodes as the float export; other readers see the
        # child as an ordinary node.
        for node in self.nodes_showing(mesh_index):
            child = {"mesh": node.pop("mesh"), "translation": centre,
                     "scale": [step, step, step],
                     "extras": {DEQUANTIZING_NODE_EXTRA: True}}
            if "name" in node:
                child["name"] = node["name"] + ".quantized"
            node.setdefault("children", []).append(len(nodes))
            nodes.append(child)

    def quantize_directions(self, index: int) -> None:
        values = self.read_floats(index)

        if values is None:
            return

        width = values.shape[1]
        bits = self.compact.normal_bits
        integer = np.int8 if bits == 8 else np.int16
        largest = float((1 << (bits - 1)) - 1)
        unit = np.zeros((len(values), 4), dtype=np.float32)
        unit[:, :width] = values
        lengths = np.linalg.norm(unit[:, :3], axis=1, keepdims=True)
        unit[:, :3] /= np.maximum(lengths, 1e-12)
        grid = np.clip(np.rint(unit[:, :width] * largest), -largest, largest)
        self.rewrite(index, grid.astype(integer), True, 4 * (bits // 8), unit)

    def quantize_unit_range(self, index: int) -> None:
        values = self.read_floats(index)

        if values is None or values.min() < 0.0 or values.max() > 1.0:
            return

        grid = np.rint(values * 65535.0).astype(np.uint16)
        stride = 4 if values.shape[1] == 2 else 8
        self.rewrite(index, grid, True, stride)

    def declare(self, extension: str) -> None:
        for key in ("extensionsUsed", "extensionsRequired"):
            listed = self.document.setdefault(key, [])
            if extension not in listed:
                listed.append(extension)

    def primitive_modes_by_index_accessor(self) -> dict[int, int]:
        modes = {}
        for mesh in self.document.get("meshes", []):
            for primitive in mesh["primitives"]:
                if "indices" in primitive:
                    modes[primitive["indices"]] = primitive.get("mode", TRIANGLES)
        return modes

    def vertex_attribute_accessors(self) -> set[int]:
        used = set()
        for mesh in self.document.get("meshes", []):
            for primitive in mesh["primitives"]:
                used.update(primitive["attributes"].values())
                for target in primitive.get("targets", []):
                    used.update(target.values())
        return used

    def accessors_by_view(self) -> dict[int, list[int]]:
        users: dict[int, list[int]] = {}
        for index, accessor in enumerate(self.document.get("accessors", [])):
            if "bufferView" in accessor:
                users.setdefault(accessor["bufferView"], []).append(index)
            for part in ("indices", "values"):
                view = accessor.get("sparse", {}).get(part, {}).get("bufferView")
                if view is not None:
                    users.setdefault(view, []).append(-1)
        return users

    def contents_of(self, view: dict, readers: list[int], compress: bool):
        # meshopt takes a view whole when it holds one accessor's tightly
        # packed vertex attribute or indices; anything else is copied as is.
        start = view.get("byteOffset", 0)
        data = self.binary[start : start + view["byteLength"]]

        if not compress or len(readers) != 1 or readers[0] < 0:
            return ViewContents(data)
        if readers[0] in self.collision_accessors:
            return ViewContents(data)

        index = readers[0]
        accessor = self.accessor(index)
        count = accessor["count"]
        stride = view.get("byteStride", element_size(accessor))

        if accessor.get("byteOffset", 0) != 0 or len(data) != count * stride:
            return ViewContents(data)

        modes = self.primitive_modes_by_index_accessor()

        if index in modes and stride in (2, 4):
            triangles = modes[index] == TRIANGLES and count % 3 == 0
            mode = "TRIANGLES" if triangles else "INDICES"
            return ViewContents(data, stride, count, mode)

        is_attribute = index in self.vertex_attribute_accessors()
        if is_attribute and stride % 4 == 0 and stride <= 256:
            return ViewContents(data, stride, count, "ATTRIBUTES")

        return ViewContents(data)

    def pack(self, encoder) -> bytes:
        self.collision_accessors = self.collision_mesh_accessors()
        readers_by_view = self.accessors_by_view()
        views: list[dict] = []
        contents: list[ViewContents] = []
        renumbered: dict[int, int] = {}

        for old_index, view in enumerate(self.document.get("bufferViews", [])):
            readers = readers_by_view.get(old_index, [])
            if readers and all(reader in self.rewritten for reader in readers):
                continue

            renumbered[old_index] = len(views)
            views.append({k: v for k, v in view.items() if k not in ("buffer", "byteOffset")})
            contents.append(self.contents_of(view, readers, encoder is not None))

        self.renumber_views(renumbered)

        for index, rewritten in sorted(self.rewritten.items()):
            self.accessor(index)["bufferView"] = len(views)
            views.append({"byteLength": len(rewritten.data),
                          "byteStride": rewritten.stride, "target": ARRAY_BUFFER})
            contents.append(rewritten)

        self.document["bufferViews"] = views
        return self.lay_out(views, contents, encoder)

    def renumber_views(self, renumbered: dict[int, int]) -> None:
        for index, accessor in enumerate(self.document.get("accessors", [])):
            if "bufferView" in accessor and index not in self.rewritten:
                accessor["bufferView"] = renumbered[accessor["bufferView"]]
            for part in ("indices", "values"):
                sparse = accessor.get("sparse", {}).get(part)
                if sparse is not None:
                    sparse["bufferView"] = renumbered[sparse["bufferView"]]

        for image in self.document.get("images", []):
            if "bufferView" in image:
                image["bufferView"] = renumbered[image["bufferView"]]

    def lay_out(self, views: list[dict], contents: list[ViewContents], encoder) -> bytes:
        binary = bytearray()
        fallback_length = 0

        for view, content in zip(views, contents):
            binary += b"\0" * (-len(binary) % 4)
            compressed = encoder.encode(content) if encoder and content.mode else None

            if compressed is None:
                view.update(buffer=0, byteOffset=len(binary))
                binary += content.data
                continue

            extension = {"buffer": 0, "byteOffset": len(binary),
                         "byteLength": len(compressed), "byteStride": content.stride,
                         "count": content.count, "mode": content.mode}
            if content.filter:
                extension["filter"] = content.filter
            binary += compressed
            fallback_length += -fallback_length % 4
            view.update(buffer=1, byteOffset=fallback_length,
                        extensions={MESHOPT: extension})
            fallback_length += len(content.data)

            if content.mode != "ATTRIBUTES":
                view.pop("byteStride", None)

        buffers = [{"byteLength": len(binary)}]

        if fallback_length:
            buffers.append({"byteLength": fallback_length,
                            "extensions": {MESHOPT: {"fallback": True}}})
            self.declare(MESHOPT)

        self.document["buffers"] = buffers
        return bytes(binary)


class MeshoptEncoder:
    """meshoptimizer's encoders, from the library Blender's glTF exporter
    loads for its own meshopt compression (Blender 5)."""

    def __init__(self):
        try:
            from io_scene_gltf2.io.exp.meshopt import MeshoptEncoder as BlenderEncoder

            settings = {"gltf_meshopt_extension": MESHOPT}
            BlenderEncoder.load_library(settings)
        except (ImportError, RuntimeError) as error:
            raise RuntimeError(
                f"Blender {bpy.app.version_string} has no meshopt encoder: "
                f"export without --meshopt ({error})"
            ) from error

        self.library = settings["meshopt_encoder"]

    def encode(self, content: ViewContents) -> bytes | None:
        if content.mode == "ATTRIBUTES":
            return self.encode_vertices(content)
        return self.encode_indices(content)

    def encode_vertices(self, content: ViewContents) -> bytes | None:
        import ctypes

        data = content.data
        if content.filter == "OCTAHEDRAL":
            data = self.octahedral(content)

        source = np.frombuffer(data, dtype=np.uint8)
        bound = self.library.encodeVertexBufferBound(content.count, content.stride)
        buffer = (ctypes.c_ubyte * bound)()
        written = self.library.encodeVertexBuffer(
            buffer, bound, source.ctypes.data_as(ctypes.c_void_p),
            content.count, content.stride)
        return bytes(buffer[:written]) if written else None

    def encode_indices(self, content: ViewContents) -> bytes | None:
        import ctypes

        dtype = np.uint16 if content.stride == 2 else np.uint32
        indices = np.frombuffer(content.data, dtype=dtype).astype(np.uint32)
        vertices = int(indices.max()) + 1 if len(indices) else 0

        if content.mode == "TRIANGLES":
            bound_of = self.library.encodeIndexBufferBound
            encode = self.library.encodeIndexBuffer
        else:
            bound_of = self.library.encodeIndexSequenceBound
            encode = self.library.encodeIndexSequence

        bound = bound_of(len(indices), vertices)
        buffer = (ctypes.c_ubyte * bound)()
        written = encode(buffer, bound, indices.ctypes.data_as(ctypes.c_void_p),
                         len(indices))
        return bytes(buffer[:written]) if written else None

    def octahedral(self, content: ViewContents) -> bytes:
        import ctypes

        bits = 8 if content.stride == 4 else 16
        unit = np.ascontiguousarray(content.unit_vectors, dtype=np.float32)
        out = np.empty(content.count * content.stride, dtype=np.uint8)
        self.library.encodeFilterOct(
            out.ctypes.data_as(ctypes.c_void_p), content.count, content.stride,
            bits, unit.ctypes.data_as(ctypes.c_void_p))
        return out.tobytes()


def main() -> None:
    args = parse_args(sys.argv)
    export_glb(
        args.output, args.selected_only, args.lod_ratios, compact_export_from_args(args)
    )

    if args.provenance_file:
        record_provenance(args.output.resolve(), args.provenance_file)


if __name__ == "__main__":
    main()
