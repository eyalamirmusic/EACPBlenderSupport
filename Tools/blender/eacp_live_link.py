"""eacp Live Link: export the scene to a folder the eacp Viewer watches.

Every save (or the panel's button) exports the scene as a .glb with the pinned
settings of export_gltf.py into the live-link folder, writing it beside the
folder first and renaming it into place, so the Viewer never reads half a file.
Run the Viewer with --live-link (the default folder) or --watch <folder>; it
reloads the model and keeps its camera.

Install: Preferences > Add-ons > Install from Disk, pick this file, then set the
add-on's "Export script" preference to Tools/blender/export_gltf.py in the
EACPBlenderSupport checkout (or install export_gltf.py beside it). For one
session without installing:

    blender scene.blend --python Tools/blender/eacp_live_link.py

The panel is in the 3D Viewport's sidebar (N), under "eacp".
"""

import importlib.util
import os
import tempfile
import time
from pathlib import Path

import bpy
from bpy.app.handlers import persistent
from bpy.props import BoolProperty, IntProperty, PointerProperty, StringProperty

bl_info = {
    "name": "eacp Live Link",
    "author": "EACPBlenderSupport",
    "version": (1, 0, 0),
    "blender": (3, 6, 0),
    "location": "3D Viewport > Sidebar > eacp",
    "description": "Export to a folder the eacp Viewer watches, on save or on demand",
    "category": "Import-Export",
}

STAGING_FOLDER = ".partial"
_export_module = None


def default_folder() -> Path:
    # The Viewer's BlenderSupport::defaultLiveLinkFolder(): <temp>/eacp_live_link.
    return Path(tempfile.gettempdir()) / "eacp_live_link"


def is_installed_addon() -> bool:
    return __name__ != "__main__"


def preferences():
    if not is_installed_addon():
        return None

    addon = bpy.context.preferences.addons.get(__name__)
    return addon.preferences if addon else None


def export_script_candidates() -> list[Path]:
    candidates = [Path(__file__).resolve().with_name("export_gltf.py")]
    prefs = preferences()

    if prefs and prefs.export_script:
        candidates.insert(0, Path(bpy.path.abspath(prefs.export_script)))

    return candidates


def export_module():
    global _export_module

    if _export_module is not None:
        return _export_module

    for candidate in export_script_candidates():
        if candidate.is_file():
            spec = importlib.util.spec_from_file_location("eacp_export_gltf", candidate)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            _export_module = module
            return module

    raise FileNotFoundError(
        "eacp Live Link needs Tools/blender/export_gltf.py: set it in the add-on's "
        "preferences or install it beside the add-on"
    )


def live_link_folder(settings) -> Path:
    if settings.folder:
        return Path(bpy.path.abspath(settings.folder))

    return default_folder()


def export_name() -> str:
    if bpy.data.filepath:
        return Path(bpy.data.filepath).stem

    return "untitled"


def live_export(scene) -> Path:
    settings = scene.eacp_live_link
    folder = live_link_folder(settings)
    staging = folder / STAGING_FOLDER
    staging.mkdir(parents=True, exist_ok=True)

    name = f"{export_name()}.glb"
    partial = staging / name
    target = folder / name

    module = export_module()
    module.export_glb(
        partial, settings.selected_only, compact=compact_export(module, settings)
    )
    os.replace(partial, target)
    return target


def compact_export(module, settings):
    return module.CompactExport(
        tangents=settings.tangents,
        texture_coordinates=settings.texture_coordinates,
        vertex_colours=settings.vertex_colours,
        quantize=settings.quantize,
        position_bits=settings.position_bits,
        meshopt=settings.meshopt,
    )


class EACP_LiveLinkSettings(bpy.types.PropertyGroup):
    folder: StringProperty(
        name="Folder",
        description="Where the Viewer watches. Empty: the default live-link folder",
        subtype="DIR_PATH",
        default="",
    )
    export_on_save: BoolProperty(
        name="Export on Save",
        description="Export to the live-link folder whenever the file is saved",
        default=True,
    )
    selected_only: BoolProperty(
        name="Selected Only",
        description="Export only the selected objects",
        default=False,
    )
    tangents: BoolProperty(
        name="Tangents",
        description="Export tangents (the Viewer generates them for normal maps if not)",
        default=True,
    )
    texture_coordinates: BoolProperty(
        name="UVs", description="Export texture coordinates", default=True
    )
    vertex_colours: BoolProperty(
        name="Vertex Colours", description="Export vertex colours", default=True
    )
    quantize: BoolProperty(
        name="Quantize",
        description="Store vertex attributes as integers (KHR_mesh_quantization)",
        default=False,
    )
    position_bits: IntProperty(
        name="Position Bits",
        description="Bits per quantised position component",
        default=16,
        min=8,
        max=16,
    )
    meshopt: BoolProperty(
        name="Meshopt",
        description="Compress mesh data (EXT_meshopt_compression, Blender 5)",
        default=False,
    )
    status: StringProperty(name="Status", default="")


class EACP_AddonPreferences(bpy.types.AddonPreferences):
    bl_idname = __name__

    export_script: StringProperty(
        name="Export script",
        description="Tools/blender/export_gltf.py in the EACPBlenderSupport checkout",
        subtype="FILE_PATH",
        default="",
    )

    def draw(self, context):
        self.layout.prop(self, "export_script")


def run_export(scene, report) -> bool:
    started = time.perf_counter()

    try:
        target = live_export(scene)
    except Exception as error:  # noqa: BLE001: shown to the user as-is
        scene.eacp_live_link.status = f"Failed: {error}"
        report({"ERROR"}, f"eacp Live Link: {error}")
        return False

    elapsed = (time.perf_counter() - started) * 1000.0
    scene.eacp_live_link.status = f"{target.name} in {elapsed:.0f} ms"
    report({"INFO"}, f"eacp Live Link: exported {target} in {elapsed:.0f} ms")
    return True


def print_report(levels, message):
    print(message)


class EACP_OT_LiveLinkExport(bpy.types.Operator):
    bl_idname = "eacp.live_link_export"
    bl_label = "Export to eacp"
    bl_description = "Export the scene to the live-link folder now"

    def execute(self, context):
        return {"FINISHED"} if run_export(context.scene, self.report) else {"CANCELLED"}


class EACP_PT_LiveLink(bpy.types.Panel):
    bl_label = "eacp Live Link"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "eacp"

    def draw(self, context):
        settings = context.scene.eacp_live_link
        layout = self.layout
        layout.prop(settings, "folder")

        if not settings.folder:
            layout.label(text=str(default_folder()))

        layout.prop(settings, "export_on_save")
        layout.prop(settings, "selected_only")

        attributes = layout.column(heading="Export")
        attributes.prop(settings, "tangents")
        attributes.prop(settings, "texture_coordinates")
        attributes.prop(settings, "vertex_colours")
        attributes.prop(settings, "quantize")
        bits = attributes.row()
        bits.active = settings.quantize
        bits.prop(settings, "position_bits")
        attributes.prop(settings, "meshopt")

        layout.operator(EACP_OT_LiveLinkExport.bl_idname, icon="EXPORT")

        if settings.status:
            layout.label(text=settings.status)


@persistent
def export_after_save(_):
    scene = bpy.context.scene

    if scene is not None and scene.eacp_live_link.export_on_save:
        run_export(scene, print_report)


def classes():
    always = [EACP_LiveLinkSettings, EACP_OT_LiveLinkExport, EACP_PT_LiveLink]
    return [EACP_AddonPreferences, *always] if is_installed_addon() else always


def remove_handler():
    for handler in list(bpy.app.handlers.save_post):
        if getattr(handler, "__name__", "") == export_after_save.__name__:
            bpy.app.handlers.save_post.remove(handler)


def register():
    for cls in classes():
        bpy.utils.register_class(cls)

    bpy.types.Scene.eacp_live_link = PointerProperty(type=EACP_LiveLinkSettings)
    remove_handler()
    bpy.app.handlers.save_post.append(export_after_save)


def unregister():
    remove_handler()
    del bpy.types.Scene.eacp_live_link

    for cls in reversed(classes()):
        bpy.utils.unregister_class(cls)


if __name__ == "__main__":
    register()
