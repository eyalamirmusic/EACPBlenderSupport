import argparse
import sys
from pathlib import Path

import bpy


def parse_args(argv: list[str]) -> argparse.Namespace:
    if "--" not in argv:
        raise SystemExit(
            "Usage: blender -b in.blend --python Tools/blender/export_gltf.py -- "
            "out.glb [--selected-only]"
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
    return parser.parse_args(script_args)


def export_glb(output_path: Path, selected_only: bool) -> None:
    resolved = output_path.resolve()
    resolved.parent.mkdir(parents=True, exist_ok=True)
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
        use_selection=selected_only,
    )


def main() -> None:
    args = parse_args(sys.argv)
    export_glb(args.output, args.selected_only)


if __name__ == "__main__":
    main()
