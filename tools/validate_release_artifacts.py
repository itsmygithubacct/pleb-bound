#!/usr/bin/env python3
"""Validate source media, provenance, licenses, and the release archive."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tarfile
from typing import Iterable

TOOLS = Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

from validate_runtime_audio import validate_runtime_audio


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CONTRACT = ROOT / "packaging" / "release-artifacts.json"
DEFAULT_ARCHIVE = ROOT / "build" / "dist" / "pleb-bound-0.3.0.tar.gz"
HASH_PATTERN = re.compile(r"^[0-9a-f]{64}$")
GIT_HASH_PATTERN = re.compile(r"^(?:[0-9a-f]{40}|[0-9a-f]{64})$")
SAVE_FIXTURE_PATTERN = re.compile(
    r"^tests/fixtures/save-v(?:[1-9]|1[0-9]|2[01])\.hex$"
)
MEDIA_SUFFIXES = {".png", ".ppm", ".wav"}
TEXT_SUFFIXES = {".c", ".h", ".json", ".md", ".py", ".sh", ".yml"}
SOURCE_SPECIAL_FILES = {
    ".gitattributes",
    ".gitignore",
    ".gitmodules",
    "LICENSE",
    "Makefile",
    "assets/graphics/source/vehicles-prompts.txt",
}
EXPECTED_SDK_LINKS = {
    "third_party/kilix-assets": "kilix-game-sdk/kilix-assets",
    "third_party/kilix-game-kit": "kilix-game-sdk/kilix-game-kit",
    "third_party/kilix-game-tools": "kilix-game-sdk/kilix-game-tools",
    "third_party/kilix-story": "kilix-game-sdk/kilix-story",
    "third_party/kilix-top-down-engine":
        "kilix-game-sdk/kilix-top-down-engine",
    "third_party/kilix-ui": "kilix-game-sdk/kilix-ui",
    "third_party/kilix-world": "kilix-game-sdk/kilix-world",
}
CONTRACT_KEYS = {
    "schema_version",
    "contract",
    "archive",
    "media",
    "fixed_files",
    "licenses",
    "submodules",
}
ARCHIVE_KEYS = {
    "executable",
    "executable_format",
    "fixed_mtime",
    "regular_files",
    "directories",
}
MEDIA_KEYS = {
    "audio_manifest",
    "audio_provenance",
    "runtime_music_manifest",
    "runtime_ambience_neighborhood",
    "runtime_ambience_mercantile",
    "runtime_ambience_civic",
    "runtime_ambience_uncanny",
    "runtime_ambience_maple",
    "graphics_manifest",
    "cinematic_index",
}
# README screenshots: tracked source media that never ship in the archive.
DOCUMENTATION_MEDIA = frozenset({
    "docs/screenshots/battle.png",
    "docs/screenshots/interior.png",
    "docs/screenshots/maple-loop.png",
    "docs/screenshots/settings.png",
    "docs/screenshots/title.png",
})
AUDIO_MANIFEST_KEYS = {
    "schema_version",
    "generator",
    "command",
    "format",
    "audio",
    "seed_scheme",
    "source_audio",
    "source_licensing",
    "source_provenance",
    "synthesis",
    "pack",
    "provenance",
    "artifacts",
    "loudness",
}
AUDIO_ARTIFACT_KEYS = {
    "file",
    "cue",
    "group",
    "seed",
    "variation",
    "options",
    "sources",
    "procedural_sources",
    "duration_seconds",
    "peak_dbfs",
    "rms_dbfs",
    "sha256",
    "loop",
}


def fail(message: str) -> None:
    raise ValueError(message)


def load_json(path: Path) -> object:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"{path}: {exc}")


def exact_object(value: object, keys: set[str], context: str) -> dict:
    if not isinstance(value, dict) or set(value) != keys:
        fail(f"{context} keys do not match the release schema")
    return value


def positive_int(value: object, context: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < 1:
        fail(f"{context} must be a positive integer")
    return value


def hash_text(value: object, context: str) -> str:
    if not isinstance(value, str) or not HASH_PATTERN.fullmatch(value):
        fail(f"{context} must be a lowercase SHA-256 value")
    return value


def safe_path(value: object, context: str) -> str:
    if not isinstance(value, str) or not value or "\\" in value:
        fail(f"{context} must be a nonempty portable relative path")
    path = PurePosixPath(value)
    if path.is_absolute() or ".." in path.parts or "." in path.parts:
        fail(f"{context} is not a safe relative path")
    if str(path) != value:
        fail(f"{context} is not normalized")
    return value


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    except OSError as exc:
        fail(f"{path}: {exc}")
    return digest.hexdigest()


def checked_file(
    root: Path, relative: object, expected_hash: object, context: str
) -> str:
    path_text = safe_path(relative, f"{context} path")
    digest = hash_text(expected_hash, f"{context} hash")
    path = root / path_text
    if not path.is_file():
        fail(f"{context} file is missing: {path_text}")
    actual = sha256_file(path)
    if actual != digest:
        fail(f"{context} hash drifted: {path_text}")
    return path_text


def validate_contract(document: object, root: Path) -> dict:
    contract = exact_object(document, CONTRACT_KEYS, "release contract")
    if contract["schema_version"] != 1:
        fail("release contract schema_version must be 1")
    if contract["contract"] != "pleb-bound-release-artifacts-v1":
        fail("release contract id is invalid")
    archive = exact_object(contract["archive"], ARCHIVE_KEYS, "archive")
    executable = safe_path(archive["executable"], "archive executable")
    if executable != "usr/bin/pleb-bound":
        fail("archive executable path is invalid")
    if archive["executable_format"] != "elf":
        fail("archive executable format is invalid")
    positive_int(archive["fixed_mtime"], "archive fixed_mtime")
    if positive_int(archive["regular_files"], "archive regular_files") != 167:
        fail("archive regular-file count must remain 167")
    if positive_int(archive["directories"], "archive directories") != 39:
        fail("archive directory count must remain 39")
    media = exact_object(contract["media"], MEDIA_KEYS, "media")
    for key, value in media.items():
        path_text = safe_path(value, f"media {key}")
        if not (root / path_text).is_file():
            fail(f"media contract path is missing: {path_text}")

    fixed_files = contract["fixed_files"]
    if not isinstance(fixed_files, list) or len(fixed_files) != 21:
        fail("release contract must contain twenty-one fixed-file mappings")
    fixed_sources: set[str] = set()
    fixed_installed: set[str] = set()
    for index, record in enumerate(fixed_files):
        mapping = exact_object(
            record, {"source", "installed"}, f"fixed file {index}"
        )
        source = safe_path(mapping["source"], f"fixed file {index} source")
        installed = safe_path(
            mapping["installed"], f"fixed file {index} installed"
        )
        if source in fixed_sources or installed in fixed_installed:
            fail("fixed-file mappings must be unique")
        if not (root / source).is_file():
            fail(f"fixed source file is missing: {source}")
        fixed_sources.add(source)
        fixed_installed.add(installed)

    licenses = contract["licenses"]
    if not isinstance(licenses, list) or len(licenses) != 14:
        fail("release contract must contain fourteen license mappings")
    components: set[str] = set()
    license_sources: set[str] = set()
    license_installed: set[str] = set()
    for index, record in enumerate(licenses):
        mapping = exact_object(
            record,
            {"component", "source", "installed", "sha256"},
            f"license {index}",
        )
        component = mapping["component"]
        if not isinstance(component, str) or not component:
            fail(f"license {index} has an invalid component id")
        source = checked_file(
            root,
            mapping["source"],
            mapping["sha256"],
            f"license {index}",
        )
        installed = safe_path(
            mapping["installed"], f"license {index} installed"
        )
        if (
            component in components
            or source in license_sources
            or installed in license_installed
        ):
            fail("license mappings must be unique")
        source_path = root / source
        if (
            source_path.stat().st_size < 256
            or source_path.read_text(encoding="utf-8").splitlines()[0]
            != "MIT License"
        ):
            fail(f"license source is missing or empty: {source}")
        components.add(component)
        license_sources.add(source)
        license_installed.add(installed)

    submodules = contract["submodules"]
    if (
        not isinstance(submodules, list)
        or len(submodules) != 2
        or len(set(submodules)) != len(submodules)
    ):
        fail("release contract must contain two unique submodules")
    for index, path in enumerate(submodules):
        safe_path(path, f"submodule {index}")
    return contract


def validate_audio(
    root: Path, manifest: object, provenance: object
) -> tuple[set[str], dict[str, str], dict[str, int]]:
    if (
        not isinstance(manifest, dict)
        or set(manifest) != AUDIO_MANIFEST_KEYS
        or manifest.get("schema_version") != 1
    ):
        fail("audio manifest header is invalid")
    if (
        manifest.get("generator") != "pleb_bound_sfx"
        or manifest.get("command") != "render"
        or manifest.get("pack") != "core"
        or manifest.get("seed_scheme") != "sha256-cue-v1"
        or manifest.get("source_audio") != "none"
        or manifest.get("source_provenance")
        != "assets/audio/source-provenance.json"
    ):
        fail("audio generation recipe is invalid")
    if manifest.get("audio") != {
        "sample_rate": 44100,
        "channels": 1,
        "sample_width": 2,
        "encoding": "signed PCM WAV",
    } or manifest.get("format") != "mono 44100 Hz signed 16-bit PCM WAV":
        fail("audio output format is invalid")
    artifacts = manifest.get("artifacts")
    if not isinstance(artifacts, list) or len(artifacts) != 65:
        fail("audio manifest must declare exactly 65 artifacts")
    if manifest.get("source_licensing") != "CC0 1.0":
        fail("audio manifest source license is invalid")
    manifest_provenance = manifest.get("provenance")
    if (
        not isinstance(manifest_provenance, dict)
        or manifest_provenance.get("source_licensing") != "CC0 1.0"
        or not isinstance(manifest_provenance.get("synthesis"), str)
        or not manifest_provenance["synthesis"]
        or not isinstance(manifest.get("command"), str)
        or not manifest["command"]
        or not isinstance(manifest.get("seed_scheme"), str)
        or not manifest["seed_scheme"]
        or manifest_provenance.get("source_audio")
        != manifest.get("source_audio")
        or manifest_provenance.get("source_provenance")
        != manifest.get("source_provenance")
        or manifest_provenance.get("synthesis") != manifest.get("synthesis")
    ):
        fail("audio synthesis or source policy is incomplete")

    if not isinstance(provenance, dict) or provenance.get("schema_version") != 1:
        fail("audio provenance header is invalid")
    if provenance.get("missing") != [] or provenance.get("invalid") != []:
        fail("audio provenance contains unresolved sources")
    inventory = provenance.get("inventory")
    collections = provenance.get("collections")
    # The core bank is fully synthesized (tools/render_sfx.py): the ledger
    # declares no recorded sources and no artifact may cite one.
    if (
        not isinstance(inventory, list)
        or inventory
        or not isinstance(collections, list)
        or collections
    ):
        fail("audio provenance inventory is incomplete")
    inventory_set = {
        safe_path(path, "audio provenance inventory") for path in inventory
    }
    collection_files: list[str] = []
    for index, collection in enumerate(collections):
        if not isinstance(collection, dict):
            fail(f"audio provenance collection {index} is invalid")
        if collection.get("license") != "CC0 1.0":
            fail(f"audio provenance collection {index} has an invalid license")
        for key in ("author", "name", "owner_provenance", "source_page"):
            if not isinstance(collection.get(key), str) or not collection[key]:
                fail(f"audio provenance collection {index} lacks {key}")
        owner = safe_path(
            collection["owner_provenance"],
            f"audio provenance collection {index} owner",
        )
        source_page = collection["source_page"]
        owner_pointer = f"See {owner} for both source pages"
        if not (
            source_page.startswith("https://")
            or source_page == owner_pointer
        ):
            fail(f"audio provenance collection {index} source page is invalid")
        logical_files = collection.get("logical_files")
        if not isinstance(logical_files, list) or not logical_files:
            fail(f"audio provenance collection {index} has no logical files")
        collection_files.extend(
            safe_path(path, f"audio collection {index} file")
            for path in logical_files
        )
    if sorted(collection_files) != sorted(inventory_set):
        fail("audio provenance collections do not match the inventory")

    declared: set[str] = set()
    installed: dict[str, str] = {}
    used_sources: set[str] = set()
    cue_variations: set[tuple[str, int]] = set()
    for index, artifact in enumerate(artifacts):
        if (
            not isinstance(artifact, dict)
            or set(artifact) != AUDIO_ARTIFACT_KEYS
        ):
            fail(f"audio artifact {index} is invalid")
        cue = artifact.get("cue")
        group = artifact.get("group")
        variation = artifact.get("variation")
        if (
            not isinstance(cue, str)
            or not cue
            or not isinstance(group, str)
            or not group
            or isinstance(variation, bool)
            or not isinstance(variation, int)
            or variation < 1
        ):
            fail(f"audio artifact {index} identity is invalid")
        cue_variation = (cue, variation)
        if cue_variation in cue_variations:
            fail("audio cue variations must be unique")
        cue_variations.add(cue_variation)
        if (
            isinstance(artifact.get("seed"), bool)
            or not isinstance(artifact.get("seed"), int)
            or artifact["seed"] < 0
            or not isinstance(artifact.get("options"), dict)
            or artifact["options"].get("style") != "suburban"
            or artifact["options"].get("level_class")
            not in {"tick", "ui", "sfx", "impact", "event"}
            or not isinstance(artifact.get("loop"), bool)
        ):
            fail(f"audio artifact {index} recipe is invalid")
        for field in ("duration_seconds", "peak_dbfs", "rms_dbfs"):
            value = artifact.get(field)
            if (
                isinstance(value, bool)
                or not isinstance(value, (int, float))
                or field == "duration_seconds"
                and value <= 0
            ):
                fail(f"audio artifact {index} {field} is invalid")
        relative = safe_path(
            artifact.get("file"), f"audio artifact {index} file"
        )
        if not relative.endswith(".wav"):
            fail(f"audio artifact {index} is not a WAV file")
        source_path = f"assets/audio/core/suburban/{relative}"
        checked_file(
            root,
            source_path,
            artifact.get("sha256"),
            f"audio artifact {index}",
        )
        if source_path in declared:
            fail("audio artifact paths must be unique")
        declared.add(source_path)
        installed[
            f"usr/share/pleb-bound/audio/core/suburban/{relative}"
        ] = source_path
        sources = artifact.get("sources")
        if (
            not isinstance(sources, list)
            or any(not isinstance(source, str) for source in sources)
            or len(sources) != len(set(sources))
        ):
            fail(f"audio artifact {index} sources must be an array")
        for source in sources:
            source_text = safe_path(source, f"audio artifact {index} source")
            if source_text not in inventory_set:
                fail(f"audio artifact {index} uses an undeclared source")
            used_sources.add(source_text)
        procedural_sources = artifact.get("procedural_sources")
        if (
            not isinstance(procedural_sources, list)
            or any(not isinstance(source, str) or not source
                   for source in procedural_sources)
            or len(procedural_sources) != len(set(procedural_sources))
        ):
            fail(
                f"audio artifact {index} procedural sources must be an array"
            )
    if used_sources:
        fail("audio artifact source coverage drifted")
    return declared, installed, {
        "artifacts": len(artifacts),
        "collections": len(collections),
        "inventory": len(inventory_set),
        "used_sources": len(used_sources),
    }


def validate_graphics(
    root: Path, manifest: object, cinematic_index: object
) -> tuple[set[str], dict[str, str], dict[str, int]]:
    if not isinstance(manifest, dict) or manifest.get("schema_version") != 1:
        fail("graphics manifest header is invalid")
    provenance = manifest.get("provenance")
    generator = manifest.get("generator")
    if (
        not isinstance(provenance, dict)
        or provenance.get("original_project_material_only") is not True
        or not isinstance(provenance.get("statement"), str)
        or not provenance["statement"]
        or not isinstance(generator, dict)
        or any(
            not isinstance(generator.get(key), str) or not generator[key]
            for key in ("name", "mode", "postprocess")
        )
    ):
        fail("graphics provenance or generation policy is incomplete")
    atlases = manifest.get("atlases")
    bitmaps = manifest.get("bitmaps")
    if (
        not isinstance(atlases, list)
        or len(atlases) != 15
        or not isinstance(bitmaps, list)
        or len(bitmaps) != 19
    ):
        fail("graphics catalog size is invalid")
    declared: set[str] = set()
    installed: dict[str, str] = {}
    ids: set[str] = set()
    for index, atlas in enumerate(atlases):
        if not isinstance(atlas, dict):
            fail(f"graphics atlas {index} is invalid")
        atlas_id = atlas.get("id")
        if not isinstance(atlas_id, str) or not atlas_id or atlas_id in ids:
            fail("graphics atlas ids must be unique")
        ids.add(atlas_id)
        output = checked_file(
            root,
            atlas.get("path"),
            atlas.get("sha256"),
            f"graphics atlas {index}",
        )
        source_paths = atlas.get("source_paths")
        if source_paths is not None:
            digests = atlas.get("sha256_sources")
            if (
                not isinstance(source_paths, list)
                or not source_paths
                or not isinstance(digests, list)
                or len(digests) != len(source_paths)
            ):
                fail(f"graphics atlas {index} sources are invalid")
            sources = [
                checked_file(
                    root, path, digest, f"graphics atlas {index} source"
                )
                for path, digest in zip(source_paths, digests)
            ]
        else:
            sources = [
                checked_file(
                    root,
                    atlas.get("source"),
                    atlas.get("sha256_source"),
                    f"graphics atlas {index} source",
                )
            ]
        if not output.endswith(".png") or any(
            not source.endswith(".png") for source in sources
        ):
            fail(f"graphics atlas {index} paths must be PNG files")
        declared.add(output)
        declared.update(sources)
        installed[
            "usr/share/pleb-bound/graphics/"
            + output.removeprefix("assets/graphics/")
        ] = output

    bitmap_ids: set[str] = set()
    cinematic_pngs: dict[str, tuple[str, str]] = {}
    for index, bitmap in enumerate(bitmaps):
        if not isinstance(bitmap, dict):
            fail(f"graphics bitmap {index} is invalid")
        bitmap_id = bitmap.get("id")
        if (
            not isinstance(bitmap_id, str)
            or not bitmap_id
            or bitmap_id in bitmap_ids
        ):
            fail("graphics bitmap ids must be unique")
        bitmap_ids.add(bitmap_id)
        png = checked_file(
            root,
            bitmap.get("png"),
            bitmap.get("sha256_png"),
            f"graphics bitmap {index} PNG",
        )
        ppm = checked_file(
            root,
            bitmap.get("ppm"),
            bitmap.get("sha256_ppm"),
            f"graphics bitmap {index} PPM",
        )
        if not png.endswith(".png") or not ppm.endswith(".ppm"):
            fail(f"graphics bitmap {index} has an invalid file type")
        declared.update((png, ppm))
        for source_path in (png, ppm):
            installed[
                "usr/share/pleb-bound/graphics/"
                + source_path.removeprefix("assets/graphics/")
            ] = source_path
        if "source" in bitmap or "sha256_source" in bitmap:
            source = checked_file(
                root,
                bitmap.get("source"),
                bitmap.get("sha256_source"),
                f"graphics bitmap {index} source",
            )
            if not source.endswith(".png"):
                fail(f"graphics bitmap {index} source must be a PNG file")
            declared.add(source)
            if not png.startswith("assets/graphics/bitmaps/cinematics/"):
                continue
            cinematic_pngs[bitmap_id] = (
                png.removeprefix("assets/graphics/"),
                hash_text(bitmap.get("sha256_png"), "cinematic bitmap hash"),
            )
    if len(declared) != 100 or len(installed) != 53:
        fail("graphics source or runtime media coverage drifted")

    if (
        not isinstance(cinematic_index, dict)
        or cinematic_index.get("schema_version") != 1
    ):
        fail("cinematic index header is invalid")
    scenes = cinematic_index.get("scenes")
    if not isinstance(scenes, list) or len(scenes) != 13:
        fail("cinematic index must contain thirteen scenes")
    seen_scene_ids: set[str] = set()
    for index, scene in enumerate(scenes):
        if not isinstance(scene, dict):
            fail(f"cinematic scene {index} is invalid")
        scene_id = scene.get("id")
        image = safe_path(scene.get("image"), f"cinematic scene {index} image")
        digest = hash_text(scene.get("sha256"), f"cinematic scene {index} hash")
        if (
            not isinstance(scene_id, str)
            or not scene_id
            or scene_id in seen_scene_ids
            or scene_id not in cinematic_pngs
            or cinematic_pngs[scene_id] != (image, digest)
        ):
            fail(f"cinematic scene {index} does not match its bitmap")
        seen_scene_ids.add(scene_id)
    if seen_scene_ids != set(cinematic_pngs):
        fail("cinematic index does not cover every cinematic bitmap")
    return declared, installed, {
        "atlases": len(atlases),
        "bitmaps": len(bitmaps),
        "scenes": len(scenes),
        "source_media": len(declared),
        "runtime_media": len(installed),
    }


def tracked_entries(root: Path) -> list[tuple[str, str]]:
    try:
        result = subprocess.run(
            ["git", "ls-files", "-s", "-z"],
            cwd=root,
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
    except (OSError, subprocess.CalledProcessError) as exc:
        fail(f"cannot list tracked source paths: {exc}")
    entries: list[tuple[str, str]] = []
    for raw in result.stdout.decode("utf-8").split("\0"):
        if not raw:
            continue
        try:
            metadata, path = raw.split("\t", 1)
            mode = metadata.split(" ", 1)[0]
        except ValueError:
            fail("tracked source path record is malformed")
        entries.append((mode, path))
    return entries


def validate_submodule_checkouts(
    root: Path,
    expected_submodules: set[str],
) -> dict[str, str]:
    try:
        result = subprocess.run(
            ["git", "submodule", "status", "--recursive"],
            cwd=root,
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
    except (OSError, subprocess.CalledProcessError) as exc:
        fail(f"cannot inspect submodule checkouts: {exc}")
    commits: dict[str, str] = {}
    for line in result.stdout.splitlines():
        if not line or line[0] != " ":
            fail("a submodule checkout is absent or not at its pinned commit")
        fields = line[1:].split()
        if len(fields) < 2 or not GIT_HASH_PATTERN.fullmatch(fields[0]):
            fail("submodule status record is malformed")
        commit = fields[0]
        path = safe_path(fields[1], "submodule checkout")
        if path in commits or not any(
            path == parent or path.startswith(parent + "/")
            for parent in expected_submodules
        ):
            fail(f"unexpected submodule checkout: {path}")
        try:
            status = subprocess.run(
                [
                    "git",
                    "status",
                    "--porcelain=v1",
                    "--untracked-files=all",
                ],
                cwd=root / path,
                check=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
        except (OSError, subprocess.CalledProcessError) as exc:
            fail(f"cannot inspect submodule checkout {path}: {exc}")
        if status.stdout:
            fail(f"submodule checkout has local changes: {path}")
        commits[path] = commit
    if not expected_submodules.issubset(commits):
        fail("release contract submodule checkouts are incomplete")
    return dict(sorted(commits.items()))


def validate_tracked_paths(
    root: Path,
    entries: Iterable[tuple[str, str]],
    declared_media: set[str],
    expected_submodules: set[str],
) -> dict[str, int]:
    tracked_media: set[str] = set()
    submodules: set[str] = set()
    sdk_links: set[str] = set()
    regular_files = 0
    for mode, raw_path in entries:
        path = safe_path(raw_path, "tracked source path")
        if mode == "160000":
            submodules.add(path)
            continue
        if mode == "120000":
            expected_target = EXPECTED_SDK_LINKS.get(path)
            candidate = root / path
            if (
                expected_target is None
                or not candidate.is_symlink()
                or candidate.readlink().as_posix() != expected_target
            ):
                fail(f"tracked SDK link target differs: {path}")
            try:
                candidate.resolve(strict=True).relative_to(root.resolve())
            except (OSError, ValueError) as exc:
                fail(f"tracked SDK link escapes the source root: {path}: {exc}")
            sdk_links.add(path)
            continue
        if mode not in {"100644", "100755"}:
            fail(f"tracked source path has an unsupported mode: {path}")
        regular_files += 1
        suffix = PurePosixPath(path).suffix.lower()
        if suffix in MEDIA_SUFFIXES:
            tracked_media.add(path)
            continue
        if path in SOURCE_SPECIAL_FILES or suffix in TEXT_SUFFIXES:
            continue
        if suffix == ".hex" and SAVE_FIXTURE_PATTERN.fullmatch(path):
            continue
        fail(f"tracked source path is outside the public allowlist: {path}")
    if submodules != expected_submodules:
        fail("tracked submodule paths do not match the release contract")
    if sdk_links != set(EXPECTED_SDK_LINKS):
        fail("tracked SDK links do not match the release contract")
    if tracked_media != declared_media:
        missing = sorted(declared_media - tracked_media)
        extra = sorted(tracked_media - declared_media)
        fail(f"source media declaration mismatch missing={missing} extra={extra}")
    return {
        "regular_files": regular_files,
        "submodules": len(submodules),
        "sdk_links": len(sdk_links),
        "media": len(tracked_media),
    }


def normalize_archive_name(name: str) -> str:
    if name in {".", "./"}:
        return ""
    while name.startswith("./"):
        name = name[2:]
    return safe_path(name.rstrip("/"), "archive member")


def parent_directories(paths: Iterable[str]) -> set[str]:
    directories = {""}
    for raw_path in paths:
        path = PurePosixPath(raw_path)
        for parent in path.parents:
            if str(parent) == ".":
                continue
            directories.add(str(parent))
    return directories


def validate_archive(
    root: Path,
    archive_path: Path,
    contract: dict,
    source_mappings: dict[str, str],
) -> dict[str, object]:
    expected_files = {
        contract["archive"]["executable"],
        *(record["installed"] for record in contract["fixed_files"]),
        *(record["installed"] for record in contract["licenses"]),
        *source_mappings,
    }
    expected_directories = parent_directories(expected_files)
    members: dict[str, tarfile.TarInfo] = {}
    file_data: dict[str, bytes] = {}
    try:
        with tarfile.open(archive_path, "r:gz") as archive:
            for member in archive:
                name = normalize_archive_name(member.name)
                if name in members:
                    fail(f"archive contains a duplicate member: {name}")
                members[name] = member
                if member.uid != 0 or member.gid != 0:
                    fail(f"archive member ownership drifted: {name}")
                if member.mtime != contract["archive"]["fixed_mtime"]:
                    fail(f"archive member timestamp drifted: {name}")
                mode = member.mode & 0o777
                if member.isdir():
                    if mode != 0o755:
                        fail(f"archive directory mode drifted: {name}")
                elif member.isfile():
                    expected_mode = (
                        0o755
                        if name == contract["archive"]["executable"]
                        else 0o644
                    )
                    if mode != expected_mode:
                        fail(f"archive file mode drifted: {name}")
                    stream = archive.extractfile(member)
                    if stream is None:
                        fail(f"archive file cannot be read: {name}")
                    file_data[name] = stream.read()
                else:
                    fail(f"archive contains an unsupported member: {name}")
    except (OSError, tarfile.TarError) as exc:
        fail(f"{archive_path}: {exc}")

    actual_files = set(file_data)
    actual_directories = {
        name for name, member in members.items() if member.isdir()
    }
    if actual_files != expected_files:
        missing = sorted(expected_files - actual_files)
        extra = sorted(actual_files - expected_files)
        fail(f"archive file allowlist mismatch missing={missing} extra={extra}")
    if actual_directories != expected_directories:
        missing = sorted(expected_directories - actual_directories)
        extra = sorted(actual_directories - expected_directories)
        fail(
            f"archive directory allowlist mismatch missing={missing} "
            f"extra={extra}"
        )
    if len(actual_files) != contract["archive"]["regular_files"]:
        fail("archive regular-file count drifted")
    if len(actual_directories) != contract["archive"]["directories"]:
        fail("archive directory count drifted")
    executable = file_data[contract["archive"]["executable"]]
    if not executable.startswith(b"\x7fELF"):
        fail("archive executable signature is invalid")

    byte_mappings = {
        record["installed"]: record["source"]
        for record in contract["fixed_files"] + contract["licenses"]
    }
    byte_mappings.update(source_mappings)
    for installed, source in byte_mappings.items():
        try:
            source_data = (root / source).read_bytes()
        except OSError as exc:
            fail(f"{source}: {exc}")
        if file_data[installed] != source_data:
            fail(f"installed file differs from its checked source: {installed}")
    return {
        "sha256": sha256_file(archive_path),
        "regular_files": len(actual_files),
        "directories": len(actual_directories),
        "bytes": sum(len(data) for data in file_data.values()),
    }


def report_hash(report: dict) -> str:
    payload = json.dumps(
        report, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("utf-8")
    return sha256_bytes(payload)


def validate_all(
    root: Path = ROOT,
    contract_path: Path = DEFAULT_CONTRACT,
    archive_path: Path = DEFAULT_ARCHIVE,
) -> dict[str, object]:
    contract_document = load_json(contract_path)
    contract = validate_contract(contract_document, root)
    media = contract["media"]
    audio_manifest = load_json(root / media["audio_manifest"])
    audio_provenance = load_json(root / media["audio_provenance"])
    graphics_manifest = load_json(root / media["graphics_manifest"])
    cinematic_index = load_json(root / media["cinematic_index"])
    audio_declared, audio_installed, audio_summary = validate_audio(
        root, audio_manifest, audio_provenance
    )
    runtime_manifests = (
        Path(media["runtime_ambience_neighborhood"]),
        Path(media["runtime_ambience_mercantile"]),
        Path(media["runtime_ambience_civic"]),
        Path(media["runtime_ambience_uncanny"]),
        Path(media["runtime_ambience_maple"]),
    )
    runtime_declared, runtime_installed, runtime_summary = (
        validate_runtime_audio(
            root,
            Path(media["runtime_music_manifest"]),
            runtime_manifests,
        )
    )
    graphics_declared, graphics_installed, graphics_summary = validate_graphics(
        root, graphics_manifest, cinematic_index
    )
    declared_media = (
        audio_declared | runtime_declared | graphics_declared |
        DOCUMENTATION_MEDIA
    )
    if len(declared_media) != 183:
        fail("declared source media count drifted")
    source_summary = validate_tracked_paths(
        root,
        tracked_entries(root),
        declared_media,
        set(contract["submodules"]),
    )
    submodule_commits = validate_submodule_checkouts(
        root,
        set(contract["submodules"]),
    )
    source_summary["submodule_checkouts"] = len(submodule_commits)
    installed_media = dict(audio_installed)
    installed_media.update(runtime_installed)
    installed_media.update(graphics_installed)
    if len(installed_media) != 131:
        fail("installed media allowlist count drifted")
    archive_summary = validate_archive(
        root, archive_path, contract, installed_media
    )
    report: dict[str, object] = {
        "schema_version": 1,
        "contract": contract["contract"],
        "source": source_summary,
        "submodule_commits": submodule_commits,
        "audio": {
            **audio_summary,
            "core_artifacts": audio_summary["artifacts"],
            **runtime_summary,
            "runtime_artifacts": runtime_summary["artifacts"],
            "artifacts": (
                audio_summary["artifacts"] + runtime_summary["artifacts"]
            ),
        },
        "graphics": graphics_summary,
        "licenses": {
            "components": len(contract["licenses"]),
            "verified": len(contract["licenses"]),
        },
        "archive": archive_summary,
        "manifest_hashes": {
            "contract": sha256_file(contract_path),
            "audio": sha256_file(root / media["audio_manifest"]),
            "audio_provenance": sha256_file(root / media["audio_provenance"]),
            "runtime_music": sha256_file(
                root / media["runtime_music_manifest"]
            ),
            "runtime_ambience_neighborhood": sha256_file(
                root / media["runtime_ambience_neighborhood"]
            ),
            "runtime_ambience_mercantile": sha256_file(
                root / media["runtime_ambience_mercantile"]
            ),
            "runtime_ambience_civic": sha256_file(
                root / media["runtime_ambience_civic"]
            ),
            "runtime_ambience_uncanny": sha256_file(
                root / media["runtime_ambience_uncanny"]
            ),
            "runtime_ambience_maple": sha256_file(
                root / media["runtime_ambience_maple"]
            ),
            "graphics": sha256_file(root / media["graphics_manifest"]),
            "cinematics": sha256_file(root / media["cinematic_index"]),
        },
    }
    report["report_hash"] = report_hash(report)
    return report


def write_report(path: Path, report: dict[str, object]) -> None:
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
    except OSError as exc:
        fail(f"{path}: {exc}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--contract", type=Path, default=DEFAULT_CONTRACT)
    parser.add_argument("--archive", type=Path, default=DEFAULT_ARCHIVE)
    parser.add_argument("--report", type=Path)
    arguments = parser.parse_args()
    if not arguments.check and arguments.report is None:
        parser.error("specify --check and/or --report")
    try:
        report = validate_all(
            ROOT, arguments.contract, arguments.archive
        )
        if arguments.report is not None:
            write_report(arguments.report, report)
    except ValueError as exc:
        print(f"FAIL release-artifacts: {exc}", file=sys.stderr)
        return 1
    source = report["source"]
    audio = report["audio"]
    graphics = report["graphics"]
    licenses = report["licenses"]
    archive = report["archive"]
    assert isinstance(source, dict)
    assert isinstance(audio, dict)
    assert isinstance(graphics, dict)
    assert isinstance(licenses, dict)
    assert isinstance(archive, dict)
    if arguments.check:
        print(
            "PASS release-artifacts "
            f"source-media={source['media']} "
            f"audio={audio['artifacts']} "
            f"graphics={graphics['source_media']}/"
            f"{graphics['runtime_media']} "
            f"licenses={licenses['verified']} "
            f"archive={archive['regular_files']}/"
            f"{archive['directories']} "
            f"hash={report['report_hash']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
