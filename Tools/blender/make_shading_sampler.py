"""Build Assets/src/ShadingSampler.blend: one mesh per way Blender shades (CC0).

- FlatCube: every face flat shaded.
- SmoothSphere: every face smooth shaded.
- AngleCylinder: smooth shaded with the Smooth by Angle modifier at 30
  degrees, so its caps stay flat and its side is smooth.
- SharpTorus: smooth shaded with one ring of edges marked sharp.

Every mesh has UVs, so the full export carries tangents too. Run headless:

    blender -b --factory-startup --python Tools/blender/make_shading_sampler.py \
        -- Assets/src/ShadingSampler.blend

rebuild_assets.py runs it and then exports Assets/ShadingSampler.glb and its
compact variants.
"""

import math
import sys
from pathlib import Path

import bmesh
import bpy

SMOOTHING_ANGLE_DEGREES = 30.0


def output_path(argv: list[str]) -> Path:
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        raise SystemExit(
            "Usage: blender -b --factory-startup --python make_shading_sampler.py -- "
            "out.blend"
        )

    return Path(argv[argv.index("--") + 1]).resolve()


def clear_scene() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)


def paint() -> bpy.types.Material:
    material = bpy.data.materials.new("Paint")
    material.diffuse_color = (0.8, 0.5, 0.3, 1.0)
    return material


def finish_object(name: str, material: bpy.types.Material) -> bpy.types.Object:
    obj = bpy.context.active_object
    obj.name = name
    obj.data.name = name
    obj.data.materials.append(material)
    return obj


def make_flat_cube(material) -> None:
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(-3.0, 0.0, 0.0))
    finish_object("FlatCube", material)
    bpy.ops.object.shade_flat()


def make_smooth_sphere(material) -> None:
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=24, ring_count=12, radius=0.75, location=(0.0, 0.0, 0.0)
    )
    finish_object("SmoothSphere", material)
    bpy.ops.object.shade_smooth()


def make_angle_cylinder(material) -> None:
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=16,
        radius=0.5,
        depth=1.5,
        end_fill_type="TRIFAN",
        location=(3.0, 0.0, 0.0),
    )
    finish_object("AngleCylinder", material)
    bpy.ops.object.shade_auto_smooth(angle=math.radians(SMOOTHING_ANGLE_DEGREES))


def make_sharp_torus(material) -> None:
    bpy.ops.mesh.primitive_torus_add(
        major_segments=24,
        minor_segments=8,
        major_radius=0.7,
        minor_radius=0.25,
        location=(0.0, 0.0, 2.5),
    )
    torus = finish_object("SharpTorus", material)
    bpy.ops.object.shade_smooth()

    built = bmesh.new()
    built.from_mesh(torus.data)
    outermost = max(vertex.co.length for vertex in built.verts)

    for edge in built.edges:
        on_outer_ring = all(
            abs(vertex.co.length - outermost) < 1e-4 for vertex in edge.verts
        )
        if on_outer_ring:
            edge.smooth = False

    built.to_mesh(torus.data)
    built.free()


def main() -> None:
    path = output_path(sys.argv)
    clear_scene()
    material = paint()
    make_flat_cube(material)
    make_smooth_sphere(material)
    make_angle_cylinder(material)
    make_sharp_torus(material)

    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"Wrote {path}")


if __name__ == "__main__":
    main()
