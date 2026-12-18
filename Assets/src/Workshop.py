"""Generate Assets/Workshop.glb: the ClockworkWorkshop scene (CC0).

An inventor's workshop at night: a plank floor, plaster walls and ceiling
beams, a tall window letting in cool moonlight, a workbench with tools, a
brass desk lamp, a glass bell jar over a ticking movement and potion bottles,
shelves of books and jars, a brass orrery on a round table, a gear train on
the left wall driven by a crank, a pair of bellows, a mechanical bird on a
perch, a long-case clock and three candles.

Everything that moves is keyed in one action, "Loop", whose slots animate
the objects, the bird's bones and the bellows' shape key, so the export has
one clip, LOOP_SECONDS long, that loops seamlessly: every rotation turns a
whole number of times (or whole teeth), every oscillation repeats a whole
number of times, and the camera, "WorkshopCamera", flies one closed spline
CAMERA_PASSES times, the bird waking and flapping once on each pass.

blender_export_assets (CMake/BlenderExport.cmake) runs it in Blender's empty
scene and exports the result. To look at the scene in Blender:

    blender --factory-startup --python Assets/src/Workshop.py

The scene is authored in Blender's Z-up axes; the exporter turns it Y-up, so
a Blender point (x, y, z) lands at glTF (x, z, -y).
"""

import math
import random

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

FPS = 24
LOOP_SECONDS = 60
LOOP_FRAMES = LOOP_SECONDS * FPS

ROOM_HALF_X = 3.5
ROOM_HALF_Y = 3.0
ROOM_HEIGHT = 3.2
WALL = 0.2

WINDOW_Y = (-0.7, 0.7)
WINDOW_Z = (0.85, 2.85)

BENCH_TOP = 0.92
BENCH_X = (-1.6, 1.2)
BENCH_Y = (2.15, 2.95)

TABLE_CENTRE = Vector((0.3, 0.1))
TABLE_TOP = 0.78
TABLE_RADIUS = 0.55

ORRERY_CENTRE = Vector((TABLE_CENTRE.x, TABLE_CENTRE.y, 1.18))
MERIDIAN_RADIUS = 0.36
BAND_RADIUS = 0.33
HORIZON_RADIUS = 0.41

# Light outputs in the exported file: lux for the moon, candela for the rest.
MOON_LUX = 3.0
CANDLE_CANDELA = 2.2
SCONCE_CANDELA = 1.2
BENCH_CANDELA = 1.0
LAMP_CANDELA = 16.0
LAMP_INNER = 0.45
LAMP_OUTER = 0.8

# The exporter's "Standard" lighting mode writes a sun's strength S (W/m^2)
# as S * 683 lux, and a point or spot lamp's power P (W) as P / (4 pi) * 683
# candela.
LUMENS_PER_WATT = 683.0

# (seconds to the next key, eye, target) on a closed spline: the last key
# flows back into the first. One pass takes CAMERA_PASS_SECONDS. Each leg's
# time is set so that the look turns at most about 31 degrees a second and
# the eye moves at most about 1.1 m/s; the two in-between keys widen the
# orbit round the orrery (clear of its candle's glare) and the pan from the
# bird to the gear train.
CAMERA_KEYS = [
    (3.0, (2.7, -2.5, 1.75), (0.0, 1.2, 1.1)),
    (2.5, (1.65, -1.05, 1.42), (0.3, 0.1, 1.15)),
    (3.6, (0.6, -1.5, 1.35), (0.3, 0.1, 1.18)),
    (3.3, (-0.75, -0.6, 1.08), (0.3, 0.15, 1.22)),
    (2.3, (-0.85, 1.5, 1.3), (-0.75, 2.5, 1.02)),
    (3.3, (0.2, 1.72, 1.36), (0.25, 2.5, 1.24)),
    (2.9, (-0.55, 1.5, 1.5), (-1.9, 2.3, 1.3)),
    (2.9, (-1.7, 0.9, 1.65), (-3.4, 0.35, 1.5)),
    (2.8, (-1.55, -1.3, 1.35), (-3.3, -0.1, 1.15)),
    (3.4, (0.3, -2.3, 2.05), (-1.0, 1.0, 1.2)),
]
CAMERA_BIRD_KEY = 5
CAMERA_PASSES = 2
CAMERA_PASS_SECONDS = LOOP_SECONDS / CAMERA_PASSES

# How much the camera slows at each key: 0 keeps the spline's own pace,
# 1 comes to rest at every key.
CAMERA_EASE = 0.55

TAU = 2.0 * math.pi
RANDOM = random.Random(1907)


# --- Materials -------------------------------------------------------------


def gltf_output_group() -> bpy.types.NodeTree:
    # The glTF exporter reads KHR_materials_volume's thickness from a node
    # group named "glTF Material Output" (what its "Add > Output" menu adds).
    name = "glTF Material Output"

    if name in bpy.data.node_groups:
        return bpy.data.node_groups[name]

    group = bpy.data.node_groups.new(name, "ShaderNodeTree")
    group.interface.new_socket("Occlusion", socket_type="NodeSocketFloat")
    group.interface.new_socket("Thickness", socket_type="NodeSocketFloat")
    group.nodes.new("NodeGroupOutput")
    group.nodes.new("NodeGroupInput")
    return group


def make_material(name: str, colour, roughness: float, metallic: float = 0.0,
                  coat: float = 0.0, coat_roughness: float = 0.03,
                  transmission: float = 0.0, ior: float = 1.5,
                  emission=None, emission_strength: float = 0.0,
                  volume=None) -> bpy.types.Material:
    material = bpy.data.materials.new(name)
    material.use_backface_culling = True

    if material.node_tree is None:
        material.use_nodes = True

    nodes = material.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*colour, 1.0)
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["IOR"].default_value = ior

    if coat > 0.0:
        shader.inputs["Coat Weight"].default_value = coat
        shader.inputs["Coat Roughness"].default_value = coat_roughness

    if transmission > 0.0:
        shader.inputs["Transmission Weight"].default_value = transmission

    if emission is not None:
        shader.inputs["Emission Color"].default_value = (*emission, 1.0)
        shader.inputs["Emission Strength"].default_value = emission_strength

    if volume is not None:
        thickness, attenuation_colour, attenuation_distance = volume
        absorption = nodes.new("ShaderNodeVolumeAbsorption")
        absorption.inputs["Color"].default_value = (*attenuation_colour, 1.0)
        absorption.inputs["Density"].default_value = 1.0 / attenuation_distance
        output = nodes.get("Material Output")
        material.node_tree.links.new(absorption.outputs[0], output.inputs["Volume"])

        settings = nodes.new("ShaderNodeGroup")
        settings.node_tree = gltf_output_group()
        settings.inputs["Thickness"].default_value = thickness

    return material


class Materials:
    def __init__(self):
        brass = dict(metallic=1.0, coat=1.0, coat_roughness=0.06)
        enamel = dict(coat=1.0, coat_roughness=0.04)

        self.plaster = make_material("Plaster", (0.42, 0.37, 0.31), 0.92)
        self.ceiling = make_material("Ceiling", (0.30, 0.27, 0.23), 0.95)
        self.planks = [
            make_material("PlankA", (0.20, 0.105, 0.05), 0.55),
            make_material("PlankB", (0.25, 0.14, 0.07), 0.6),
            make_material("PlankC", (0.16, 0.085, 0.045), 0.5),
        ]
        self.dark_wood = make_material("DarkWood", (0.085, 0.05, 0.03), 0.65)
        self.bench_wood = make_material("BenchWood", (0.28, 0.16, 0.075), 0.45)
        self.walnut = make_material("Walnut", (0.14, 0.075, 0.04), 0.3, coat=0.6)
        self.brass = make_material("Brass", (0.86, 0.62, 0.28), 0.26, **brass)
        self.old_brass = make_material("OldBrass", (0.6, 0.4, 0.17), 0.42,
                                       metallic=1.0)
        self.copper = make_material("Copper", (0.86, 0.46, 0.3), 0.3, **brass)
        self.steel = make_material("Steel", (0.58, 0.59, 0.6), 0.32, metallic=1.0)
        self.blued = make_material("BluedSteel", (0.13, 0.16, 0.26), 0.28,
                                   metallic=1.0, coat=0.6)
        self.iron = make_material("Iron", (0.07, 0.07, 0.075), 0.55, metallic=1.0)
        self.leather = make_material("Leather", (0.16, 0.065, 0.03), 0.7)
        # A faint glow stands in for the light a candle's wax lets through.
        self.wax = make_material("Wax", (0.82, 0.74, 0.56), 0.42,
                                 emission=(1.0, 0.62, 0.3), emission_strength=0.12)
        self.wick = make_material("Wick", (0.02, 0.018, 0.015), 0.8)
        # The flames, the bulb and the orrery's sun are bright enough for the
        # app's bloom to give them a halo; the lights they stand for are set
        # apart, below.
        self.flame = make_material("Flame", (0.0, 0.0, 0.0), 1.0,
                                   emission=(1.0, 0.5, 0.15),
                                   emission_strength=144.0)
        self.bulb = make_material("Bulb", (0.0, 0.0, 0.0), 1.0,
                                  emission=(1.0, 0.72, 0.42),
                                  emission_strength=120.0)
        self.sun = make_material("OrrerySun", (0.9, 0.55, 0.18), 0.3,
                                 emission=(1.0, 0.55, 0.16),
                                 emission_strength=24.0, coat=1.0)
        self.glass = make_material("Glass", (0.96, 0.98, 1.0), 0.03,
                                   transmission=1.0, ior=1.5)
        self.potions = [
            make_material("PotionGreen", (0.9, 1.0, 0.92), 0.04,
                          transmission=1.0, ior=1.45,
                          volume=(0.08, (0.12, 0.85, 0.25), 0.05)),
            make_material("PotionAmber", (1.0, 0.95, 0.9), 0.04,
                          transmission=1.0, ior=1.45,
                          volume=(0.07, (0.95, 0.45, 0.08), 0.06)),
            make_material("PotionViolet", (0.95, 0.92, 1.0), 0.04,
                          transmission=1.0, ior=1.45,
                          volume=(0.09, (0.45, 0.18, 0.9), 0.05)),
            make_material("PotionRed", (1.0, 0.92, 0.92), 0.04,
                          transmission=1.0, ior=1.45,
                          volume=(0.05, (0.85, 0.08, 0.06), 0.04)),
        ]
        self.cork = make_material("Cork", (0.45, 0.3, 0.17), 0.85)
        self.paper = make_material("Paper", (0.7, 0.64, 0.5), 0.9)
        self.pages = make_material("Pages", (0.62, 0.56, 0.42), 0.9)
        self.books = [
            make_material("BookRed", (0.3, 0.035, 0.025), 0.55),
            make_material("BookGreen", (0.04, 0.14, 0.07), 0.55),
            make_material("BookNavy", (0.03, 0.05, 0.16), 0.55),
            make_material("BookTan", (0.36, 0.22, 0.1), 0.6),
            make_material("BookBlack", (0.025, 0.022, 0.02), 0.5),
        ]
        self.stoneware = make_material("Stoneware", (0.42, 0.37, 0.3), 0.65)
        self.glaze = make_material("Glaze", (0.05, 0.09, 0.11), 0.18, coat=0.8)
        self.dial = make_material("Dial", (0.78, 0.73, 0.6), 0.45)
        self.ink = make_material("Ink", (0.015, 0.015, 0.015), 0.4)
        self.rug = make_material("Rug", (0.22, 0.04, 0.03), 0.95)
        self.rug_border = make_material("RugBorder", (0.35, 0.22, 0.06), 0.95)
        self.eye = make_material("BirdEye", (0.3, 0.02, 0.01), 0.1,
                                 emission=(1.0, 0.12, 0.04),
                                 emission_strength=3.0, coat=1.0)
        self.planets = [
            make_material("Mercury", (0.36, 0.34, 0.32), 0.4, **enamel),
            make_material("Venus", (0.75, 0.62, 0.38), 0.35, **enamel),
            make_material("Earth", (0.06, 0.2, 0.55), 0.25, **enamel),
            make_material("Mars", (0.55, 0.14, 0.05), 0.4, **enamel),
            make_material("Jupiter", (0.68, 0.46, 0.27), 0.35, **enamel),
        ]
        self.moonlet = make_material("Moonlet", (0.55, 0.55, 0.55), 0.5)


# --- Geometry ---------------------------------------------------------------


class Builder:
    """A bmesh built vertex by vertex (so the export is the same every run),
    with the material slot and vertex group that new faces and vertices take.
    """

    def __init__(self):
        self.bm = bmesh.new()
        self.deform = self.bm.verts.layers.deform.verify()
        self.material = 0
        self.group = -1
        self.smooth = False

    def vert(self, co, matrix=None):
        position = Vector(co) if matrix is None else matrix @ Vector(co)
        vertex = self.bm.verts.new(position)

        if self.group >= 0:
            vertex[self.deform][self.group] = 1.0

        return vertex

    def face(self, verts, smooth=None):
        face = self.bm.faces.new(verts)
        face.material_index = self.material
        face.smooth = self.smooth if smooth is None else smooth
        return face

    def prism(self, outline, depth: float, matrix=Matrix()):
        """outline: counter-clockwise (x, y) points; extruded from z = -depth/2
        to depth/2."""
        h = depth * 0.5
        bottom = [self.vert((x, y, -h), matrix) for x, y in outline]
        top = [self.vert((x, y, h), matrix) for x, y in outline]
        self.face(top, smooth=False)
        self.face(list(reversed(bottom)), smooth=False)

        count = len(outline)
        for i in range(count):
            j = (i + 1) % count
            self.face((bottom[i], bottom[j], top[j], top[i]), smooth=False)

    def box(self, size, matrix=Matrix()):
        x, y, z = (s * 0.5 for s in size)
        outline = [(-x, -y), (x, -y), (x, y), (-x, y)]
        self.prism(outline, size[2], matrix)

    def box_at(self, centre, size, rotation=None):
        matrix = Matrix.Translation(centre)
        if rotation is not None:
            matrix = matrix @ Euler(rotation).to_matrix().to_4x4()
        self.box(size, matrix)

    def lathe(self, profile, segments: int, matrix=Matrix(), cap_bottom=True,
              cap_top=True, smooth=True):
        """profile: (radius, z) from bottom to top, or (radius, z, True) for a
        sharp crease there. Turned about z."""
        rings = []

        for point in profile:
            radius, z = point[0], point[1]
            sharp = len(point) > 2 and point[2]

            if radius < 1e-6:
                ring = [self.vert((0.0, 0.0, z), matrix)]
            else:
                ring = [self.vert((radius * math.cos(TAU * s / segments),
                                   radius * math.sin(TAU * s / segments), z),
                                  matrix)
                        for s in range(segments)]
            rings.append(ring)

            if sharp and len(ring) > 1:
                rings.append([self.vert(v.co) for v in ring])

        for lower, upper in zip(rings, rings[1:]):
            if lower[0].co == upper[0].co and len(lower) == len(upper) > 1:
                continue

            for s in range(segments):
                t = (s + 1) % segments
                if len(lower) == 1 and len(upper) == 1:
                    continue
                if len(lower) == 1:
                    self.face((lower[0], upper[t], upper[s]), smooth)
                elif len(upper) == 1:
                    self.face((lower[s], lower[t], upper[0]), smooth)
                else:
                    self.face((lower[s], lower[t], upper[t], upper[s]), smooth)

        if cap_bottom and len(rings[0]) > 1:
            self.face(list(reversed(rings[0])), smooth=False)

        if cap_top and len(rings[-1]) > 1:
            self.face(rings[-1], smooth=False)

    def cylinder(self, radius: float, depth: float, segments: int = 16,
                 matrix=Matrix(), smooth=True):
        h = depth * 0.5
        self.lathe([(radius, -h), (radius, h)], segments, matrix, smooth=smooth)

    def sphere(self, radius: float, segments: int = 24, rings: int = 12,
               matrix=Matrix()):
        profile = [(radius * math.sin(math.pi * k / rings),
                    -radius * math.cos(math.pi * k / rings))
                   for k in range(rings + 1)]
        self.lathe(profile, segments, matrix, cap_bottom=False, cap_top=False)

    def torus(self, major: float, minor: float, segments: int = 48,
              sides: int = 10, matrix=Matrix()):
        rings = []
        for s in range(segments):
            angle = TAU * s / segments
            centre = Vector((math.cos(angle), math.sin(angle), 0.0))
            ring = []
            for k in range(sides):
                phi = TAU * k / sides
                point = centre * (major + minor * math.cos(phi))
                point.z = minor * math.sin(phi)
                ring.append(self.vert(point, matrix))
            rings.append(ring)

        for s in range(segments):
            a, b = rings[s], rings[(s + 1) % segments]
            for k in range(sides):
                m = (k + 1) % sides
                self.face((a[k], b[k], b[m], a[m]), smooth=True)

    def rod(self, start, end, radius: float, segments: int = 10):
        start, end = Vector(start), Vector(end)
        direction = end - start
        rotation = direction.to_track_quat("Z", "Y").to_matrix().to_4x4()
        matrix = Matrix.Translation((start + end) * 0.5) @ rotation
        self.cylinder(radius, direction.length, segments, matrix)

    def annulus(self, outer, inner, depth: float, matrix=Matrix()):
        """outer and inner: matching counter-clockwise outlines, joined by
        quads."""
        h = depth * 0.5
        ob = [self.vert((x, y, -h), matrix) for x, y in outer]
        ot = [self.vert((x, y, h), matrix) for x, y in outer]
        ib = [self.vert((x, y, -h), matrix) for x, y in inner]
        it = [self.vert((x, y, h), matrix) for x, y in inner]
        count = len(outer)

        for i in range(count):
            j = (i + 1) % count
            self.face((it[i], ot[i], ot[j], it[j]), smooth=False)
            self.face((ib[j], ob[j], ob[i], ib[i]), smooth=False)
            self.face((ob[i], ob[j], ot[j], ot[i]), smooth=False)
            self.face((ib[j], ib[i], it[i], it[j]), smooth=False)

    def finish(self, name: str) -> bpy.types.Mesh:
        mesh = bpy.data.meshes.new(name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        mesh.update()
        return mesh


def link(name: str, data, location=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0),
         parent=None, scale=None) -> bpy.types.Object:
    obj = bpy.data.objects.new(name, data)
    obj.location = location
    obj.rotation_euler = rotation
    if scale is not None:
        obj.scale = scale
    if parent is not None:
        obj.parent = parent
    bpy.context.scene.collection.objects.link(obj)
    return obj


def mesh_object(name: str, builder: Builder, materials, location=(0.0, 0.0, 0.0),
                rotation=(0.0, 0.0, 0.0), parent=None, bevel: float = 0.0):
    mesh = builder.finish(name)
    for material in materials:
        mesh.materials.append(material)
    obj = link(name, mesh, location, rotation, parent)

    if bevel > 0.0:
        modifier = obj.modifiers.new("Bevel", "BEVEL")
        modifier.width = bevel
        modifier.segments = 1
        modifier.limit_method = "ANGLE"

    return obj


def empty(name: str, location=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0),
          parent=None) -> bpy.types.Object:
    obj = link(name, None, location, rotation, parent)
    obj.empty_display_size = 0.1
    return obj


def simple(name: str, material, build, location=(0.0, 0.0, 0.0),
           rotation=(0.0, 0.0, 0.0), parent=None, bevel: float = 0.0):
    builder = Builder()
    build(builder)
    return mesh_object(name, builder, [material], location, rotation, parent,
                       bevel)


# --- Animation --------------------------------------------------------------


class Loop:
    """The one action every moving thing is keyed in."""

    def __init__(self):
        self.action = bpy.data.actions.new("Loop")
        self.action.use_frame_range = True
        self.action.frame_start = 0
        self.action.frame_end = LOOP_FRAMES
        self.action.use_cyclic = True

    def bind(self, owner):
        if owner.animation_data is None:
            owner.animation_data_create()
        owner.animation_data.action = self.action

    @staticmethod
    def interpolation(kind: str):
        bpy.context.preferences.edit.keyframe_new_interpolation_type = kind

    def spin(self, obj, turns: float, axis: int = 2, phase: float = 0.0):
        """A constant turn about a local axis, `turns` times per loop."""
        self.bind(obj)
        self.interpolation("LINEAR")
        obj.rotation_mode = "XYZ"
        rotation = list(obj.rotation_euler)

        for frame, amount in ((0, 0.0), (LOOP_FRAMES, 1.0)):
            rotation[axis] = phase + TAU * turns * amount
            obj.rotation_euler = rotation
            obj.keyframe_insert("rotation_euler", index=axis, frame=frame)

    def swing(self, obj, amplitude: float, cycles: int, axis: int = 2,
              offset: float = 0.0):
        """A swing between +amplitude and -amplitude, `cycles` times per loop,
        eased at each end."""
        self.bind(obj)
        self.interpolation("BEZIER")
        obj.rotation_mode = "XYZ"
        rotation = list(obj.rotation_euler)
        steps = cycles * 2

        for step in range(steps + 1):
            rotation[axis] = offset + (amplitude if step % 2 == 0 else -amplitude)
            obj.rotation_euler = rotation
            obj.keyframe_insert("rotation_euler", index=axis,
                                frame=LOOP_FRAMES * step / steps)

    def flicker(self, obj, keys: int, amount: float):
        self.bind(obj)
        self.interpolation("BEZIER")
        values = [(1.0 + RANDOM.uniform(-amount, amount),
                   1.0 + RANDOM.uniform(-amount, amount) * 1.8)
                  for _ in range(keys)]
        values.append(values[0])

        for index, (width, height) in enumerate(values):
            obj.scale = (width, width, height)
            obj.keyframe_insert("scale", frame=LOOP_FRAMES * index / keys)

        obj.scale = (1.0, 1.0, 1.0)


# --- Room -------------------------------------------------------------------


def build_room(m: Materials) -> None:
    x0, y0, h = ROOM_HALF_X, ROOM_HALF_Y, ROOM_HEIGHT

    walls = Builder()
    walls.box_at((0.0, y0 + WALL * 0.5, h * 0.5), (2 * x0 + 2 * WALL, WALL, h))
    walls.box_at((0.0, -y0 - WALL * 0.5, h * 0.5), (2 * x0 + 2 * WALL, WALL, h))
    walls.box_at((-x0 - WALL * 0.5, 0.0, h * 0.5), (WALL, 2 * y0, h))

    wy0, wy1 = WINDOW_Y
    wz0, wz1 = WINDOW_Z
    right = x0 + WALL * 0.5
    walls.box_at((right, (-y0 + wy0) * 0.5, h * 0.5), (WALL, wy0 + y0, h))
    walls.box_at((right, (y0 + wy1) * 0.5, h * 0.5), (WALL, y0 - wy1, h))
    walls.box_at((right, 0.0, wz0 * 0.5), (WALL, wy1 - wy0, wz0))
    walls.box_at((right, 0.0, (wz1 + h) * 0.5), (WALL, wy1 - wy0, h - wz1))
    mesh_object("Walls", walls, [m.plaster])

    ceiling = Builder()
    ceiling.box_at((0.0, 0.0, h + 0.05), (2 * x0 + 2 * WALL, 2 * y0 + 2 * WALL, 0.1))
    mesh_object("Ceiling", ceiling, [m.ceiling])

    beams = Builder()
    for k in range(5):
        x = -x0 + 0.7 + k * 1.4
        beams.box_at((x, 0.0, h - 0.11), (0.2, 2 * y0, 0.22))
    beams.box_at((0.0, y0 - 0.1, h - 0.08), (2 * x0, 0.2, 0.16))
    beams.box_at((0.0, -y0 + 0.1, h - 0.08), (2 * x0, 0.2, 0.16))
    mesh_object("Beams", beams, [m.dark_wood], bevel=0.012)

    skirting = Builder()
    skirting.box_at((0.0, y0 - 0.01, 0.06), (2 * x0, 0.02, 0.12))
    skirting.box_at((-x0 + 0.01, 0.0, 0.06), (0.02, 2 * y0, 0.12))
    skirting.box_at((0.0, -y0 + 0.01, 0.06), (2 * x0, 0.02, 0.12))
    mesh_object("Skirting", skirting, [m.dark_wood])

    build_floor(m)
    build_window(m)


def build_floor(m: Materials) -> None:
    floor = Builder()
    floor.material = 0
    floor.box_at((0.0, 0.0, -0.06), (2 * ROOM_HALF_X, 2 * ROOM_HALF_Y, 0.1))

    width = 0.19
    gap = 0.004
    count = int(2 * ROOM_HALF_X / width)

    for k in range(count):
        x = -ROOM_HALF_X + width * (k + 0.5)
        y = -ROOM_HALF_Y
        while y < ROOM_HALF_Y - 1e-3:
            length = min(RANDOM.uniform(1.2, 2.6), ROOM_HALF_Y - y)
            floor.material = 1 + RANDOM.randrange(3)
            floor.box_at((x, y + length * 0.5, -0.006),
                         (width - gap, length - gap, 0.012))
            y += length

    mesh_object("Floor", floor, [m.dark_wood, *m.planks])

    rug = Builder()
    rug.lathe([(0.0, 0.0), (1.05, 0.0), (1.1, 0.004, True), (1.1, 0.008),
               (0.0, 0.008)], 48, Matrix.Translation((*TABLE_CENTRE, 0.0)),
              cap_bottom=False, cap_top=False, smooth=False)
    rug.material = 1
    rug.torus(0.97, 0.022, 48, 6,
              Matrix.Translation((*TABLE_CENTRE, 0.0))
              @ Matrix.Diagonal((1.0, 1.0, 0.25, 1.0)))
    mesh_object("Rug", rug, [m.rug, m.rug_border])


def build_window(m: Materials) -> None:
    x = ROOM_HALF_X
    wy0, wy1 = WINDOW_Y
    wz0, wz1 = WINDOW_Z
    frame = Builder()
    depth = WALL + 0.04
    bar = 0.06
    mid = WALL * 0.5

    frame.box_at((x + mid, wy0 + bar * 0.5, (wz0 + wz1) * 0.5), (depth, bar, wz1 - wz0))
    frame.box_at((x + mid, wy1 - bar * 0.5, (wz0 + wz1) * 0.5), (depth, bar, wz1 - wz0))
    frame.box_at((x + mid, 0.0, wz1 - bar * 0.5), (depth, wy1 - wy0, bar))
    frame.box_at((x + mid, 0.0, wz0 + bar * 0.5), (depth, wy1 - wy0, bar))
    frame.box_at((x - 0.05, 0.0, wz0 - 0.02), (0.16, wy1 - wy0 + 0.2, 0.04))

    for k in (1, 2):
        y = wy0 + (wy1 - wy0) * k / 3
        frame.box_at((x + mid + 0.04, y, (wz0 + wz1) * 0.5), (0.04, 0.03, wz1 - wz0))

    for k in (1, 2, 3):
        z = wz0 + (wz1 - wz0) * k / 4
        frame.box_at((x + mid + 0.04, 0.0, z), (0.04, wy1 - wy0, 0.03))

    mesh_object("WindowFrame", frame, [m.dark_wood], bevel=0.006)


# --- Workbench --------------------------------------------------------------


def build_workbench(m: Materials) -> None:
    (x0, x1), (y0, y1) = BENCH_X, BENCH_Y
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    top = Builder()
    top.box_at((cx, cy, BENCH_TOP - 0.03), (x1 - x0, y1 - y0, 0.06))
    mesh_object("BenchTop", top, [m.bench_wood], bevel=0.006)

    frame = Builder()
    for x in (x0 + 0.06, x1 - 0.06):
        for y in (y0 + 0.06, y1 - 0.06):
            frame.box_at((x, y, (BENCH_TOP - 0.06) * 0.5), (0.08, 0.08, BENCH_TOP - 0.06))
    frame.box_at((cx, cy, 0.18), (x1 - x0 - 0.1, y1 - y0 - 0.1, 0.03))
    frame.box_at((cx, y0 + 0.04, BENCH_TOP - 0.11), (x1 - x0 - 0.1, 0.03, 0.1))
    mesh_object("BenchFrame", frame, [m.dark_wood], bevel=0.005)

    drawers = Builder()
    for k in range(3):
        x = x0 + 0.5 + k * 0.6
        drawers.box_at((x, y0 + 0.02, BENCH_TOP - 0.2), (0.5, 0.02, 0.14))
        drawers.material = 1
        drawers.sphere(0.013, 12, 6, Matrix.Translation((x, y0 + 0.0, BENCH_TOP - 0.2)))
        drawers.material = 0
    mesh_object("Drawers", drawers, [m.walnut, m.brass], bevel=0.004)

    board = Builder()
    board.box_at((cx, ROOM_HALF_Y - 0.015, 1.5), (x1 - x0 - 0.2, 0.03, 0.8))
    mesh_object("ToolBoard", board, [m.dark_wood], bevel=0.004)

    hanging = Builder()
    for k in range(9):
        x = x0 + 0.3 + k * 0.28
        y = ROOM_HALF_Y - 0.04
        hanging.material = 0
        hanging.rod((x, y + 0.02, 1.78), (x, y - 0.03, 1.78), 0.005, 6)
        length = 0.18 + 0.12 * ((k * 7) % 3)
        hanging.material = 1 + k % 2
        hanging.box_at((x, y - 0.01, 1.76 - length * 0.5), (0.025, 0.012, length))
        hanging.box_at((x, y - 0.01, 1.76 - length), (0.07, 0.014, 0.03))
    mesh_object("HangingTools", hanging, [m.steel, m.iron, m.old_brass])

    build_desk_lamp(m)
    build_bench_clutter(m)
    build_bell_jar(m)
    build_potions(m)
    build_perch(m)


def build_desk_lamp(m: Materials) -> None:
    base = Vector((-0.45, 2.8, BENCH_TOP))
    lamp = Builder()
    lamp.lathe([(0.0, 0.0), (0.11, 0.0), (0.11, 0.015, True), (0.08, 0.03),
                (0.02, 0.04, True), (0.0, 0.04)], 32, Matrix.Translation(base))
    elbow = base + Vector((-0.06, -0.05, 0.46))
    head = elbow + Vector((0.12, -0.2, 0.06))
    lamp.rod(base + Vector((0.0, 0.0, 0.03)), elbow, 0.011)
    lamp.rod(elbow, head, 0.009)
    lamp.sphere(0.02, 16, 8, Matrix.Translation(elbow))
    lamp.material = 1
    lamp.rod(base + Vector((0.025, 0.0, 0.03)), elbow + Vector((0.02, 0.0, -0.02)),
             0.003, 6)

    aim_at = Vector((-0.4, 2.45, BENCH_TOP))
    direction = (aim_at - head).normalized()
    shade = Matrix.Translation(head) @ direction.to_track_quat("-Z", "Y").to_matrix().to_4x4()
    lamp.material = 0
    lamp.lathe([(0.11, -0.12), (0.1, -0.11), (0.045, -0.01), (0.03, 0.0, True),
                (0.0, 0.01)], 32, shade, cap_bottom=False)
    lamp.material = 2
    lamp.lathe([(0.0, -0.11), (0.1, -0.11), (0.042, -0.012), (0.0, -0.012)], 32,
               shade, cap_bottom=False, cap_top=False, smooth=False)
    lamp.material = 3
    lamp.sphere(0.03, 16, 8, shade @ Matrix.Translation((0.0, 0.0, -0.06)))
    mesh_object("DeskLamp", lamp, [m.brass, m.copper, m.iron, m.bulb])

    light_position = shade @ Vector((0.0, 0.0, -0.1))
    spot = link_light("DeskLampSpot", "SPOT", (1.0, 0.78, 0.5),
                      watts_for_candela(LAMP_CANDELA), location=light_position)
    spot.data.spot_size = 2.0 * LAMP_OUTER
    spot.data.spot_blend = 1.0 - LAMP_INNER / LAMP_OUTER
    aim(spot, direction)


def gear_outline(teeth: int, module: float):
    pitch = module * teeth * 0.5
    tip, root = pitch + module, pitch - 1.25 * module
    points = []
    for k in range(teeth):
        for fraction, radius in ((-0.5, root), (-0.28, root), (-0.14, tip),
                                 (0.14, tip), (0.28, root)):
            angle = TAU * (k + fraction) / teeth
            points.append((radius * math.cos(angle), radius * math.sin(angle)))
    return points


def build_gear(builder: Builder, teeth: int, module: float, depth: float,
               spokes: int = 0, matrix=Matrix(), hub: float = 0.0):
    outline = gear_outline(teeth, module)
    root = module * teeth * 0.5 - 1.25 * module
    hub = hub or max(0.012, root * 0.22)

    if spokes and root > 0.06:
        rim = root - max(0.012, root * 0.16)
        inner = [Vector((x, y)).normalized() * rim for x, y in outline]
        builder.annulus(outline, [tuple(v) for v in inner], depth, matrix)
        for s in range(spokes):
            angle = TAU * (s + 0.5) / spokes
            centre = Vector((math.cos(angle), math.sin(angle), 0.0)) * (rim + hub) * 0.5
            builder.box((rim - hub + 0.01, root * 0.12 + 0.006, depth * 0.7),
                        matrix @ Matrix.Translation(centre)
                        @ Matrix.Rotation(angle, 4, "Z"))
    else:
        builder.prism(outline, depth, matrix)

    builder.cylinder(hub, depth * 1.6, 16, matrix)


def build_bench_clutter(m: Materials) -> None:
    z = BENCH_TOP

    hammer = Builder()
    hammer.material = 0
    hammer.box((0.26, 0.026, 0.022), Matrix.Translation((0.0, 0.0, 0.011)))
    hammer.material = 1
    hammer.box((0.03, 0.1, 0.03), Matrix.Translation((0.12, 0.0, 0.015)))
    mesh_object("Hammer", hammer, [m.walnut, m.iron], location=(-0.25, 2.32, z),
                rotation=(0.0, 0.0, 0.5))

    wrench = Builder()
    wrench.box((0.2, 0.022, 0.006), Matrix.Translation((0.0, 0.0, 0.003)))
    jaw = [(0.0, -0.02), (0.035, -0.022), (0.035, -0.008), (0.012, -0.008),
           (0.012, 0.008), (0.035, 0.008), (0.035, 0.022), (0.0, 0.02)]
    wrench.prism(jaw, 0.006, Matrix.Translation((0.095, 0.0, 0.003)))
    wrench.cylinder(0.02, 0.006, 16, Matrix.Translation((-0.105, 0.0, 0.003)))
    mesh_object("Wrench", wrench, [m.steel], location=(0.42, 2.27, z),
                rotation=(0.0, 0.0, -0.3))

    for index, (x, y, angle, material) in enumerate(
            [(-0.5, 2.3, 1.2, m.books[0]), (-0.42, 2.26, 1.5, m.books[3])]):
        driver = Builder()
        driver.material = 0
        driver.lathe([(0.0, -0.06), (0.014, -0.055), (0.016, -0.02), (0.014, 0.04),
                      (0.0, 0.045)], 12, Matrix.Rotation(math.pi * 0.5, 4, "Y"))
        driver.material = 1
        driver.lathe([(0.003, 0.045), (0.003, 0.15), (0.0, 0.16)], 8,
                     Matrix.Rotation(math.pi * 0.5, 4, "Y"), cap_top=False)
        mesh_object(f"Screwdriver{index + 1}", driver, [material, m.steel],
                    location=(x, y, z + 0.016), rotation=(0.0, 0.0, angle))

    vice = Builder()
    vice.box_at((0.0, 0.0, 0.05), (0.18, 0.08, 0.1))
    vice.box_at((0.0, -0.08, 0.07), (0.18, 0.05, 0.06))
    vice.rod((0.0, -0.22, 0.07), (0.0, -0.1, 0.07), 0.008)
    vice.rod((-0.06, -0.21, 0.07), (0.06, -0.21, 0.07), 0.005)
    mesh_object("Vice", vice, [m.iron], location=(-1.4, 2.3, z))

    gear_data = []
    for index, (teeth, spokes) in enumerate([(14, 0), (22, 4), (30, 5), (9, 0)]):
        builder = Builder()
        build_gear(builder, teeth, 0.004, 0.004, spokes)
        gear_data.append(builder.finish(f"LooseGear{index + 1}"))
        gear_data[-1].materials.append([m.brass, m.steel, m.old_brass, m.brass][index])

    placements = [(0.0, 2.22, 0.3, 0), (0.08, 2.35, 1.0, 1), (-0.1, 2.42, 2.0, 2),
                  (0.62, 2.62, 0.4, 3), (0.55, 2.36, 2.5, 0), (-0.05, 2.62, 0.7, 2),
                  (0.15, 2.2, 1.3, 3)]
    for index, (x, y, angle, kind) in enumerate(placements):
        link(f"LooseGear{index + 1}", gear_data[kind], (x, y, z + 0.0035),
             (0.0, 0.0, angle))

    screw = Builder()
    screw.material = 0
    screw.lathe([(0.0, 0.0), (0.0045, 0.0), (0.0045, 0.003, True), (0.0, 0.0035)],
                10, Matrix.Rotation(math.pi * 0.5, 4, "Y"))
    screw.lathe([(0.002, 0.0), (0.002, -0.022), (0.0, -0.026)], 8,
                Matrix.Rotation(math.pi * 0.5, 4, "Y"), cap_bottom=False)
    screw_mesh = screw.finish("Screw")
    screw_mesh.materials.append(m.steel)

    for index in range(14):
        x = RANDOM.uniform(-0.3, 0.65)
        y = RANDOM.uniform(2.2, 2.4)
        link(f"Screw{index + 1}", screw_mesh, (x, y, z + 0.0045),
             (0.0, 0.0, RANDOM.uniform(0.0, TAU)))

    papers = Builder()
    papers.box_at((0.0, 0.0, 0.001), (0.3, 0.21, 0.002))
    papers.box_at((0.05, 0.03, 0.003), (0.3, 0.21, 0.002), (0.0, 0.0, 0.25))
    mesh_object("Papers", papers, [m.paper], location=(-0.05, 2.7, z),
                rotation=(0.0, 0.0, 0.1))

    book = Builder()
    book.material = 0
    book.box_at((0.0, 0.0, 0.004), (0.3, 0.22, 0.008))
    book.material = 1
    book.box_at((-0.075, 0.0, 0.018), (0.14, 0.2, 0.022), (0.0, -0.05, 0.0))
    book.box_at((0.075, 0.0, 0.018), (0.14, 0.2, 0.022), (0.0, 0.05, 0.0))
    mesh_object("OpenBook", book, [m.books[2], m.pages], location=(0.55, 2.82, z),
                rotation=(0.0, 0.0, -0.15))

    build_candle("WorkbenchCandle", Vector((-0.05, 2.62, z)), m, 0.16,
                 light=BENCH_CANDELA, shadows=False)


def bell_jar_profile(radius: float, height: float, wall: float):
    """A glass shell: the rim, up the outside to the top, down the inside."""
    steps = 10

    def dome(r: float):
        return [(r * math.cos(math.pi * 0.5 * k / steps),
                 height - radius + r * math.sin(math.pi * 0.5 * k / steps))
                for k in range(steps + 1)]

    inner = radius - wall
    return [(inner, 0.0), (radius, 0.0, True), *dome(radius),
            *reversed(dome(inner)), (inner, 0.0)]


def build_bell_jar(m: Materials) -> None:
    centre = Vector((-0.75, 2.5, BENCH_TOP))
    base = Builder()
    base.lathe([(0.0, 0.0), (0.16, 0.0), (0.16, 0.025, True), (0.145, 0.04, True),
                (0.0, 0.04)], 40, smooth=False)
    base.material = 1
    base.lathe([(0.0, 0.04), (0.04, 0.04), (0.04, 0.05, True), (0.0, 0.05)], 24)
    for k in range(3):
        angle = TAU * k / 3 + 0.4
        post = Vector((math.cos(angle), math.sin(angle), 0.0)) * 0.055
        base.rod(post + Vector((0.0, 0.0, 0.04)), post + Vector((0.0, 0.0, 0.13)), 0.004)
    base.lathe([(0.0, 0.125), (0.075, 0.125), (0.075, 0.132, True), (0.0, 0.132)], 32)
    mesh_object("BellJarBase", base, [m.walnut, m.brass], location=centre)

    balance = Builder()
    balance.torus(0.045, 0.0035, 40, 8)
    for k in range(3):
        angle = TAU * k / 3
        balance.box((0.045, 0.003, 0.002), Matrix.Rotation(angle, 4, "Z")
                    @ Matrix.Translation((0.0225, 0.0, 0.0)))
    for k in range(8):
        angle = TAU * k / 8
        balance.sphere(0.004, 8, 4, Matrix.Translation(
            (0.045 * math.cos(angle), 0.045 * math.sin(angle), 0.0)))
    balance.cylinder(0.003, 0.07, 8, Matrix.Translation((0.0, 0.0, -0.01)))
    wheel = mesh_object("BalanceWheel", balance, [m.brass],
                        location=centre + Vector((0.0, 0.0, 0.165)))
    LOOP.swing(wheel, 2.2, 40)

    spring = Builder()
    turns, points = 5, 160
    for k in range(points):
        a0, a1 = TAU * turns * k / points, TAU * turns * (k + 1) / points
        r0, r1 = 0.006 + 0.025 * k / points, 0.006 + 0.025 * (k + 1) / points
        spring.rod((r0 * math.cos(a0), r0 * math.sin(a0), 0.0),
                   (r1 * math.cos(a1), r1 * math.sin(a1), 0.0), 0.0009, 4)
    mesh_object("Hairspring", spring, [m.blued], location=centre + Vector((0.0, 0.0, 0.185)))

    for index, (teeth, offset, turns) in enumerate([(20, (0.06, 0.02), -8),
                                                    (10, (0.06 + 0.003 * 15, 0.02), 16)]):
        gear = Builder()
        build_gear(gear, teeth, 0.003, 0.004, spokes=4 if teeth > 12 else 0)
        obj = mesh_object(f"JarGear{index + 1}", gear, [m.steel if index else m.brass],
                          location=centre + Vector((*offset, 0.06)))
        phase = math.pi / teeth if index else 0.0
        LOOP.spin(obj, turns, phase=phase)

    jar = Builder()
    radius, height, wall = 0.135, 0.36, 0.004
    jar.lathe(bell_jar_profile(radius, height, wall), 64, cap_bottom=False,
              cap_top=False)
    mesh_object("BellJar", jar, [m.glass], location=centre + Vector((0.0, 0.0, 0.04)))

    knob = Builder()
    knob.lathe([(0.0, 0.0), (0.02, 0.0), (0.012, 0.012), (0.018, 0.03), (0.0, 0.042)], 24)
    mesh_object("BellJarKnob", knob, [m.glass],
                location=centre + Vector((0.0, 0.0, 0.04 + height)))


def build_potions(m: Materials) -> None:
    z = BENCH_TOP
    shapes = [
        ("RoundFlask", [(0.0, 0.0), (0.03, 0.0), (0.055, 0.03), (0.06, 0.06),
                        (0.05, 0.095), (0.016, 0.12), (0.014, 0.17, True),
                        (0.018, 0.175, True), (0.0, 0.175)], (0.85, 2.6), 0),
        ("TallBottle", [(0.0, 0.0), (0.035, 0.0), (0.038, 0.01), (0.038, 0.17),
                        (0.03, 0.2), (0.012, 0.22), (0.012, 0.26, True),
                        (0.0, 0.26)], (1.0, 2.78), 1),
        ("ConeFlask", [(0.0, 0.0), (0.06, 0.0), (0.062, 0.008), (0.02, 0.12),
                       (0.016, 0.13), (0.016, 0.17, True), (0.0, 0.17)],
         (1.05, 2.45), 2),
        ("Vial", [(0.0, 0.0), (0.016, 0.0), (0.02, 0.012), (0.02, 0.1),
                  (0.012, 0.11), (0.012, 0.125, True), (0.0, 0.125)],
         (0.78, 2.42), 3),
    ]

    for name, profile, (x, y), colour in shapes:
        flask = Builder()
        flask.lathe(profile, 40)
        mesh_object(name, flask, [m.potions[colour]], location=(x, y, z))
        top = max(p[1] for p in profile)
        neck = min(p[0] for p in profile[-3:-1])
        cork = Builder()
        cork.lathe([(0.0, -0.012), (neck * 0.9, -0.012), (neck * 1.2, 0.018),
                    (0.0, 0.02)], 16)
        mesh_object(f"{name}Cork", cork, [m.cork], location=(x, y, z + top))


def build_perch(m: Materials) -> None:
    base = Vector((0.25, 2.5, BENCH_TOP))
    perch = Builder()
    perch.lathe([(0.0, 0.0), (0.09, 0.0), (0.09, 0.02, True), (0.06, 0.035),
                 (0.012, 0.05, True), (0.0, 0.05)], 32)
    perch.cylinder(0.008, 0.26, 12, Matrix.Translation((0.0, 0.0, 0.17)))
    perch.rod((-0.09, 0.0, 0.3), (0.09, 0.0, 0.3), 0.009)
    perch.sphere(0.014, 12, 6, Matrix.Translation((-0.095, 0.0, 0.3)))
    perch.sphere(0.014, 12, 6, Matrix.Translation((0.095, 0.0, 0.3)))
    mesh_object("Perch", perch, [m.brass], location=base, rotation=(0.0, 0.0, -0.1))
    build_bird(m, base + Vector((0.0, 0.0, 0.309)), rotation=math.pi - 0.1)


# --- Mechanical bird ---------------------------------------------------------

BIRD_SCALE = 1.5
BIRD_BONES = [
    ("Root", None, (0.0, 0.0, 0.0), (0.0, 0.0, 0.03)),
    ("Body", "Root", (0.0, -0.01, 0.045), (0.0, 0.05, 0.07)),
    ("Head", "Body", (0.0, 0.045, 0.085), (0.0, 0.075, 0.11)),
    ("Tail", "Body", (0.0, -0.035, 0.05), (0.0, -0.09, 0.035)),
    ("WingL", "Body", (-0.026, 0.01, 0.075), (-0.026, 0.04, 0.075)),
    ("WingR", "Body", (0.026, 0.01, 0.075), (0.026, 0.04, 0.075)),
    ("Key", "Body", (0.0, -0.01, 0.098), (0.0, -0.01, 0.12)),
]


def bird_point(x, y, z):
    return Vector((x, y, z)) * BIRD_SCALE


def build_bird_mesh(m: Materials, groups) -> Builder:
    s = BIRD_SCALE
    bird = Builder()

    bird.group = groups["Root"]
    bird.material = 1
    for side in (-1, 1):
        bird.rod(bird_point(side * 0.012, 0.0, 0.0), bird_point(side * 0.012, 0.004, 0.04),
                 0.0025 * s, 6)
        for toe in (-0.5, 0.0, 0.5):
            bird.rod(bird_point(side * 0.012, 0.0, 0.0),
                     bird_point(side * 0.012 + 0.01 * math.sin(toe), 0.016 * math.cos(toe),
                                -0.004), 0.0018 * s, 5)

    bird.group = groups["Body"]
    bird.material = 0
    body = (Matrix.Translation(bird_point(0.0, 0.0, 0.07))
            @ Matrix.Rotation(-0.35, 4, "X")
            @ Matrix.Diagonal((0.032 * s, 0.055 * s, 0.034 * s, 1.0)))
    bird.sphere(1.0, 24, 12, body)
    bird.material = 1
    bird.torus(1.0, 0.06, 32, 6, body @ Matrix.Rotation(math.pi * 0.5, 4, "X"))
    bird.torus(1.0, 0.06, 32, 6, body)
    for k in range(5):
        angle = -0.7 + 0.35 * k
        rivet = body @ Vector((math.sin(angle), math.cos(angle) * 0.3, math.cos(angle)))
        bird.sphere(0.003 * s, 6, 4, Matrix.Translation(rivet))

    bird.group = groups["Head"]
    bird.material = 0
    head = bird_point(0.0, 0.065, 0.11)
    bird.sphere(0.024 * s, 20, 10, Matrix.Translation(head))
    bird.material = 1
    beak = Matrix.Translation(head + bird_point(0.0, 0.02, -0.004)) @ Matrix.Rotation(
        -math.pi * 0.5 + 0.15, 4, "X")
    bird.lathe([(0.0, 0.0), (0.008 * s, 0.0), (0.0, 0.03 * s)], 12, beak)
    bird.material = 2
    for side in (-1, 1):
        bird.sphere(0.0055 * s, 10, 6,
                    Matrix.Translation(head + bird_point(side * 0.019, 0.009, 0.006)))
    bird.material = 1
    bird.lathe([(0.0, 0.0), (0.004 * s, 0.0), (0.004 * s, 0.012 * s), (0.0, 0.016 * s)], 8,
               Matrix.Translation(head + bird_point(0.0, -0.006, 0.02))
               @ Matrix.Rotation(-0.5, 4, "X"))

    bird.group = groups["Tail"]
    bird.material = 0
    for k in range(5):
        angle = (k - 2) * 0.22
        feather = (Matrix.Translation(bird_point(0.0, -0.045, 0.052))
                   @ Matrix.Rotation(angle, 4, "Z")
                   @ Matrix.Rotation(0.25, 4, "X"))
        bird.box((0.012 * s, 0.07 * s, 0.003 * s),
                 feather @ Matrix.Translation((0.0, -0.035 * s, 0.0)))

    for side, name in ((-1, "WingL"), (1, "WingR")):
        bird.group = groups[name]
        for k in range(5):
            length = (0.085 - 0.012 * k) * s
            sweep = math.pi * 0.5 + 0.25 + 0.16 * k
            feather = (Matrix.Translation(bird_point(side * 0.026, 0.012, 0.075))
                       @ Matrix.Rotation(-side * sweep, 4, "Z")
                       @ Matrix.Translation((0.0, length * 0.5, 0.001 * k)))
            bird.material = 0 if k % 2 == 0 else 3
            bird.box((0.016 * s, length, 0.003 * s), feather)

    bird.group = groups["Key"]
    bird.material = 1
    key_base = bird_point(0.0, -0.01, 0.098)
    bird.cylinder(0.003 * s, 0.03 * s, 8, Matrix.Translation(key_base + bird_point(0, 0, 0.01)))
    bird.torus(0.012 * s, 0.0025 * s, 20, 6,
               Matrix.Translation(key_base + bird_point(0.0, 0.0, 0.035))
               @ Matrix.Rotation(math.pi * 0.5, 4, "Y"))
    return bird


def build_bird(m: Materials, base: Vector, rotation: float) -> None:
    data = bpy.data.armatures.new("BirdRig")
    rig = link("Bird", data, base, (0.0, 0.0, rotation))
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")

    for name, parent, head, tail in BIRD_BONES:
        bone = data.edit_bones.new(name)
        bone.head = bird_point(*head)
        bone.tail = bird_point(*tail)
        bone.roll = 0.0
        if parent is not None:
            bone.parent = data.edit_bones[parent]

    bpy.ops.object.mode_set(mode="OBJECT")

    groups = {name: index for index, (name, *_rest) in enumerate(BIRD_BONES)}
    builder = build_bird_mesh(m, groups)
    body = mesh_object("BirdBody", builder, [m.brass, m.copper, m.eye, m.old_brass],
                       parent=rig)
    for name, *_rest in BIRD_BONES:
        body.vertex_groups.new(name=name)
    modifier = body.modifiers.new("Armature", "ARMATURE")
    modifier.object = rig

    animate_bird(rig)


# Wing poses as (flap about the bone, sweep back about its up axis).
WINGS_FOLDED = (-0.95, 1.15)
WINGS_UP = (0.95, 0.15)
WINGS_DOWN = (-0.45, 0.3)


def bird_pose(body=0.0, head=(0.0, 0.0, 0.0), tail=0.0, wings=WINGS_FOLDED):
    return {
        "Body": (body, 0.0, 0.0),
        "Head": head,
        "Tail": (tail, 0.0, 0.0),
        "WingL": (0.0, wings[0], wings[1]),
        "WingR": (0.0, -wings[0], -wings[1]),
    }


# The bird flaps over this span of each camera pass, which holds the moment
# the camera reaches it (camera_key_seconds(CAMERA_BIRD_KEY)).
BIRD_FLAP = (13.0, 17.0)


def bird_timeline():
    """One camera pass: the bird dozes, stirs, wakes as its key winds, flaps,
    settles and dozes off again, ending where it started."""
    asleep = dict(body=0.18, head=(0.45, 0.0, 0.0), tail=-0.15)
    stirring = dict(body=0.16, head=(0.4, 0.0, 0.25), tail=-0.12)
    alert = dict(body=-0.1, head=(-0.15, 0.0, 0.0), tail=0.2)
    keys = [
        (0.0, bird_pose(**asleep)),
        (2.0, bird_pose(**asleep)),
        (3.0, bird_pose(**stirring)),
        (4.5, bird_pose(**stirring)),
        (5.5, bird_pose(**asleep)),
        (9.5, bird_pose(**asleep)),
        (10.5, bird_pose(body=0.05, head=(0.1, 0.0, 0.0))),
        (11.3, bird_pose(body=-0.05, head=(-0.2, 0.5, 0.1), tail=0.15)),
        (12.0, bird_pose(body=-0.05, head=(-0.2, -0.5, -0.1), tail=0.15)),
        (12.7, bird_pose(**alert)),
    ]

    time, up = BIRD_FLAP[0], True
    while time < BIRD_FLAP[1]:
        keys.append((time, bird_pose(body=-0.2 if up else -0.1, head=(-0.25, 0.0, 0.0),
                                     tail=0.35 if up else 0.05,
                                     wings=WINGS_UP if up else WINGS_DOWN)))
        time += 0.19
        up = not up

    keys += [
        (17.7, bird_pose(**alert, wings=(-0.5, 0.6))),
        (18.4, bird_pose(**alert)),
        (19.6, bird_pose(body=-0.05, head=(-0.1, 0.0, 0.0), tail=0.1)),
        (21.0, bird_pose(body=0.0, head=(0.0, 0.6, 0.0), tail=0.1)),
        (22.5, bird_pose(body=0.0, head=(0.1, -0.4, 0.2))),
        (24.5, bird_pose(body=0.05, head=(0.2, 0.0, 0.0))),
        (27.0, bird_pose(**asleep)),
        (CAMERA_PASS_SECONDS, bird_pose(**asleep)),
    ]
    return keys


# The wind-up key, in turns: still while the bird dozes, wound as it wakes,
# turning on while it flaps, then running back down to where it started.
BIRD_KEY_TURNS = [(0.0, 0.0), (9.5, 0.0), (12.7, 2.0), (BIRD_FLAP[1], 4.0),
                  (18.4, 4.2), (27.0, 0.0), (CAMERA_PASS_SECONDS, 0.0)]


def animate_bird(rig) -> None:
    assert BIRD_FLAP[0] < camera_key_seconds(CAMERA_BIRD_KEY) < BIRD_FLAP[1]
    LOOP.bind(rig)
    LOOP.interpolation("BEZIER")

    for start in range(0, LOOP_SECONDS, int(CAMERA_PASS_SECONDS)):
        for time, pose in bird_timeline():
            for bone_name, rotation in pose.items():
                bone = rig.pose.bones[bone_name]
                bone.rotation_mode = "XYZ"
                bone.rotation_euler = rotation
                bone.keyframe_insert("rotation_euler", frame=(start + time) * FPS)

        key = rig.pose.bones["Key"]
        key.rotation_mode = "XYZ"
        for time, turns in BIRD_KEY_TURNS:
            key.rotation_euler = (0.0, TAU * turns, 0.0)
            key.keyframe_insert("rotation_euler", index=1, frame=(start + time) * FPS)

    for bone in rig.pose.bones:
        bone.rotation_euler = (0.0, 0.0, 0.0)


# --- Candles -----------------------------------------------------------------


def build_candle(name: str, base: Vector, m: Materials, height: float, light=None,
                 holder: bool = True, shadows: bool = True):
    candle = Builder()
    if holder:
        candle.material = 2
        candle.lathe([(0.0, 0.0), (0.06, 0.0), (0.065, 0.008, True), (0.05, 0.012),
                      (0.02, 0.014, True), (0.022, 0.03, True), (0.0, 0.03)], 32)
        candle.torus(0.03, 0.004, 20, 6,
                     Matrix.Translation((0.07, 0.0, 0.03))
                     @ Matrix.Rotation(math.pi * 0.5, 4, "X"))
    bottom = 0.028 if holder else 0.0
    candle.material = 0
    drip = [(0.019, bottom), (0.019, bottom + height - 0.012),
            (0.017, bottom + height - 0.004, True), (0.012, bottom + height, True),
            (0.0, bottom + height - 0.006)]
    candle.lathe([(0.0, bottom)] + drip, 24)
    candle.material = 1
    candle.cylinder(0.0012, 0.014, 6,
                    Matrix.Translation((0.0, 0.0, bottom + height - 0.0)))
    mesh_object(name, candle, [m.wax, m.wick, m.brass], location=base)

    flame_base = base + Vector((0.0, 0.0, bottom + height + 0.004))
    flame = Builder()
    flame.lathe([(0.0, 0.0), (0.0045, 0.004), (0.0058, 0.011), (0.004, 0.022),
                 (0.0, 0.034)], 12, cap_bottom=False, cap_top=False)
    flame_object = mesh_object(f"{name}Flame", flame, [m.flame], location=flame_base)
    LOOP.flicker(flame_object, 72, 0.12)

    if light is not None:
        lamp = link_light(f"{name}Light", "POINT", (1.0, 0.62, 0.3),
                          watts_for_candela(light),
                          location=flame_base + Vector((0.0, 0.0, 0.016)))
        lamp.data.shadow_soft_size = 0.01
        # The renderer shadows one point light: this property (exported as
        # the node's extras) leaves the shadow to the candle that wants it.
        lamp["castsShadows"] = shadows
    return flame_object


# --- Orrery --------------------------------------------------------------------


def build_round_table(m: Materials) -> None:
    table = Builder()
    table.lathe([(0.0, TABLE_TOP - 0.045), (TABLE_RADIUS - 0.02, TABLE_TOP - 0.045),
                 (TABLE_RADIUS, TABLE_TOP - 0.03), (TABLE_RADIUS, TABLE_TOP - 0.01),
                 (TABLE_RADIUS - 0.01, TABLE_TOP, True), (0.0, TABLE_TOP)], 64,
                cap_bottom=False, cap_top=False)
    table.lathe([(0.0, 0.08), (0.07, 0.1), (0.05, 0.22), (0.06, 0.32), (0.04, 0.5),
                 (0.055, 0.62), (0.045, TABLE_TOP - 0.04), (0.0, TABLE_TOP - 0.04)], 32,
                cap_bottom=False, cap_top=False)
    for k in range(3):
        angle = TAU * k / 3 + 0.5
        foot = Vector((math.cos(angle), math.sin(angle), 0.0))
        table.rod(foot * 0.05 + Vector((0.0, 0.0, 0.16)), foot * 0.34 + Vector((0.0, 0.0, 0.03)),
                  0.022)
        table.sphere(0.03, 12, 6, Matrix.Translation(foot * 0.35 + Vector((0.0, 0.0, 0.03))))
    mesh_object("RoundTable", table, [m.walnut], location=(*TABLE_CENTRE, 0.0))


def build_orrery(m: Materials) -> None:
    centre = ORRERY_CENTRE
    base_z = TABLE_TOP - centre.z
    bottom_pole = -MERIDIAN_RADIUS

    stand = Builder()
    stand.lathe([(0.0, base_z), (0.15, base_z), (0.15, base_z + 0.018, True),
                 (0.11, base_z + 0.03), (0.04, base_z + 0.045, True),
                 (0.025, bottom_pole - 0.012), (0.03, bottom_pole - 0.004, True),
                 (0.0, bottom_pole - 0.004)], 48)
    stand.cylinder(0.009, -bottom_pole - 0.02, 16,
                   Matrix.Translation((0.0, 0.0, (bottom_pole - 0.02) * 0.5)))
    stand.torus(HORIZON_RADIUS, 0.011, 96, 10)
    stand.torus(HORIZON_RADIUS, 0.0055, 96, 8, Matrix.Translation((0.0, 0.0, 0.016)))
    for k in range(3):
        angle = TAU * k / 3 + math.pi / 6
        foot = Vector((math.cos(angle), math.sin(angle), 0.0)) * HORIZON_RADIUS
        stand.rod(foot, foot + Vector((0.0, 0.0, base_z + 0.01)), 0.0095)
        stand.lathe([(0.0, 0.0), (0.025, 0.0), (0.02, 0.012, True), (0.0, 0.014)], 16,
                    Matrix.Translation(foot + Vector((0.0, 0.0, base_z))))
    for k in range(24):
        angle = TAU * k / 24
        tick = Vector((math.cos(angle), math.sin(angle), 0.0)) * HORIZON_RADIUS
        stand.box((0.012, 0.004, 0.012 if k % 6 else 0.026),
                  Matrix.Translation(tick + Vector((0.0, 0.0, 0.012)))
                  @ Matrix.Rotation(angle, 4, "Z"))
    mesh_object("OrreryStand", stand, [m.brass], location=centre)

    sun = Builder()
    sun.sphere(0.06, 32, 16)
    mesh_object("OrrerySun", sun, [m.sun], location=centre)

    meridian = Builder()
    rotate_upright = Matrix.Rotation(math.pi * 0.5, 4, "X")
    meridian_tube = 0.0105
    meridian.torus(MERIDIAN_RADIUS, meridian_tube, 96, 12, rotate_upright)
    for k in range(36):
        angle = TAU * k / 36
        tick = (Vector((math.cos(angle), 0.0, math.sin(angle)))
                * (MERIDIAN_RADIUS + meridian_tube))
        meridian.box((0.004, 0.016, 0.004 if k % 3 else 0.014),
                     Matrix.Translation(tick) @ Matrix.Rotation(-angle, 4, "Y"))
    meridian.sphere(0.016, 16, 8, Matrix.Translation((0.0, 0.0, MERIDIAN_RADIUS + 0.012)))
    meridian.lathe([(0.0, 0.0), (0.006, 0.0), (0.0, 0.06)], 12,
                   Matrix.Translation((0.0, 0.0, MERIDIAN_RADIUS + 0.025)))
    for side in (-1, 1):
        meridian.rod((side * BAND_RADIUS, 0.0, 0.0), (side * MERIDIAN_RADIUS, 0.0, 0.0),
                     0.0075)
    ring = mesh_object("OrreryMeridian", meridian, [m.brass], location=centre)
    LOOP.spin(ring, 1)

    tilt = empty("OrreryBandTilt", rotation=(math.radians(23.4), 0.0, 0.0), parent=ring)
    band = Builder()
    band.torus(BAND_RADIUS, 0.008, 96, 10)
    for k in range(12):
        angle = TAU * (k + 0.5) / 12
        plaque = Vector((math.cos(angle), math.sin(angle), 0.0)) * BAND_RADIUS
        band.material = k % 2
        band.box((0.008, 0.045, 0.026),
                 Matrix.Translation(plaque) @ Matrix.Rotation(angle, 4, "Z"))
    band_object = mesh_object("OrreryBand", band, [m.brass, m.blued], parent=tilt)
    LOOP.spin(band_object, -2)

    planets = [
        (0.095, 0.014, 0, 7, 0.0),
        (0.14, 0.02, 1, 4, 1.3),
        (0.19, 0.022, 2, 3, 2.4),
        (0.235, 0.017, 3, 2, 4.1),
        (0.275, 0.03, 4, 1, 5.3),
    ]
    for index, (radius, size, material, turns, phase) in enumerate(planets):
        drop = 0.03 + 0.022 * index
        arm = Builder()
        arm.material = 0
        arm.cylinder(0.016, 0.012, 20, Matrix.Translation((0.0, 0.0, 0.0)))
        arm.rod((0.0, 0.0, 0.0), (radius, 0.0, 0.0), 0.005)
        arm.rod((radius, 0.0, -0.002), (radius, 0.0, drop - size), 0.004)
        arm.sphere(0.006, 10, 5, Matrix.Translation((radius, 0.0, 0.0)))
        arm_object = mesh_object(f"OrreryArm{index + 1}", arm, [m.brass],
                                 location=centre - Vector((0.0, 0.0, drop)))
        LOOP.spin(arm_object, turns, phase=phase)

        planet = Builder()
        planet.material = 0
        planet.sphere(size, 28, 14)
        if index == 4:
            planet.material = 1
            for band_z in (-0.4, 0.15, 0.5):
                ring_radius = size * math.sqrt(1.0 - band_z * band_z) * 1.005
                planet.torus(ring_radius, size * 0.06, 32, 4,
                             Matrix.Translation((0.0, 0.0, size * band_z)))
        planet_object = mesh_object(
            f"Planet{index + 1}", planet,
            [m.planets[material], m.old_brass], location=(radius, 0.0, drop),
            rotation=(0.15, 0.0, 0.0), parent=arm_object)
        LOOP.spin(planet_object, 6 + 2 * index)

        if index == 2:
            moon_arm = Builder()
            moon_arm.rod((0.0, 0.0, -size - 0.004), (0.0, 0.0, -size - 0.012), 0.003)
            moon_arm.rod((0.0, 0.0, -size - 0.012), (0.04, 0.0, -size - 0.012), 0.0028)
            moon_arm.rod((0.04, 0.0, -size - 0.012), (0.04, 0.0, -0.006), 0.0028)
            moon_arm.material = 1
            moon_arm.sphere(0.006, 12, 6, Matrix.Translation((0.04, 0.0, 0.0)))
            moon_object = mesh_object("EarthMoon", moon_arm, [m.brass, m.moonlet],
                                      location=(radius, 0.0, drop), parent=arm_object)
            LOOP.spin(moon_object, 12)

        if index == 4:
            ring_world = Builder()
            ring_world.torus(size * 1.7, size * 0.12, 48, 4,
                             Matrix.Diagonal((1.0, 1.0, 0.25, 1.0)))
            mesh_object("JupiterRing", ring_world, [m.old_brass],
                        location=(radius, 0.0, drop), rotation=(0.35, 0.0, 0.0),
                        parent=arm_object)

    # The one shadowed candle: it throws the orrery's shadows on the walls.
    build_candle("OrreryCandle", Vector((TABLE_CENTRE.x + 0.4, TABLE_CENTRE.y - 0.28,
                                        TABLE_TOP)), m, 0.19, light=CANDLE_CANDELA)


# --- Gear train ------------------------------------------------------------------

GEAR_MODULE = 0.011
GEAR_DEPTH = 0.016
GEAR_LAYERS = (0.03, 0.065)

# (name, teeth, layer, parent, angle from the parent in degrees, or None
# for a gear on the parent's shaft, spokes, material)
GEARS = [
    ("Drive", 36, 0, None, 0.0, 6, "brass"),
    ("Pinion", 12, 0, "Drive", 30.0, 0, "steel"),
    ("Wheel", 30, 1, "Pinion", None, 5, "brass"),
    ("Third", 18, 1, "Wheel", -20.0, 0, "copper"),
    ("Fourth", 15, 1, "Third", 40.0, 0, "steel"),
    ("Idler", 27, 0, "Pinion", 100.0, 6, "old_brass"),
    ("Counter", 18, 0, "Idler", 10.0, 4, "brass"),
]
DRIVE_TURNS = 3


def plan_gears():
    """Centre, turns per loop and phase of each gear, so that neighbours mesh:
    a tooth of one is in the gap of the other where they meet, and every gear
    turns a whole number of times per loop."""
    plan = {}
    for name, teeth, layer, parent, angle, spokes, material in GEARS:
        pitch = GEAR_MODULE * teeth * 0.5
        if parent is None:
            plan[name] = dict(teeth=teeth, layer=layer, centre=Vector((0.0, 0.0)),
                              turns=DRIVE_TURNS, phase=0.0, spokes=spokes,
                              material=material, pitch=pitch)
            continue

        other = plan[parent]
        if angle is None:
            plan[name] = dict(teeth=teeth, layer=layer, centre=other["centre"].copy(),
                              turns=other["turns"], phase=other["phase"], spokes=spokes,
                              material=material, pitch=pitch)
            continue

        direction = math.radians(angle)
        distance = other["pitch"] + pitch
        centre = other["centre"] + Vector((math.cos(direction), math.sin(direction))) * distance
        turns = -other["turns"] * other["teeth"] / teeth
        assert abs(turns - round(turns)) < 1e-9, f"{name} turns {turns} times"

        contact = (direction - other["phase"]) * other["teeth"] / TAU
        phase = direction + math.pi - (0.5 - contact) * TAU / teeth
        plan[name] = dict(teeth=teeth, layer=layer, centre=centre, turns=round(turns),
                          phase=phase, spokes=spokes, material=material, pitch=pitch)
    return plan


def build_gear_train(m: Materials) -> None:
    plan = plan_gears()
    low = Vector((min(g["centre"].x - g["pitch"] for g in plan.values()),
                  min(g["centre"].y - g["pitch"] for g in plan.values())))
    high = Vector((max(g["centre"].x + g["pitch"] for g in plan.values()),
                   max(g["centre"].y + g["pitch"] for g in plan.values())))
    middle = (low + high) * 0.5

    # The train's plane faces into the room from the left wall: its x along
    # the wall (world +y), its y up and its z out of the wall (world +x).
    wall = Matrix(((0.0, 0.0, 1.0, 0.0), (1.0, 0.0, 0.0, 0.0),
                   (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0)))
    origin = Vector((-ROOM_HALF_X + 0.04, 0.35, 1.5))
    train = empty("GearTrain", location=origin)
    train.rotation_euler = wall.to_euler()

    board = Builder()
    size = high - low + Vector((0.24, 0.24))
    board.box((size.x, size.y, 0.03), Matrix.Translation((0.0, 0.0, -0.015)))
    board.material = 1
    for corner in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        board.sphere(0.012, 10, 5, Matrix.Translation(
            (corner[0] * (size.x * 0.5 - 0.05), corner[1] * (size.y * 0.5 - 0.05), 0.004)))
    mesh_object("GearBoard", board, [m.walnut, m.brass], parent=train, bevel=0.008)

    materials = dict(brass=m.brass, steel=m.steel, copper=m.copper, old_brass=m.old_brass)
    axles = Builder()
    for name, gear in plan.items():
        centre = gear["centre"] - middle
        depth = GEAR_LAYERS[gear["layer"]]
        builder = Builder()
        build_gear(builder, gear["teeth"], GEAR_MODULE, GEAR_DEPTH, gear["spokes"])
        obj = mesh_object(f"Gear{name}", builder, [materials[gear["material"]]],
                          location=(centre.x, centre.y, depth), parent=train)
        LOOP.spin(obj, gear["turns"], phase=gear["phase"])
        axles.cylinder(0.007, depth + 0.022, 12,
                       Matrix.Translation((centre.x, centre.y, (depth + 0.022) * 0.5)))
    mesh_object("GearAxles", axles, [m.steel], parent=train)

    drive = plan["Drive"]
    crank = Builder()
    crank.box((0.2, 0.028, 0.012), Matrix.Translation((0.1, 0.0, 0.0)))
    crank.cylinder(0.022, 0.02, 20)
    crank.cylinder(0.008, 0.06, 12, Matrix.Translation((0.0, 0.0, -0.03)))
    crank.material = 1
    crank.lathe([(0.0, 0.0), (0.012, 0.0), (0.014, 0.03), (0.012, 0.09), (0.0, 0.1)], 16,
                Matrix.Translation((0.2, 0.0, 0.006)))
    crank_object = mesh_object("Crank", crank, [m.iron, m.walnut],
                               location=(*(drive["centre"] - middle), 0.1), parent=train)
    LOOP.spin(crank_object, drive["turns"], phase=drive["phase"] + 0.7)

    fourth = plan["Fourth"]
    flywheel = Builder()
    flywheel.torus(0.13, 0.012, 64, 10)
    for k in range(6):
        angle = TAU * k / 6
        flywheel.box((0.12, 0.01, 0.008), Matrix.Rotation(angle, 4, "Z")
                     @ Matrix.Translation((0.065, 0.0, 0.0)))
    flywheel.cylinder(0.02, 0.03, 16)
    flywheel.cylinder(0.007, 0.05, 12, Matrix.Translation((0.0, 0.0, -0.025)))
    fly_object = mesh_object("Flywheel", flywheel, [m.iron],
                             location=(*(fourth["centre"] - middle), 0.12), parent=train)
    LOOP.spin(fly_object, fourth["turns"])

    counter = plan["Counter"]
    dial = Builder()
    dial.lathe([(0.0, 0.0), (0.09, 0.0), (0.09, 0.004, True), (0.0, 0.004)], 48)
    dial.material = 1
    for k in range(12):
        angle = TAU * k / 12
        dial.box((0.016, 0.004, 0.002), Matrix.Translation(
            (0.075 * math.cos(angle), 0.075 * math.sin(angle), 0.005))
            @ Matrix.Rotation(angle, 4, "Z"))
    mesh_object("CounterDial", dial, [m.dial, m.ink],
                location=(*(counter["centre"] - middle), 0.04), parent=train)
    hand = Builder()
    hand.box((0.07, 0.006, 0.002), Matrix.Translation((0.035, 0.0, 0.0)))
    hand.cylinder(0.006, 0.004, 12)
    hand_object = mesh_object("CounterHand", hand, [m.blued],
                              location=(*(counter["centre"] - middle), 0.048), parent=train)
    LOOP.spin(hand_object, counter["turns"])

    sconce_base = Vector((-ROOM_HALF_X + 0.2, -0.75, 1.55))
    build_candle("SconceCandle", sconce_base, m, 0.14, light=SCONCE_CANDELA,
                 shadows=False)
    sconce = Builder()
    sconce.box_at((-0.19, 0.0, 0.0), (0.02, 0.1, 0.18))
    sconce.rod((-0.18, 0.0, -0.04), (0.0, 0.0, -0.01), 0.006)
    mesh_object("Sconce", sconce, [m.old_brass], location=sconce_base)


# --- Bellows ------------------------------------------------------------------------


BELLOWS_SPOT = Vector((-ROOM_HALF_X + 0.32, -0.6))
CRATE_HEIGHT = 0.42


def bellows_outline(count: int = 24):
    points = []
    for k in range(count):
        angle = TAU * k / count
        x, y = 0.16 * math.cos(angle), 0.26 * math.sin(angle) + 0.32
        if y < 0.32:
            x *= 0.35 + 0.65 * (y - 0.06) / 0.26
        points.append((x, y))
    return points


def build_bellows(m: Materials) -> None:
    outline = bellows_outline()
    builder = Builder()

    builder.material = 0
    builder.prism(outline, 0.02, Matrix.Translation((0.0, 0.0, 0.01)))
    builder.box_at((0.0, 0.62, 0.01), (0.05, 0.12, 0.02))
    first_top = len(builder.bm.verts)
    builder.prism(outline, 0.02, Matrix.Translation((0.0, 0.0, 0.15)))
    builder.box_at((0.0, 0.62, 0.15), (0.05, 0.12, 0.02))
    builder.material = 2
    for k in range(6):
        angle = TAU * k / 6
        builder.sphere(0.008, 8, 4, Matrix.Translation(
            (0.07 * math.cos(angle), 0.32 + 0.12 * math.sin(angle), 0.163)))
    top_vertices = list(range(first_top, len(builder.bm.verts)))

    builder.material = 1
    levels = [(0.02, 0.0), (0.04, -0.012), (0.06, 0.018), (0.08, -0.012), (0.1, 0.018),
              (0.12, -0.012), (0.14, 0.0)]
    first_leather = len(builder.bm.verts)
    rings = []
    for z, bulge in levels:
        ring = []
        for x, y in outline:
            direction = Vector((x, y - 0.3)).normalized()
            ring.append(builder.vert((x + direction.x * bulge, y + direction.y * bulge * 0.5, z)))
        rings.append(ring)
    for lower, upper in zip(rings, rings[1:]):
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            builder.face((lower[i], lower[j], upper[j], upper[i]), smooth=True)
    leather_vertices = list(range(first_leather, len(builder.bm.verts)))

    builder.material = 2
    builder.lathe([(0.0, -0.002), (0.025, -0.002), (0.012, 0.13), (0.008, 0.16, True),
                   (0.0, 0.16)], 16,
                  Matrix.Translation((0.0, 0.06, 0.04)) @ Matrix.Rotation(math.pi * 0.5, 4, "X"))

    mesh = builder.finish("Bellows")
    for material in (m.walnut, m.leather, m.brass):
        mesh.materials.append(material)
    obj = link("Bellows", mesh, (BELLOWS_SPOT.x, BELLOWS_SPOT.y - 0.33, CRATE_HEIGHT),
               (0.0, 0.0, 0.1))

    obj.shape_key_add(name="Basis")
    squeeze = obj.shape_key_add(name="Squeeze")
    hinge = Vector((0.0, 0.06, 0.08))
    angle = math.radians(-11.0)
    for index in top_vertices:
        co = squeeze.data[index].co
        squeeze.data[index].co = hinge + Matrix.Rotation(angle, 3, "X") @ (co - hinge)
    for index in leather_vertices:
        co = squeeze.data[index].co
        fraction = (co.z - 0.02) / 0.12
        moved = hinge + Matrix.Rotation(angle * fraction, 3, "X") @ (co - hinge)
        outward = Vector((co.x, co.y - 0.3, 0.0))
        moved += outward * 0.06 * math.sin(math.pi * fraction)
        squeeze.data[index].co = moved

    key = obj.data.shape_keys
    LOOP.bind(key)
    LOOP.interpolation("BEZIER")
    breaths = 12
    for step in range(breaths * 2 + 1):
        squeeze.value = 0.0 if step % 2 == 0 else 1.0
        squeeze.keyframe_insert("value", frame=LOOP_FRAMES * step / (breaths * 2))
    squeeze.value = 0.0

    crate = Builder()
    crate.box_at((0.0, 0.0, CRATE_HEIGHT * 0.5), (0.42, 0.82, CRATE_HEIGHT))
    crate.material = 1
    for z in (0.06, CRATE_HEIGHT - 0.06):
        crate.box_at((0.0, 0.0, z), (0.43, 0.83, 0.04))
    mesh_object("BellowsCrate", crate, [m.dark_wood, m.iron],
                location=(BELLOWS_SPOT.x, BELLOWS_SPOT.y, 0.0), rotation=(0.0, 0.0, 0.1),
                bevel=0.006)


# --- Shelves and clock -----------------------------------------------------------------


def build_shelves(m: Materials) -> None:
    x0, x1 = 1.55, 3.35
    depth = 0.3
    y = ROOM_HALF_Y - depth * 0.5
    shelves = Builder()
    for x in (x0, x1):
        shelves.box_at((x, y, 1.15), (0.03, depth, 2.3))
    levels = [0.08, 0.6, 1.1, 1.6, 2.1]
    for z in levels:
        shelves.box_at(((x0 + x1) * 0.5, y, z), (x1 - x0, depth, 0.03))
    shelves.box_at(((x0 + x1) * 0.5, ROOM_HALF_Y - 0.01, 1.15), (x1 - x0, 0.02, 2.3))
    mesh_object("Shelves", shelves, [m.dark_wood], bevel=0.004)

    book_meshes = []
    for index, material in enumerate(m.books):
        book = Builder()
        book.material = 0
        book.box_at((0.0, 0.0, 0.5), (1.0, 1.0, 1.0))
        book.material = 1
        book.box_at((0.0, 0.05, 0.5), (0.9, 0.92, 0.96))
        for z in (0.15, 0.85):
            book.material = 2
            book.box_at((0.0, -0.5, z), (1.02, 0.02, 0.03))
        mesh = book.finish(f"Book{index + 1}")
        for slot in (material, m.pages, m.old_brass):
            mesh.materials.append(slot)
        book_meshes.append(mesh)

    jar = Builder()
    jar.lathe([(0.0, 0.0), (0.05, 0.0), (0.055, 0.02), (0.055, 0.12), (0.04, 0.15),
               (0.035, 0.16, True), (0.04, 0.17, True), (0.0, 0.17)], 28)
    jar_mesh = jar.finish("Jar")
    jar_mesh.materials.append(m.stoneware)
    pot = Builder()
    pot.lathe([(0.0, 0.0), (0.04, 0.0), (0.06, 0.05), (0.055, 0.1), (0.03, 0.12),
               (0.032, 0.13, True), (0.0, 0.13)], 28)
    pot_mesh = pot.finish("GlazedPot")
    pot_mesh.materials.append(m.glaze)

    count = 0
    for level, z in enumerate(levels[:-1]):
        x = x0 + 0.04
        while x < x1 - 0.06:
            choice = RANDOM.random()
            if choice < 0.72 or level == 1:
                thickness = RANDOM.uniform(0.025, 0.055)
                height = RANDOM.uniform(0.2, 0.32)
                depth_book = RANDOM.uniform(0.16, 0.22)
                lean = 0.0
                if RANDOM.random() < 0.08 and x > x0 + 0.2:
                    lean = -0.25
                if x + thickness > x1 - 0.03:
                    break
                count += 1
                link(f"Book{count}", book_meshes[RANDOM.randrange(len(book_meshes))],
                     (x + thickness * 0.5, ROOM_HALF_Y - 0.03 - depth_book * 0.5, z + 0.015),
                     (0.0, lean, 0.0), scale=(thickness, depth_book, height))
                x += thickness + 0.002 + (0.05 if lean else 0.0)
            else:
                count += 1
                mesh = jar_mesh if choice < 0.88 else pot_mesh
                link(f"Jar{count}", mesh, (x + 0.065, y, z + 0.015))
                x += 0.14

    build_candle("ShelfCandle", Vector((x0 + 0.2, y - 0.04, levels[-1] + 0.015)), m, 0.1)

    for index, (dx, colour) in enumerate([(0.55, 0), (0.75, 2), (0.95, 1)]):
        bottle = Builder()
        bottle.lathe([(0.0, 0.0), (0.03, 0.0), (0.032, 0.012), (0.032, 0.11), (0.012, 0.14),
                      (0.012, 0.16, True), (0.0, 0.16)], 24)
        mesh_object(f"ShelfBottle{index + 1}", bottle, [m.potions[colour]],
                    location=(x0 + dx, y - 0.02, levels[-1] + 0.015))


def build_clock(m: Materials) -> None:
    base = Vector((-2.75, ROOM_HALF_Y - 0.17, 0.0))
    front = -0.13
    case = Builder()
    case.box_at((0.0, 0.0, 0.1), (0.54, 0.32, 0.2))
    case.box_at((0.0, 0.0, 0.11 + 0.6), (0.44, 0.26, 1.2))
    case.box_at((0.0, 0.0, 1.35), (0.5, 0.3, 0.1))
    case.box_at((0.0, 0.0, 1.66), (0.46, 0.28, 0.52))
    case.box_at((0.0, 0.0, 1.96), (0.52, 0.32, 0.08))
    case.box_at((0.0, 0.0, 2.03), (0.42, 0.26, 0.06))
    for side in (-1, 1):
        case.box_at((side * 0.21, front + 0.01, 0.75), (0.035, 0.04, 1.08))
    case.box_at((0.0, front + 0.01, 1.28), (0.44, 0.04, 0.05))
    case.box_at((0.0, front + 0.01, 0.22), (0.44, 0.04, 0.05))
    mesh_object("ClockCase", case, [m.walnut], location=base, bevel=0.006)

    window = Builder()
    window.box_at((0.0, -0.11, 0.75), (0.36, 0.004, 1.0))
    mesh_object("ClockGlass", window, [m.glass], location=base)

    # The pendulum swings behind the glass: the front of the trunk is open.
    hollow = Builder()
    hollow.box_at((0.0, 0.0, 0.75), (0.34, 0.2, 1.02))
    mesh_object("ClockTrunkBack", hollow, [m.dark_wood], location=base + Vector((0.0, 0.03, 0.0)))

    dial = Builder()
    dial.lathe([(0.0, 0.0), (0.17, 0.0), (0.17, 0.006, True), (0.0, 0.006)], 64,
               Matrix.Rotation(math.pi * 0.5, 4, "X"))
    dial.material = 1
    dial.torus(0.175, 0.008, 64, 8, Matrix.Rotation(math.pi * 0.5, 4, "X"))
    dial.material = 2
    for k in range(60):
        angle = TAU * k / 60
        long = k % 5 == 0
        dial.box((0.006 if long else 0.0025, 0.004, 0.024 if long else 0.01),
                 Matrix.Translation((0.145 * math.sin(angle), 0.004 - 0.006,
                                     0.145 * math.cos(angle)))
                 @ Matrix.Rotation(-angle, 4, "Y"))
    dial_centre = base + Vector((0.0, front - 0.012, 1.66))
    mesh_object("ClockDial", dial, [m.dial, m.brass, m.ink], location=dial_centre)

    def hand(name, length, width, angle, offset):
        builder = Builder()
        builder.box((width, 0.003, length), Matrix.Translation((0.0, 0.0, length * 0.42)))
        builder.cylinder(0.008, 0.004, 12, Matrix.Rotation(math.pi * 0.5, 4, "X"))
        return mesh_object(name, builder, [m.blued],
                           location=dial_centre + Vector((0.0, -offset, 0.0)),
                           rotation=(0.0, angle, 0.0))

    hand("HourHand", 0.09, 0.012, math.radians(10.0 * 30.0 + 5.0), 0.008)
    hand("MinuteHand", 0.13, 0.008, math.radians(10.0 * 6.0), 0.012)
    seconds = Builder()
    seconds.box((0.0025, 0.002, 0.14), Matrix.Translation((0.0, 0.0, 0.05)))
    seconds.cylinder(0.005, 0.003, 10, Matrix.Rotation(math.pi * 0.5, 4, "X"))
    second_hand = mesh_object("SecondHand", seconds, [m.brass],
                              location=dial_centre + Vector((0.0, -0.016, 0.0)))
    LOOP.bind(second_hand)
    LOOP.interpolation("CONSTANT")
    second_hand.rotation_mode = "XYZ"
    for tick in range(LOOP_SECONDS + 1):
        second_hand.rotation_euler = (0.0, TAU * tick / LOOP_SECONDS, 0.0)
        second_hand.keyframe_insert("rotation_euler", index=1, frame=tick * FPS)

    pendulum = Builder()
    pendulum.box((0.012, 0.004, 0.78), Matrix.Translation((0.0, 0.0, -0.39)))
    pendulum.lathe([(0.0, -0.012), (0.075, -0.008), (0.08, 0.0, True), (0.075, 0.008),
                    (0.0, 0.012)], 40,
                   Matrix.Translation((0.0, 0.0, -0.8)) @ Matrix.Rotation(math.pi * 0.5, 4, "X"))
    pivot = base + Vector((0.0, -0.02, 1.25))
    pendulum_object = mesh_object("Pendulum", pendulum, [m.brass], location=pivot)
    LOOP.swing(pendulum_object, math.radians(7.0), LOOP_SECONDS // 2, axis=1)


# --- Lights and camera ----------------------------------------------------------------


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


def strength_for_lux(lux: float) -> float:
    return lux / LUMENS_PER_WATT


def watts_for_candela(candela: float) -> float:
    return candela * 4.0 * math.pi / LUMENS_PER_WATT


def build_moonlight() -> None:
    moon = link_light("Moonlight", "SUN", (0.62, 0.74, 1.0), strength_for_lux(MOON_LUX))
    aim(moon, (-0.8, 0.12, -0.52))


def closed_spline(points, u: float) -> Vector:
    count = len(points)
    index = math.floor(u)
    t = u - index
    p0, p1, p2, p3 = (Vector(points[(index + k) % count]) for k in (-1, 0, 1, 2))
    return 0.5 * ((2.0 * p1) + (-p0 + p2) * t
                  + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t * t
                  + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t * t * t)


def camera_key_seconds(index: int) -> float:
    return sum(seconds for seconds, _eye, _target in CAMERA_KEYS[:index])


def camera_pace_at_key(index: int) -> float:
    """Keys per second as the camera passes a key, the same on both legs so
    that it never jolts: CAMERA_EASE slower than the legs' mean pace."""
    count = len(CAMERA_KEYS)
    legs = CAMERA_KEYS[(index - 1) % count][0] + CAMERA_KEYS[index % count][0]
    return (1.0 - CAMERA_EASE) * 2.0 / legs


def camera_spline_position(seconds: float) -> float:
    """Where on the spline the camera is a time into its pass: each leg is a
    cubic from one key to the next with the pace camera_pace_at_key gives at
    both ends."""
    index = 0
    while index + 1 < len(CAMERA_KEYS) and camera_key_seconds(index + 1) <= seconds:
        index += 1

    leg = CAMERA_KEYS[index][0]
    t = (seconds - camera_key_seconds(index)) / leg
    start = camera_pace_at_key(index) * leg
    end = camera_pace_at_key(index + 1) * leg
    return (index + (t ** 3 - 2.0 * t * t + t) * start + (3.0 * t * t - 2.0 * t ** 3)
            + (t ** 3 - t * t) * end)


def build_camera() -> None:
    camera = bpy.data.cameras.new("WorkshopCamera")
    camera.sensor_fit = "VERTICAL"
    camera.angle_y = math.radians(46.0)
    camera.clip_start = 0.03
    camera.clip_end = 40.0

    obj = bpy.data.objects.new("WorkshopCamera", camera)
    obj.rotation_mode = "QUATERNION"
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.scene.camera = obj

    LOOP.bind(obj)
    LOOP.interpolation("LINEAR")
    assert math.isclose(camera_key_seconds(len(CAMERA_KEYS)), CAMERA_PASS_SECONDS)
    eyes = [eye for _, eye, _ in CAMERA_KEYS]
    targets = [target for _, _, target in CAMERA_KEYS]
    previous = None

    for frame in range(LOOP_FRAMES + 1):
        u = camera_spline_position((frame / FPS) % CAMERA_PASS_SECONDS)
        eye = closed_spline(eyes, u)
        target = closed_spline(targets, u)
        rotation = (target - eye).to_track_quat("-Z", "Y")
        if previous is not None and rotation.dot(previous) < 0.0:
            rotation.negate()
        previous = rotation
        obj.location = eye
        obj.rotation_quaternion = rotation
        obj.keyframe_insert("location", frame=frame)
        obj.keyframe_insert("rotation_quaternion", frame=frame)


def configure_scene() -> None:
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.frame_start = 0
    scene.frame_end = LOOP_FRAMES
    scene.frame_set(0)

    world = bpy.data.worlds.new("Night")
    world.color = (0.004, 0.006, 0.012)
    scene.world = world


LOOP = Loop()


def main() -> None:
    m = Materials()
    build_room(m)
    build_moonlight()
    build_workbench(m)
    build_round_table(m)
    build_orrery(m)
    build_gear_train(m)
    build_bellows(m)
    build_shelves(m)
    build_clock(m)
    build_camera()
    configure_scene()


main()
