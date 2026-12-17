import argparse
import contextlib
import json
import re
import struct
import sys
from pathlib import Path

import bpy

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
            "out.glb [--selected-only] [--lod-ratios 0.5,0.25]"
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
    output_path: Path, selected_only: bool, lod_ratios: list[float] | None = None
) -> None:
    with collision_collection_properties():
        export_glb_with_pinned_settings(output_path, selected_only, lod_ratios)


def export_glb_with_pinned_settings(
    output_path: Path, selected_only: bool, lod_ratios: list[float] | None
) -> None:
    resolved = output_path.resolve()
    resolved.parent.mkdir(parents=True, exist_ok=True)
    generated_levels = add_generated_levels(lod_ratios or [])

    try:
        export_scene(resolved, selected_only)
    finally:
        remove_objects(generated_levels)

    record_blender_version(resolved)
    link_levels_of_detail(resolved, gather_screen_coverages())


def export_scene(resolved: Path, selected_only: bool) -> None:
    bpy.ops.export_scene.gltf(
        filepath=str(resolved),
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_tangents=True,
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


def main() -> None:
    args = parse_args(sys.argv)
    export_glb(args.output, args.selected_only, args.lod_ratios)

    if args.provenance_file:
        record_provenance(args.output.resolve(), args.provenance_file)


if __name__ == "__main__":
    main()
