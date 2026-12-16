"""Build Assets/src/TwoBoneRig.blend: a two-bone rig with one action (CC0).

A square column two units tall, skinned to a "Lower" and an "Upper" bone that
meet at its middle, with one action, "Bend", that bends the column at the
middle joint and back. Run headless:

    blender -b --factory-startup --python Tools/blender/make_two_bone_rig.py -- \
        Assets/src/TwoBoneRig.blend

rebuild_assets.py runs it and then exports Assets/TwoBoneRig.glb.
"""

import math
import sys
from pathlib import Path

import bpy

NAME = "TwoBoneRig"
HEIGHT = 2.0
HALF_WIDTH = 0.2
RINGS = 9
JOINT_HEIGHT = 1.0
BLEND_HALF_WIDTH = 0.25
FRAME_END = 48
FPS = 24


def output_path(argv: list[str]) -> Path:
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        raise SystemExit(
            "Usage: blender -b --factory-startup --python make_two_bone_rig.py -- "
            "out.blend"
        )

    return Path(argv[argv.index("--") + 1]).resolve()


def clear_scene() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.armatures,
                       bpy.data.actions, bpy.data.cameras, bpy.data.lights):
        for block in list(collection):
            collection.remove(block)


def column_geometry():
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    vertices = []

    for ring in range(RINGS):
        z = HEIGHT * ring / (RINGS - 1)
        vertices += [(x * HALF_WIDTH, y * HALF_WIDTH, z) for x, y in corners]

    faces = []

    for ring in range(RINGS - 1):
        base = ring * 4
        for side in range(4):
            a = base + side
            b = base + (side + 1) % 4
            faces.append((a, b, b + 4, a + 4))

    top = (RINGS - 1) * 4
    faces.append((3, 2, 1, 0))
    faces.append((top, top + 1, top + 2, top + 3))
    return vertices, faces


def upper_weight(z: float) -> float:
    t = (z - (JOINT_HEIGHT - BLEND_HALF_WIDTH)) / (2.0 * BLEND_HALF_WIDTH)
    return min(max(t, 0.0), 1.0)


def make_material() -> bpy.types.Material:
    material = bpy.data.materials.new(f"{NAME}Material")
    if material.node_tree is None:
        material.use_nodes = True

    shader = material.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (0.8, 0.45, 0.2, 1.0)
    shader.inputs["Roughness"].default_value = 0.5
    shader.inputs["Metallic"].default_value = 0.0
    return material


def make_column() -> bpy.types.Object:
    vertices, faces = column_geometry()
    mesh = bpy.data.meshes.new(f"{NAME}Mesh")
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(make_material())
    mesh.update()

    column = bpy.data.objects.new(f"{NAME}Mesh", mesh)
    bpy.context.scene.collection.objects.link(column)

    lower = column.vertex_groups.new(name="Lower")
    upper = column.vertex_groups.new(name="Upper")

    for vertex in mesh.vertices:
        weight = upper_weight(vertex.co.z)
        if weight < 1.0:
            lower.add([vertex.index], 1.0 - weight, "REPLACE")
        if weight > 0.0:
            upper.add([vertex.index], weight, "REPLACE")

    return column


def make_armature() -> bpy.types.Object:
    armature = bpy.data.armatures.new(f"{NAME}Armature")
    rig = bpy.data.objects.new(NAME, armature)
    bpy.context.scene.collection.objects.link(rig)

    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")

    lower = armature.edit_bones.new("Lower")
    lower.head = (0.0, 0.0, 0.0)
    lower.tail = (0.0, 0.0, JOINT_HEIGHT)

    upper = armature.edit_bones.new("Upper")
    upper.head = (0.0, 0.0, JOINT_HEIGHT)
    upper.tail = (0.0, 0.0, HEIGHT)
    upper.parent = lower
    upper.use_connect = True

    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def bind(column: bpy.types.Object, rig: bpy.types.Object) -> None:
    column.parent = rig
    modifier = column.modifiers.new("Armature", "ARMATURE")
    modifier.object = rig


def key_bend(rig: bpy.types.Object) -> None:
    rig.animation_data_create()
    action = bpy.data.actions.new("Bend")
    rig.animation_data.action = action

    upper = rig.pose.bones["Upper"]
    lower = rig.pose.bones["Lower"]
    keys = [(1, 0.0), (FRAME_END // 2 + 1, 1.0), (FRAME_END + 1, 0.0)]

    for frame, amount in keys:
        upper.rotation_mode = "XYZ"
        lower.rotation_mode = "XYZ"
        upper.rotation_euler = (math.radians(70.0) * amount, 0.0, 0.0)
        lower.rotation_euler = (0.0, 0.0, math.radians(30.0) * amount)
        upper.keyframe_insert("rotation_euler", frame=frame)
        lower.keyframe_insert("rotation_euler", frame=frame)


def configure_scene() -> None:
    scene = bpy.context.scene
    scene.frame_start = 1
    scene.frame_end = FRAME_END + 1
    scene.render.fps = FPS
    scene.frame_set(1)


def main() -> None:
    path = output_path(sys.argv)
    clear_scene()
    column = make_column()
    rig = make_armature()
    bind(column, rig)
    key_bend(rig)
    configure_scene()

    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"Wrote {path}")


if __name__ == "__main__":
    main()
