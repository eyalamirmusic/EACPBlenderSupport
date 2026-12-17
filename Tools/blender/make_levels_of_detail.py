"""Build Assets/src/LevelsOfDetail.blend: levels of detail, authored and generated (CC0).

"Rock", a UV sphere, with an authored coarser sphere "Rock_LOD1" beside it,
each with an eacp_lod_screen_coverage threshold; and "Post", a cylinder with
eacp_lod_ratios 0.5 and 0.25, which export_gltf.py turns into two Decimate
levels. Run headless:

    blender -b --factory-startup --python Tools/blender/make_levels_of_detail.py -- \
        Assets/src/LevelsOfDetail.blend

rebuild_assets.py runs it and then exports Assets/LevelsOfDetail.glb.
"""

import sys
from pathlib import Path

import bpy


def output_path(argv: list[str]) -> Path:
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        raise SystemExit(
            "Usage: blender -b --factory-startup --python make_levels_of_detail.py "
            "-- out.blend"
        )

    return Path(argv[argv.index("--") + 1]).resolve()


def clear_scene() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras,
                       bpy.data.lights):
        for block in list(collection):
            collection.remove(block)


def add_sphere(name: str, segments: int, rings: int, x: float) -> bpy.types.Object:
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=segments, ring_count=rings, radius=1.0, location=(x, 0.0, 1.0)
    )
    obj = bpy.context.active_object
    obj.name = name
    obj.data.name = name
    return obj


def add_cylinder(name: str, x: float) -> bpy.types.Object:
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=32,
        radius=0.25,
        depth=2.0,
        end_fill_type="TRIFAN",
        location=(x, 0.0, 1.0),
    )
    obj = bpy.context.active_object
    obj.name = name
    obj.data.name = name
    return obj


def main() -> None:
    path = output_path(sys.argv)
    clear_scene()

    rock = add_sphere("Rock", 24, 12, 0.0)
    rock["eacp_lod_screen_coverage"] = 0.1
    rock_coarse = add_sphere("Rock_LOD1", 12, 6, 0.0)
    rock_coarse["eacp_lod_screen_coverage"] = 0.01

    post = add_cylinder("Post", 3.0)
    post["eacp_lod_ratios"] = [0.5, 0.25]

    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(path))


if __name__ == "__main__":
    main()
