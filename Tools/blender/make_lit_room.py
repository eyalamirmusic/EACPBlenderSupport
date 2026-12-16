"""Build Assets/src/LitRoom.blend: the LitScene room (CC0).

An 8 m square floor with a back and a left wall, a table with a brass ball and
a red block on it, two columns, a crate and an emissive panel on the back wall.
The right and front sides are open, so the sun comes in low across the room. A
warm point lamp hangs by the left wall, a cool spot light aims at the table,
and the camera, "FlyThroughCamera", flies around the room in 8 s with one
action, "FlyThrough". Run headless:

    blender -b --factory-startup --python Tools/blender/make_lit_room.py -- \
        Assets/src/LitRoom.blend

rebuild_assets.py runs it and then exports Assets/LitRoom.glb.

The room is authored in Blender's Z-up axes; the exporter turns it Y-up, so a
Blender point (x, y, z) lands at glTF (x, z, -y).
"""

import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

FPS = 24
SECONDS_PER_KEY = 2
TABLE = Vector((0.4, 1.0, 0.79))

# Light outputs in the exported file: lux for the sun, candela for the rest.
SUN_LUX = 4.0
LAMP_CANDELA = 10.0
SPOT_CANDELA = 25.0
SPOT_INNER = 0.3
SPOT_OUTER = 0.45

# (eye, target) every SECONDS_PER_KEY seconds; the last key closes the loop.
CAMERA_KEYS = [
    ((3.2, -4.2, 1.8), (0.0, 1.5, 0.9)),
    ((0.0, -3.6, 1.5), (0.0, 2.0, 0.9)),
    ((-2.6, -2.6, 1.7), (0.5, 1.5, 0.8)),
    ((1.0, -2.4, 2.6), (0.0, 1.5, 0.5)),
    ((3.2, -4.2, 1.8), (0.0, 1.5, 0.9)),
]


def output_path(argv: list[str]) -> Path:
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        raise SystemExit(
            "Usage: blender -b --factory-startup --python make_lit_room.py -- "
            "out.blend"
        )

    return Path(argv[argv.index("--") + 1]).resolve()


def clear_scene() -> None:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.actions,
                       bpy.data.cameras, bpy.data.lights):
        for block in list(collection):
            collection.remove(block)


def make_material(name: str, colour, roughness: float, metallic: float = 0.0,
                  emission=None, emission_strength: float = 0.0):
    material = bpy.data.materials.new(name)
    material.use_backface_culling = True
    if material.node_tree is None:
        material.use_nodes = True

    shader = material.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*colour, 1.0)
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Metallic"].default_value = metallic

    if emission is not None:
        shader.inputs["Emission Color"].default_value = (*emission, 1.0)
        shader.inputs["Emission Strength"].default_value = emission_strength

    return material


def link_mesh_object(name: str, mesh_data: bmesh.types.BMesh, material,
                     location=(0.0, 0.0, 0.0), rotation_z: float = 0.0):
    mesh = bpy.data.meshes.new(name)
    mesh_data.to_mesh(mesh)
    mesh_data.free()
    mesh.materials.append(material)
    mesh.update()

    obj = bpy.data.objects.new(name, mesh)
    obj.location = location
    obj.rotation_euler = (0.0, 0.0, rotation_z)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def box(centre, size) -> bmesh.types.BMesh:
    mesh_data = bmesh.new()
    bmesh.ops.create_cube(
        mesh_data,
        size=1.0,
        matrix=Matrix.Translation(centre) @ Matrix.Diagonal((*size, 1.0)),
    )
    return mesh_data


# Built vertex by vertex: bmesh's create_uvsphere orders its faces differently
# from run to run, which would change the exported file.
def ball(centre, radius: float, segments: int = 24,
         rings: int = 12) -> bmesh.types.BMesh:
    mesh_data = bmesh.new()
    top = mesh_data.verts.new(Vector(centre) + Vector((0.0, 0.0, radius)))
    bottom = mesh_data.verts.new(Vector(centre) - Vector((0.0, 0.0, radius)))
    bands = []

    for ring in range(1, rings):
        polar = math.pi * ring / rings
        band = []
        for segment in range(segments):
            azimuth = 2.0 * math.pi * segment / segments
            offset = Vector((math.sin(polar) * math.cos(azimuth),
                             math.sin(polar) * math.sin(azimuth),
                             math.cos(polar)))
            band.append(mesh_data.verts.new(Vector(centre) + radius * offset))
        bands.append(band)

    for segment in range(segments):
        following = (segment + 1) % segments
        mesh_data.faces.new((top, bands[0][segment], bands[0][following]))

        for upper, lower in zip(bands, bands[1:]):
            mesh_data.faces.new((upper[segment], lower[segment],
                                 lower[following], upper[following]))

        mesh_data.faces.new((bands[-1][following], bands[-1][segment], bottom))

    for face in mesh_data.faces:
        face.smooth = True

    return mesh_data


def column(base, height: float, radius: float) -> bmesh.types.BMesh:
    plinth = radius * 1.4
    cap = 0.12
    mesh_data = bmesh.new()
    x, y, z = base

    for centre_z in (z + cap * 0.5, z + height - cap * 0.5):
        bmesh.ops.create_cube(
            mesh_data,
            size=1.0,
            matrix=Matrix.Translation((x, y, centre_z))
            @ Matrix.Diagonal((plinth * 2.0, plinth * 2.0, cap, 1.0)),
        )

    shaft = bmesh.ops.create_cone(
        mesh_data,
        cap_ends=False,
        segments=16,
        radius1=radius,
        radius2=radius,
        depth=height - 2.0 * cap,
        matrix=Matrix.Translation((x, y, z + height * 0.5)),
    )

    for face in {f for v in shaft["verts"] for f in v.link_faces}:
        face.smooth = True

    return mesh_data


def build_room() -> None:
    floor = make_material("Floor", (0.62, 0.56, 0.5), 0.85)
    back_wall = make_material("BackWall", (0.78, 0.78, 0.82), 0.9)
    left_wall = make_material("LeftWall", (0.78, 0.52, 0.42), 0.9)
    wood = make_material("Wood", (0.45, 0.28, 0.16), 0.6)
    brass = make_material("Brass", (0.95, 0.8, 0.55), 0.3, metallic=1.0)
    red = make_material("Red", (0.8, 0.12, 0.1), 0.5)
    plaster = make_material("Plaster", (0.85, 0.85, 0.82), 0.8)
    crate = make_material("Crate", (0.3, 0.55, 0.35), 0.7)
    lamp = make_material("LampPanel", (0.05, 0.05, 0.05), 0.5,
                         emission=(1.0, 0.85, 0.6), emission_strength=4.0)

    link_mesh_object("Floor", box((0.0, 0.0, -0.05), (8.0, 8.0, 0.1)), floor)
    link_mesh_object("BackWall", box((0.0, 4.05, 1.5), (8.0, 0.1, 3.0)), back_wall)
    link_mesh_object("LeftWall", box((-4.05, 0.0, 1.5), (0.1, 8.2, 3.0)), left_wall)

    tx, ty, tz = TABLE
    link_mesh_object("TableTop", box((tx, ty, tz - 0.03), (1.6, 0.9, 0.06)), wood)

    for index, (dx, dy) in enumerate([(-0.72, 0.38), (0.72, 0.38),
                                      (-0.72, -0.38), (0.72, -0.38)]):
        link_mesh_object(f"TableLeg{index + 1}",
                         box((tx + dx, ty + dy, 0.365), (0.07, 0.07, 0.73)), wood)

    link_mesh_object("BrassBall", ball((tx - 0.25, ty, tz + 0.3), 0.3), brass)
    link_mesh_object("RedBlock",
                     box((tx + 0.45, ty - 0.15, tz + 0.15), (0.3, 0.3, 0.3)), red)
    link_mesh_object("Column1", column((-2.4, 2.6, 0.0), 2.6, 0.22), plaster)
    link_mesh_object("Column2", column((3.0, 2.9, 0.0), 2.6, 0.22), plaster)
    link_mesh_object("Crate", box((0.0, 0.0, 0.35), (0.7, 0.7, 0.7)), crate,
                     location=(2.0, -1.0, 0.0), rotation_z=math.radians(30.0))
    link_mesh_object("LampPanel",
                     box((1.6, 3.98, 2.2), (1.2, 0.04, 0.35)), lamp)


def aim(obj, direction) -> None:
    obj.rotation_mode = "QUATERNION"
    obj.rotation_quaternion = Vector(direction).to_track_quat("-Z", "Y")


def link_light(name: str, kind: str, colour, energy: float, location=None):
    light = bpy.data.lights.new(name, kind)
    light.color = colour
    light.energy = energy
    obj = bpy.data.objects.new(name, light)

    if location is not None:
        obj.location = location

    bpy.context.scene.collection.objects.link(obj)
    return obj


# The exporter's "Standard" lighting mode writes a sun's strength S (W/m^2)
# as S * 683 lux, and a point or spot lamp's power P (W) as P / (4 pi) * 683
# candela.
LUMENS_PER_WATT = 683.0


def strength_for_lux(lux: float) -> float:
    return lux / LUMENS_PER_WATT


def watts_for_candela(candela: float) -> float:
    return candela * 4.0 * math.pi / LUMENS_PER_WATT


def build_lights() -> None:
    sun = link_light("Sun", "SUN", (1.0, 0.93, 0.82), strength_for_lux(SUN_LUX))
    aim(sun, (-0.45, 0.5, -0.75))

    link_light("WarmLamp", "POINT", (1.0, 0.7, 0.4), watts_for_candela(LAMP_CANDELA),
               location=(-2.3, -0.6, 2.3))

    spot_location = Vector((2.2, -0.2, 2.9))
    spot = link_light("TableSpot", "SPOT", (0.65, 0.8, 1.0),
                      watts_for_candela(SPOT_CANDELA), location=spot_location)
    spot.data.spot_size = 2.0 * SPOT_OUTER
    spot.data.spot_blend = 1.0 - SPOT_INNER / SPOT_OUTER
    aim(spot, TABLE - spot_location)


def look_rotation(eye, target, previous):
    rotation = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y")

    if previous is not None and rotation.dot(previous) < 0.0:
        rotation.negate()

    return rotation


def build_camera() -> None:
    camera = bpy.data.cameras.new("FlyThrough")
    camera.sensor_fit = "VERTICAL"
    camera.angle_y = 0.9
    camera.clip_start = 0.05
    camera.clip_end = 50.0

    obj = bpy.data.objects.new("FlyThroughCamera", camera)
    obj.rotation_mode = "QUATERNION"
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.scene.camera = obj

    obj.animation_data_create()
    obj.animation_data.action = bpy.data.actions.new("FlyThrough")

    previous = None
    for index, (eye, target) in enumerate(CAMERA_KEYS):
        frame = index * SECONDS_PER_KEY * FPS
        previous = look_rotation(eye, target, previous)
        obj.location = eye
        obj.rotation_quaternion = previous
        obj.keyframe_insert("location", frame=frame)
        obj.keyframe_insert("rotation_quaternion", frame=frame)

    first_eye, first_target = CAMERA_KEYS[0]
    obj.location = first_eye
    obj.rotation_quaternion = look_rotation(first_eye, first_target, None)


def configure_scene() -> None:
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 960
    scene.frame_start = 0
    scene.frame_end = (len(CAMERA_KEYS) - 1) * SECONDS_PER_KEY * FPS
    scene.frame_set(0)


def main() -> None:
    path = output_path(sys.argv)
    clear_scene()
    build_room()
    build_lights()
    build_camera()
    configure_scene()

    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"Wrote {path}")


if __name__ == "__main__":
    main()
