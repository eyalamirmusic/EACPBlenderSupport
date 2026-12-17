#!/usr/bin/env python3
"""Rebuild Assets/*.glb from Assets/src/*.blend with Blender.

First runs each source builder (a script that makes Assets/src/<Name>.blend)
whose .blend is missing, or all of them with --regenerate, then exports every
Assets/src/*.blend to Assets/<Name>.glb through export_gltf.py, and the
COMPACT_VARIANTS (quantised, meshopt compressed, attributes left out) beside
them.
"""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

MACOS_BLENDER_PATH = Path("/Applications/Blender.app/Contents/MacOS/Blender")
BLENDER_VARIABLE = "BLENDER_SUPPORT_BLENDER"

# Assets/src/<name>.blend is made by Tools/blender/<script>.
SOURCE_BUILDERS = {
    "TwoBoneRig": "make_two_bone_rig.py",
    "LitRoom": "make_lit_room.py",
    "LevelsOfDetail": "make_levels_of_detail.py",
    "GameMarkers": "make_game_markers.py",
    "ShadingSampler": "make_shading_sampler.py",
}

# Assets/<variant>.glb: Assets/src/<source>.blend exported with these
# export_gltf.py options, for the loader's round-trip tests against the full
# export.
COMPACT_VARIANTS = {
    "ShadingSampler-Quantized": ("ShadingSampler", ["--quantize"]),
    "ShadingSampler-Compact": ("ShadingSampler", ["--quantize", "--meshopt"]),
    "ShadingSampler-Bare": (
        "ShadingSampler",
        ["--no-tangents", "--no-uvs", "--no-vertex-colours", "--quantize", "--meshopt"],
    ),
    "ShadingSampler-Meshopt": ("ShadingSampler", ["--meshopt"]),
    "TwoBoneRig-Compact": ("TwoBoneRig", ["--quantize", "--meshopt"]),
    "LitRoom-Compact": ("LitRoom", ["--quantize", "--meshopt"]),
    "LevelsOfDetail-Compact": ("LevelsOfDetail", ["--quantize", "--meshopt"]),
    "GameMarkers-Compact": ("GameMarkers", ["--quantize", "--meshopt"]),
}


def executable_in(path: Path) -> Path:
    if path.suffix == ".app":
        return path / "Contents" / "MacOS" / "Blender"
    return path


def find_blender(explicit: str | None) -> Path:
    named = explicit or os.environ.get(BLENDER_VARIABLE)

    if named:
        candidate = executable_in(Path(named))
        if candidate.is_file():
            return candidate
        raise FileNotFoundError(f"Blender executable not found at: {named}")

    which = shutil.which("blender")
    if which:
        return Path(which)

    if MACOS_BLENDER_PATH.is_file():
        return MACOS_BLENDER_PATH

    raise FileNotFoundError(
        f"Could not locate Blender. Pass --blender <path>, set {BLENDER_VARIABLE}, "
        "add blender to PATH, "
        f"or install it at {MACOS_BLENDER_PATH}."
    )


def parse_args(argv: list[str]) -> argparse.Namespace:
    repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(
        description="Rebuild Assets/*.glb from Assets/src/*.blend using Blender."
    )
    parser.add_argument(
        "--blender",
        default=None,
        help="Path to the Blender executable.",
    )
    parser.add_argument(
        "--src-dir",
        type=Path,
        default=repo_root / "Assets" / "src",
        help="Directory containing source .blend files.",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=repo_root / "Assets",
        help="Directory for exported .glb files.",
    )
    parser.add_argument(
        "--regenerate",
        action="store_true",
        help="Run every source builder again, even where its .blend exists.",
    )
    return parser.parse_args(argv)


def build_sources(blender_bin: Path, src_dir: Path, regenerate: bool) -> None:
    tools = Path(__file__).resolve().parent

    for name, script in SOURCE_BUILDERS.items():
        blend_path = src_dir / f"{name}.blend"

        if blend_path.is_file() and not regenerate:
            continue

        print(f"Building {blend_path} with {script}")
        subprocess.run(
            [
                str(blender_bin),
                "-b",
                "--factory-startup",
                "--python-exit-code",
                "1",
                "--python",
                str(tools / script),
                "--",
                str(blend_path),
            ],
            check=True,
        )


def export_blend(
    blender_bin: Path, blend_path: Path, out_path: Path, options: list[str] = ()
) -> None:
    export_script = Path(__file__).resolve().with_name("export_gltf.py")
    print(f"Exporting {blend_path.name} -> {out_path}")
    subprocess.run(
        [
            str(blender_bin),
            "-b",
            "--factory-startup",
            str(blend_path),
            "--python-exit-code",
            "1",
            "--python",
            str(export_script),
            "--",
            str(out_path),
            *options,
        ],
        check=True,
    )


def export_compact_variants(blender_bin: Path, src_dir: Path, out_dir: Path) -> None:
    for variant, (source, options) in COMPACT_VARIANTS.items():
        blend_path = src_dir / f"{source}.blend"

        if blend_path.is_file():
            export_blend(blender_bin, blend_path, out_dir / f"{variant}.glb", options)


def main(argv: list[str]) -> int:
    args = parse_args(argv)

    try:
        blender_bin = find_blender(args.blender)
    except FileNotFoundError as exc:
        print(str(exc), file=sys.stderr)
        return 1

    args.src_dir.mkdir(parents=True, exist_ok=True)
    build_sources(blender_bin, args.src_dir, args.regenerate)

    blend_files = sorted(args.src_dir.glob("*.blend"))

    if not blend_files:
        print(f"No .blend files found in {args.src_dir}")
        return 0

    args.out_dir.mkdir(parents=True, exist_ok=True)

    for blend_path in blend_files:
        export_blend(blender_bin, blend_path, args.out_dir / f"{blend_path.stem}.glb")

    export_compact_variants(blender_bin, args.src_dir, args.out_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
