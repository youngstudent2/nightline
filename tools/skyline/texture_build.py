"""Shared command-line options and DirectXTex conversion for the Nightline texture tools."""

import argparse
from pathlib import Path
import shutil
import subprocess

from PIL import ImageFont

ROOT = Path(__file__).resolve().parents[2]


def options(name: str, *, fonts: bool = False) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=f"Generate Nightline {name} textures")
    parser.add_argument("--out", type=Path, help="Output directory (default: assets/city/textures)")
    parser.add_argument("--preview", action="store_true",
                        help=f"Write uncompressed previews only (default: build/{name})")
    parser.add_argument("--texconv", type=Path, help="Path to DirectXTex texconv.exe")
    if fonts:
        parser.add_argument("--font-dir", type=Path, help="Look here before searching installed fonts")
    args = parser.parse_args()
    if args.out is None:
        args.out = ROOT / (f"build/{name}" if args.preview else "assets/city/textures")
    if not args.preview:
        if args.texconv is None:
            bundled = ROOT / "third_party/directxtex/texconv.exe"
            args.texconv = bundled if bundled.is_file() else shutil.which("texconv")
        if not args.texconv or not Path(args.texconv).is_file():
            parser.error("DirectXTex texconv not found. Supply --texconv PATH or use --preview.")
        args.texconv = Path(args.texconv).resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    return args


def load_font(name: str, px: int, directory: Path | None):
    if directory is not None and (directory / name).is_file():
        return ImageFont.truetype(directory / name, px)
    try:
        return ImageFont.truetype(name, px)
    except OSError as exc:
        raise SystemExit(f"Cannot load {name}. Install it or pass --font-dir DIR.") from exc


def compress(args: argparse.Namespace, images: list[Path], fmt: str = "BC7_UNORM_SRGB") -> None:
    cmd = [args.texconv, "-nologo", "-f", fmt, "-m", "0", "-y", "-o", args.out.resolve()]
    if fmt.endswith("_SRGB"):
        cmd.append("-srgb")
    subprocess.run([*cmd, *images], check=True)
    for image in images:
        result = args.out / image.with_suffix(".dds").name
        if not result.is_file() or result.stat().st_size == 0:
            raise RuntimeError(f"Missing or empty texture: {result}")
