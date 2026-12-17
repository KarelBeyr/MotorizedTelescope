#!/usr/bin/env python3
"""Generate a prealigned Hugin .pto project for a motorized snake scan.

Default optical configuration: Canon EOS M50, Sky-Watcher 80/400 at prime focus.
Requires Hugin's pto_gen and pto_var; no third-party Python packages.

Example (Windows):
    python panorama.py "C:\\Panoramas\\Test01" 19 4
    python panorama.py "C:\\Panoramas\\Test01" 19 4 --crop-sides 1000
    python panorama.py "C:\\Panoramas\\Test01" 19 4 --overlap 0.6
    python panorama.py "C:\\Panoramas\\Test01" 19 4 --az-step 1.60 --el-step 1.07
"""

import argparse
from datetime import datetime
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

# Camera and telescope parameters (change here if your optical setup changes).
SENSOR_WIDTH_MM = 22.3     # Canon EOS M50 APS-C sensor
FOCAL_LENGTH_MM = 400.0   # Sky-Watcher 80/400 at prime focus
DEFAULT_OVERLAP = 0.50
IMAGE_SUFFIXES = {".jpg", ".jpeg"}


def positive_int(text):
    value = int(text)
    if value <= 0:
        raise argparse.ArgumentTypeError("must be a positive integer")
    return value


def fraction(text):
    value = float(text)
    if not 0 <= value < 1:
        raise argparse.ArgumentTypeError("must be at least 0 and less than 1")
    return value


def positive_float(text):
    value = float(text)
    if not math.isfinite(value) or value <= 0:
        raise argparse.ArgumentTypeError("must be positive and finite")
    return value


def parse_args(argv=None):
    parser = argparse.ArgumentParser(
        description="Generate a prealigned Hugin panorama project from a snake scan."
    )
    parser.add_argument("folder", type=Path, help="Folder containing JPG photos")
    parser.add_argument("horizontal", type=positive_int, help="Number of columns")
    parser.add_argument("vertical", type=positive_int, help="Number of rows")
    parser.add_argument(
        "--overlap", type=fraction, default=DEFAULT_OVERLAP,
        help="Estimated overlap in both directions, from 0 to <1 (default: 0.5)",
    )
    parser.add_argument(
        "--az-step", type=positive_float, metavar="DEGREES",
        help="Override horizontal center-to-center angular step",
    )
    parser.add_argument(
        "--el-step", type=positive_float, metavar="DEGREES",
        help="Override vertical center-to-center angular step",
    )
    parser.add_argument(
        "--crop-sides", type=int, default=0, metavar="PIXELS",
        help="Hugin-only crop: ignore this many pixels on left and right (default: 0)",
    )
    parser.add_argument(
        "--order", choices=["created", "modified"], default="created",
        help="Image time ordering (default: created)",
    )
    parser.add_argument(
        "--hugin-bin", type=Path,
        help="Hugin bin directory containing pto_gen(.exe) and pto_var(.exe)",
    )
    parser.add_argument(
        "--force", action="store_true", help="Overwrite existing panorama.pto",
    )
    return parser.parse_args(argv)


def timestamp(image, mode):
    stat = image.stat()
    if mode == "modified":
        return stat.st_mtime
    if hasattr(stat, "st_birthtime"):
        return stat.st_birthtime
    if os.name == "nt":
        return stat.st_ctime
    # Linux commonly lacks a portable creation/birth timestamp in Python.
    return stat.st_mtime


def locate_hugin_tool(name, hugin_bin):
    executable_name = name + (".exe" if os.name == "nt" else "")
    candidates = []
    if hugin_bin is not None:
        candidates.append(hugin_bin / executable_name)
    else:
        found = shutil.which(executable_name) or shutil.which(name)
        if found:
            candidates.append(Path(found))
        if os.name == "nt":
            for envvar in ("ProgramFiles", "ProgramFiles(x86)"):
                base = os.environ.get(envvar)
                if base:
                    candidates.append(Path(base) / "Hugin" / "bin" / executable_name)
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate.resolve())
    raise RuntimeError(
        f"Cannot find {executable_name}. Install Hugin or specify "
        '--hugin-bin "C:\\Program Files\\Hugin\\bin"'
    )


def run_tool(arguments, folder):
    print("Running:", Path(arguments[0]).name)
    result = subprocess.run(
        arguments, cwd=str(folder), text=True, errors="replace",
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False,
    )
    if result.returncode:
        raise RuntimeError(
            f"{Path(arguments[0]).name} failed (exit {result.returncode}):\n{result.stdout}"
        )


def make_temp_pto(folder):
    """Reserve a unique name in the image folder, for correct relative image paths."""
    fd, name = tempfile.mkstemp(prefix=".panorama_", suffix=".pto", dir=folder)
    os.close(fd)
    path = Path(name)
    path.unlink()  # Hugin should create its output itself.
    return path


def dimensions_from_pto(pto_file):
    dims = []
    contents = pto_file.read_text(encoding="utf-8-sig", errors="replace")
    for line in contents.splitlines():
        if not line.startswith("i "):
            continue
        w = re.search(r"(?:^|\s)w(\d+)(?=\s|$)", line)
        h = re.search(r"(?:^|\s)h(\d+)(?=\s|$)", line)
        if not w or not h:
            raise RuntimeError("Unable to parse image width/height from Hugin project")
        dims.append((int(w.group(1)), int(h.group(1))))
    return dims


def calculate_positions(cols, rows, az_step, el_step):
    """List (row, col, yaw, pitch, roll), in chronological snake order."""
    positions = []
    for index in range(cols * rows):
        row, offset = divmod(index, cols)
        col = offset if row % 2 == 0 else cols - 1 - offset
        yaw = (col - (cols - 1) / 2) * az_step
        pitch = ((rows - 1) / 2 - row) * el_step
        positions.append((row, col, yaw, pitch, 0.0))
    return positions


def main(argv=None):
    args = parse_args(argv)
    folder = args.folder.expanduser().resolve()
    if not folder.is_dir():
        raise RuntimeError(f"Not a directory: {folder}")
    if args.crop_sides < 0:
        raise RuntimeError("--crop-sides cannot be negative")

    photos = [p for p in folder.iterdir() if p.is_file() and p.suffix.lower() in IMAGE_SUFFIXES]
    expected = args.horizontal * args.vertical
    if len(photos) != expected:
        raise RuntimeError(
            f"Found {len(photos)} JPG images, but {args.horizontal} x "
            f"{args.vertical} = {expected} were expected.\n"
            "Make sure this folder contains only photos from this scan."
        )

    if args.order == "created" and os.name != "nt" and not hasattr(photos[0].stat(), "st_birthtime"):
        print("WARNING: This OS does not expose creation time; using modification time instead.")

    photos.sort(key=lambda p: (timestamp(p, args.order), p.name.casefold()))
    times = [timestamp(p, args.order) for p in photos]
    if any(times[i] == times[i - 1] for i in range(1, len(times))):
        print("WARNING: Some file timestamps are identical; those images are sorted by filename.")
        print("         Review the ordering below carefully.")

    output = folder / "panorama.pto"
    if output.exists() and not args.force:
        raise RuntimeError(f"Output already exists: {output} (add --force to overwrite)")

    print(f"\nOrdered {len(photos)} photos by {args.order} timestamp:")
    for i, image in enumerate(photos):
        row = i // args.horizontal
        col = (i % args.horizontal) if row % 2 == 0 else (args.horizontal - 1 - i % args.horizontal)
        date = datetime.fromtimestamp(times[i]).isoformat(sep=" ", timespec="milliseconds")
        print(f"  {i+1:3d}. [{row+1:02d},{col+1:02d}] {date}  {image.name}")

    pto_gen = locate_hugin_tool("pto_gen", args.hugin_bin)
    pto_var = locate_hugin_tool("pto_var", args.hugin_bin)
    hfov = math.degrees(2 * math.atan(SENSOR_WIDTH_MM / (2 * FOCAL_LENGTH_MM)))
    temporary_files = []
    try:
        initial_pto = make_temp_pto(folder)
        temporary_files.append(initial_pto)
        # The filename arguments must remain in the timestamp-sorted order.
        # Hugin's --sort option must NOT be used.
        run_tool(
            [pto_gen, "--output", str(initial_pto), "--projection", "0",
             "--fov", f"{hfov:.9f}", *[p.name for p in photos]],
            folder,
        )
        image_dims = dimensions_from_pto(initial_pto)
        if len(image_dims) != expected:
            raise RuntimeError(f"pto_gen produced {len(image_dims)} images; expected {expected}")
        if len(set(image_dims)) != 1:
            raise RuntimeError(f"Images have different dimensions: {sorted(set(image_dims))}")
        width, height = image_dims[0]
        if width <= 0 or height <= 0:
            raise RuntimeError("Image dimensions must be positive")
        if width < height:
            raise RuntimeError("This version assumes landscape photos (width >= height)")
        if args.crop_sides * 2 >= width:
            raise RuntimeError(f"Crop of {args.crop_sides} px per side leaves no image width")

        vfov = math.degrees(2 * math.atan(math.tan(math.radians(hfov / 2)) * height / width))
        az_step = args.az_step if args.az_step is not None else hfov * (1 - args.overlap)
        el_step = args.el_step if args.el_step is not None else vfov * (1 - args.overlap)
        positions = calculate_positions(args.horizontal, args.vertical, az_step, el_step)

        print(f"\nImage dimensions: {width} x {height}")
        print(f"Lens HFOV: {hfov:.5f} deg; VFOV: {vfov:.5f} deg")
        print(f"Angular scan steps: AZ {az_step:.5f} deg, EL {el_step:.5f} deg")
        print(f"Input image crop: {args.crop_sides} px per side" if args.crop_sides else "No image crop")

        with tempfile.NamedTemporaryFile(
            "w", dir=folder, prefix=".panorama_positions_", suffix=".txt",
            encoding="ascii", delete=False,
        ) as handle:
            assignments_path = Path(handle.name)
            temporary_files.append(assignments_path)
            for i, (_row, _col, yaw, pitch, roll) in enumerate(positions):
                handle.write(f"y{i}={yaw:.9f},p{i}={pitch:.9f},r{i}={roll:.9f}\n")

        positioned_pto = make_temp_pto(folder)
        temporary_files.append(positioned_pto)
        run_tool(
            [pto_var, "--set-from-file", str(assignments_path),
             "--output", str(positioned_pto), str(initial_pto)],
            folder,
        )

        # Mark positions (except the auto-chosen anchor) for later geometric optimisation.
        optimized_pto = make_temp_pto(folder)
        temporary_files.append(optimized_pto)
        run_tool(
            [pto_var, "--opt=y,p,r", "--output", str(optimized_pto), str(positioned_pto)],
            folder,
        )
        current_pto = optimized_pto
        if args.crop_sides:
            cropped_pto = make_temp_pto(folder)
            temporary_files.append(cropped_pto)
            crop = f"{args.crop_sides},{width - args.crop_sides},0,{height}"
            run_tool(
                [pto_var, f"--crop={crop}", "--output", str(cropped_pto), str(current_pto)],
                folder,
            )
            current_pto = cropped_pto

        # Replace atomically only after every stage has succeeded.
        if output.exists() and not args.force:
            raise RuntimeError(f"Output appeared while running: {output}; refusing to overwrite")
        os.replace(current_pto, output)
        print(f"\nSUCCESS: {output}")
        print("Open it in Hugin, inspect the initial Layout, then run prealigned control-point matching.")
    finally:
        for path in temporary_files:
            try:
                path.unlink(missing_ok=True)
            except OSError:
                pass


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        sys.exit(1)
