"""Build Assets/src/GameMarkers.blend: markers, collision and custom properties (CC0).

A 10 m floor (material "Grass", custom property surface = "grass") and a
ball drawn and collided with. Two empties mark places: "Spot.Ridge", turned a
quarter about Blender's z, with custom properties of every kind (a string, an
int, a float, a bool and a vector), and "Spot.Door". A hidden "Collision"
collection holds collision-only objects: a turned box, a floating loft box, a
wedge whose kind is the game's own ("ramp"), a convex rock and a trough
carrying no `collision` property, which the collection gives one. The scene
carries level = "test". Run headless:

    blender -b --factory-startup --python Tools/blender/make_game_markers.py -- \
        Assets/src/GameMarkers.blend

rebuild_assets.py runs it and then exports Assets/GameMarkers.glb.

Authored in Blender's Z-up axes; the exporter turns it Y-up, so a Blender
point (x, y, z) lands at glTF (x, z, -y).
"""

import math
import sys
from pathlib import Path

import bmesh
import bpy


def output_path(argv: list[str]) -> Path:
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        raise SystemExit(
            "Usage: blender -b --factory-startup --python make_game_markers.py -- "
            "out.blend"
        )

    return Path(argv[argv.index("--") + 1]).resolve()


def clear_scene() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.cameras,
                       bpy.data.lights, bpy.data.collections):
        for block in list(collection):
            collection.remove(block)


def make_material(name: str, colour) -> bpy.types.Material:
    material = bpy.data.materials.new(name)
    if material.node_tree is None:
        material.use_nodes = True

    shader = material.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*colour, 1.0)
    return material


def mesh_object(name: str, build, collection, material=None) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    geometry = bmesh.new()
    build(geometry)
    geometry.to_mesh(mesh)
    geometry.free()

    if material is not None:
        mesh.materials.append(material)

    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    return obj


def unit_cube(geometry) -> None:
    bmesh.ops.create_cube(geometry, size=2.0)


def wedge(geometry) -> None:
    # Rises along +x from z = 0 at x = -1 to z = 1 at x = 1, 2 deep along y.
    corners = [(-1, -1, 0), (1, -1, 0), (1, -1, 1), (-1, 1, 0), (1, 1, 0),
               (1, 1, 1)]
    v = [geometry.verts.new(corner) for corner in corners]
    for face in ((0, 1, 2), (3, 5, 4), (0, 3, 4, 1), (1, 4, 5, 2), (0, 2, 5, 3)):
        geometry.faces.new([v[i] for i in face])


def build_drawn(scene_collection) -> None:
    grass = make_material("Grass", (0.3, 0.6, 0.2))
    grass["surface"] = "grass"
    floor = mesh_object(
        "Floor",
        lambda g: bmesh.ops.create_grid(g, x_segments=1, y_segments=1, size=5.0),
        scene_collection,
        grass,
    )
    floor.data["lod"] = 0

    ball = mesh_object(
        "Ball",
        lambda g: bmesh.ops.create_uvsphere(g, u_segments=16, v_segments=8,
                                            radius=0.5),
        scene_collection,
        make_material("Ball", (0.8, 0.2, 0.2)),
    )
    ball.location = (-3.0, -3.0, 0.5)
    ball["collision"] = "sphere"
    ball["collisionDrawn"] = True


def add_empty(name: str, location, scene_collection) -> bpy.types.Object:
    empty = bpy.data.objects.new(name, None)
    empty.empty_display_type = "ARROWS"
    empty.location = location
    scene_collection.objects.link(empty)
    return empty


def build_markers(scene_collection) -> None:
    ridge = add_empty("Spot.Ridge", (0.0, 2.0, 5.0), scene_collection)
    ridge.rotation_euler = (0.0, 0.0, math.radians(90.0))
    ridge["hidingPlace"] = True
    ridge["priority"] = 2
    ridge["weight"] = 0.25
    ridge["label"] = "ridge"
    ridge["facing"] = [1.0, 0.0, 0.0]

    add_empty("Spot.Door", (1.0, -3.0, 0.0), scene_collection)


def build_collision(scene_collection) -> None:
    collision = bpy.data.collections.new("Collision")
    scene_collection.children.link(collision)
    collision.hide_render = True

    wall = mesh_object("Wall", unit_cube, collision)
    wall.location = (0.0, 4.0, 1.5)
    wall.rotation_euler = (0.0, 0.0, math.radians(30.0))
    wall.scale = (2.0, 0.5, 1.5)
    wall["collision"] = "box"

    loft = mesh_object("Loft", unit_cube, collision)
    loft.location = (3.0, 0.0, 5.0)
    loft.scale = (2.0, 2.0, 0.15)
    loft["collision"] = "box"
    loft["floating"] = True

    roof = mesh_object("Roof", wedge, collision)
    roof.location = (-3.0, 3.0, 2.0)
    roof["collision"] = "ramp"

    rock = mesh_object(
        "Rock",
        lambda g: bmesh.ops.create_icosphere(g, subdivisions=1, radius=0.75),
        collision,
    )
    rock.location = (3.0, -3.0, 0.75)
    rock["collision"] = "convex"

    trough = mesh_object("Trough", unit_cube, collision)
    trough.location = (-1.0, -1.0, 0.4)
    trough.scale = (0.8, 0.4, 0.4)


def main() -> None:
    path = output_path(sys.argv)
    clear_scene()

    scene = bpy.context.scene
    scene["level"] = "test"
    build_drawn(scene.collection)
    build_markers(scene.collection)
    build_collision(scene.collection)

    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"Wrote {path}")


if __name__ == "__main__":
    main()
