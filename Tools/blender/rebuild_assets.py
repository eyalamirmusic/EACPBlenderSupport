#!/usr/bin/env python3
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

MACOS_BLENDER_PATH = Path("/Applications/Blender.app/Contents/MacOS/Blender")


def find_blender(explicit: str | None) -> Path:
    if explicit:
        candidate = Path(explicit)
        if candidate.is_file():
            return candidate
        raise FileNotFoundError(f"Blender executable not found at: {explicit}")

    which = shutil.which("blender")
    if which:
        return Path(which)

    if MACOS_BLENDER_PATH.is_file():
        return MACOS_BLENDER_PATH

    raise FileNotFoundError(
        "Could not locate Blender. Pass --blender <path>, add blender to PATH, "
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
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    export_script = Path(__file__).resolve().with_name("export_gltf.py")
    blend_files = sorted(args.src_dir.glob("*.blend")) if args.src_dir.is_dir() else []

    if not blend_files:
        print(f"No .blend files found in {args.src_dir}")
        return 0

    try:
        blender_bin = find_blender(args.blender)
    except FileNotFoundError as exc:
        print(str(exc), file=sys.stderr)
        return 1

    args.out_dir.mkdir(parents=True, exist_ok=True)

    for blend_path in blend_files:
        out_path = args.out_dir / f"{blend_path.stem}.glb"
        cmd = [
            str(blender_bin),
            "-b",
            str(blend_path),
            "--python",
            str(export_script),
            "--",
            str(out_path),
        ]
        print(f"Exporting {blend_path.name} -> {out_path}")
        subprocess.run(cmd, check=True)

    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
