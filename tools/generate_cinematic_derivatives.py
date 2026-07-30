#!/usr/bin/env python3
"""Generate runtime cinematic derivatives from the source masters.

Every runtime cinematic plate is produced directly from its immutable
high-resolution master with a single Lanczos downsample to the runtime
logical canvas. No intermediate runtime derivative is ever resampled, so
the plates stay native at the size the renderer draws them.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import sys

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
MANIFEST = Path("assets/graphics/manifest.json")
INDEX = Path("assets/graphics/cinematics/index.json")
RUNTIME_PREFIX = "assets/graphics/bitmaps/cinematics/"
CANVAS_WIDTH = 480
CANVAS_HEIGHT = 270
MASTER_WIDTH = 1672
MASTER_HEIGHT = 941
ASPECT_TOLERANCE = 0.002
RESAMPLE = Image.LANCZOS
ALGORITHM = "master-lanczos-direct-v1"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def cinematic_records(manifest: object) -> list[dict]:
    bitmaps = manifest.get("bitmaps") if isinstance(manifest, dict) else None
    if not isinstance(bitmaps, list):
        raise ValueError("graphics manifest has no bitmap catalog")
    records = [
        record
        for record in bitmaps
        if isinstance(record, dict)
        and isinstance(record.get("png"), str)
        and record["png"].startswith(RUNTIME_PREFIX)
    ]
    if not records:
        raise ValueError("graphics manifest lists no cinematic bitmaps")
    return records


def check_aspect() -> None:
    master = MASTER_WIDTH / MASTER_HEIGHT
    canvas = CANVAS_WIDTH / CANVAS_HEIGHT
    drift = abs(master - canvas) / canvas
    if drift > ASPECT_TOLERANCE:
        raise ValueError(
            f"master aspect {master:.5f} drifts {drift * 100.0:.3f}% "
            f"from the runtime canvas {canvas:.5f}"
        )


def encode_png(image: Image.Image) -> bytes:
    buffer = io.BytesIO()
    image.save(buffer, format="PNG", optimize=True)
    return buffer.getvalue()


def encode_ppm(image: Image.Image) -> bytes:
    header = f"P6\n{image.width} {image.height}\n255\n"
    return header.encode("ascii") + image.tobytes()


def derive(record: dict) -> tuple[bytes, bytes]:
    source = record.get("source")
    if not isinstance(source, str):
        raise ValueError(f"cinematic {record.get('id')} has no source master")
    path = ROOT / source
    expected = record.get("sha256_source")
    if isinstance(expected, str) and sha256_file(path) != expected:
        raise ValueError(f"source master {source} does not match its hash")
    with Image.open(path) as opened:
        master = opened.convert("RGB")
    if master.width != MASTER_WIDTH or master.height != MASTER_HEIGHT:
        raise ValueError(
            f"source master {source} is {master.width}x{master.height}, "
            f"expected {MASTER_WIDTH}x{MASTER_HEIGHT}"
        )
    runtime = master.resize((CANVAS_WIDTH, CANVAS_HEIGHT), RESAMPLE)
    return encode_png(runtime), encode_ppm(runtime)


def rewrite_manifest(text: str, derived: dict[str, tuple[str, str]]) -> str:
    lines = text.splitlines(keepends=True)
    for index, line in enumerate(lines):
        match = re.search(r'"id": "([^"]+)"', line)
        if not match or match.group(1) not in derived:
            continue
        png_hash, ppm_hash = derived[match.group(1)]
        updated = re.sub(r'"width": \d+', f'"width": {CANVAS_WIDTH}', line)
        updated = re.sub(
            r'"height": \d+', f'"height": {CANVAS_HEIGHT}', updated)
        updated = re.sub(
            r'"sha256_png": "[0-9a-f]{64}"',
            f'"sha256_png": "{png_hash}"', updated)
        updated = re.sub(
            r'"sha256_ppm": "[0-9a-f]{64}"',
            f'"sha256_ppm": "{ppm_hash}"', updated)
        lines[index] = updated
    return "".join(lines)


def rewrite_index(index: object, derived: dict[str, tuple[str, str]]) -> str:
    canvas = index.get("canvas") if isinstance(index, dict) else None
    scenes = index.get("scenes") if isinstance(index, dict) else None
    if not isinstance(canvas, dict) or not isinstance(scenes, list):
        raise ValueError("cinematic index is missing its canvas or scenes")
    canvas["width"] = CANVAS_WIDTH
    canvas["height"] = CANVAS_HEIGHT
    for scene in scenes:
        image = scene.get("image") if isinstance(scene, dict) else None
        if not isinstance(image, str):
            raise ValueError("cinematic scene is missing its image path")
        key = "assets/graphics/" + image
        if key not in derived:
            raise ValueError(f"cinematic scene image {image} is unknown")
        scene["width"] = CANVAS_WIDTH
        scene["height"] = CANVAS_HEIGHT
        scene["sha256"] = derived[key][0]
    return json.dumps(index, indent=2) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--check", action="store_true",
        help="verify the committed derivatives without writing files")
    args = parser.parse_args()
    try:
        check_aspect()
        manifest_path = ROOT / MANIFEST
        index_path = ROOT / INDEX
        manifest_text = manifest_path.read_text(encoding="utf-8")
        index_text = index_path.read_text(encoding="utf-8")
        manifest = json.loads(manifest_text)
        index = json.loads(index_text)
        records = cinematic_records(manifest)
        by_id: dict[str, tuple[str, str]] = {}
        by_png: dict[str, tuple[str, str]] = {}
        payloads: list[tuple[Path, bytes]] = []
        drift = 0
        for record in records:
            png_bytes, ppm_bytes = derive(record)
            png_hash = sha256_bytes(png_bytes)
            ppm_hash = sha256_bytes(ppm_bytes)
            by_id[record["id"]] = (png_hash, ppm_hash)
            by_png[record["png"]] = (png_hash, ppm_hash)
            payloads.append((ROOT / record["png"], png_bytes))
            payloads.append((ROOT / record["ppm"], ppm_bytes))
            if (
                record.get("width") != CANVAS_WIDTH
                or record.get("height") != CANVAS_HEIGHT
                or record.get("sha256_png") != png_hash
                or record.get("sha256_ppm") != ppm_hash
            ):
                drift += 1
        expected_manifest = rewrite_manifest(manifest_text, by_id)
        expected_index = rewrite_index(index, by_png)
        if args.check:
            if manifest_text != expected_manifest:
                drift += 1
            if index_text != expected_index:
                drift += 1
            for path, data in payloads:
                if not path.exists() or path.read_bytes() != data:
                    drift += 1
            if drift:
                print(
                    f"FAIL cinematic-derivatives drift={drift}",
                    file=sys.stderr)
                return 1
            print(
                f"PASS cinematic-derivatives plates={len(records)} "
                f"canvas={CANVAS_WIDTH}x{CANVAS_HEIGHT} "
                f"algorithm={ALGORITHM}")
            return 0
        for path, data in payloads:
            path.write_bytes(data)
        manifest_path.write_text(expected_manifest, encoding="utf-8")
        index_path.write_text(expected_index, encoding="utf-8")
    except (KeyError, OSError, TypeError, ValueError) as error:
        print(f"cinematic derivative error: {error}", file=sys.stderr)
        return 1
    print(
        f"WROTE cinematic-derivatives plates={len(records)} "
        f"canvas={CANVAS_WIDTH}x{CANVAS_HEIGHT} algorithm={ALGORITHM}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
