"""A generator source for blender_export_assets' tests: one orange box (CC0).

blender_export_assets runs it in Blender's empty scene and exports the
result to Box.glb, which is committed beside it.
"""

import bpy

NAME = "Box"
HALF_SIZE = 0.5
COLOUR = (0.9, 0.4, 0.1, 1.0)


def make_material() -> bpy.types.Material:
    material = bpy.data.materials.new(NAME)
    material.use_nodes = True
    shader = material.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = COLOUR
    shader.inputs["Roughness"].default_value = 0.6
    return material


def make_box() -> None:
    h = HALF_SIZE
    vertices = [(x, y, z) for x in (-h, h) for y in (-h, h) for z in (-h, h)]
    faces = [
        (0, 1, 3, 2),
        (4, 6, 7, 5),
        (0, 4, 5, 1),
        (2, 3, 7, 6),
        (0, 2, 6, 4),
        (1, 5, 7, 3),
    ]

    mesh = bpy.data.meshes.new(NAME)
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(make_material())
    mesh.update()

    box = bpy.data.objects.new(NAME, mesh)
    bpy.context.scene.collection.objects.link(box)


make_box()
