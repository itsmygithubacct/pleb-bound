#!/usr/bin/env python3
"""Validate the packaged music and ambience runtime bank."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import sys
import wave


ROOT = Path(__file__).resolve().parents[1]
MUSIC_MANIFEST = Path("assets/audio/runtime/showcase/manifest.json")
AMBIENCE_MANIFESTS = (
    Path("assets/audio/runtime/ambience/neighborhood/manifest.json"),
    Path("assets/audio/runtime/ambience/mercantile/manifest.json"),
    Path("assets/audio/runtime/ambience/civic/manifest.json"),
    Path("assets/audio/runtime/ambience/uncanny/manifest.json"),
    Path("assets/audio/runtime/ambience/maple/manifest.json"),
)
HASH_PATTERN = re.compile(r"^[0-9a-f]{64}$")
FORMAT = "mono 44100 Hz signed 16-bit PCM WAV"
AUDIO_FORMAT = {
    "sample_rate": 44100,
    "channels": 1,
    "sample_width": 2,
    "encoding": "signed PCM WAV",
}
MUSIC_ARTIFACTS = {
    "battle_loop.wav": ("battle_loop", True),
    "thinking_loop.wav": ("thinking_loop", True),
    "victory_fanfare.wav": ("victory_fanfare", False),
    "start_fanfare.wav": ("start_fanfare", False),
    "win_fanfare.wav": ("win_fanfare", False),
    "menu_theme.wav": ("menu_theme", True),
    "tension_loop.wav": ("tension_loop", True),
    "defeat_sting.wav": ("defeat_sting", False),
}
AMBIENCE_ARTIFACTS = {
    "neighborhood": ("neighborhood.wav", "wind"),
    "mercantile": ("mercantile.wav", "crowd"),
    "civic": ("civic.wav", "mechanical"),
    "uncanny": ("uncanny.wav", "space"),
    "maple": ("maple.wav", "forest"),
}


def fail(message: str) -> None:
    raise ValueError(message)


def safe_path(value: object, context: str) -> str:
    if not isinstance(value, str) or not value or "\\" in value:
        fail(f"{context} is not a portable path")
    path = PurePosixPath(value)
    if path.is_absolute() or ".." in path.parts or "." in path.parts:
        fail(f"{context} is not a safe relative path")
    if str(path) != value:
        fail(f"{context} is not normalized")
    return value


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    except OSError as exc:
        fail(f"{path}: {exc}")
    return digest.hexdigest()


def hash_value(value: object, context: str) -> str:
    if not isinstance(value, str) or not HASH_PATTERN.fullmatch(value):
        fail(f"{context} is not a lowercase SHA-256 value")
    return value


def load_json(path: Path) -> dict:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"{path}: {exc}")
    if not isinstance(document, dict):
        fail(f"{path}: manifest root is not an object")
    return document


def validate_wav(
    path: Path, expected_hash: object, expected_duration: object
) -> None:
    digest = hash_value(expected_hash, f"{path} hash")
    if not path.is_file() or sha256_file(path) != digest:
        fail(f"{path}: WAV hash drifted")
    if (
        isinstance(expected_duration, bool)
        or not isinstance(expected_duration, (int, float))
        or expected_duration <= 0
    ):
        fail(f"{path}: duration is invalid")
    try:
        with wave.open(str(path), "rb") as stream:
            if (
                stream.getnchannels() != 1
                or stream.getsampwidth() != 2
                or stream.getframerate() != 44100
                or stream.getcomptype() != "NONE"
            ):
                fail(f"{path}: WAV format drifted")
            duration = stream.getnframes() / 44100
    except (OSError, wave.Error) as exc:
        fail(f"{path}: {exc}")
    if abs(duration - float(expected_duration)) > 1.0 / 44100:
        fail(f"{path}: WAV duration drifted")


def validate_seam(value: object, context: str) -> None:
    if not isinstance(value, dict) or value.get("seamless") is not True:
        fail(f"{context} is not marked seamless")
    step = value.get("step_ratio")
    level = value.get("level_ratio")
    if (
        isinstance(step, bool)
        or not isinstance(step, (int, float))
        or step < 0
        or step > 1.0
        or isinstance(level, bool)
        or not isinstance(level, (int, float))
        or level < 0.25
        or level > 4.0
    ):
        fail(f"{context} seam metrics are outside the runtime limits")


def validate_music(
    root: Path, relative_manifest: Path
) -> tuple[set[str], dict[str, str], dict[str, int]]:
    manifest_path = root / relative_manifest
    document = load_json(manifest_path)
    if (
        document.get("schema_version") != 1
        or document.get("generator") != "music_sound_generator"
        or document.get("command") != "pack"
        or document.get("pack") != "showcase"
        or document.get("format") != FORMAT
        or document.get("audio") != AUDIO_FORMAT
        or document.get("seed_scheme") != "stable-v2"
        or "no sample banks" not in str(document.get("synthesis"))
        or document.get("runtime_postprocess") != {
            "algorithm": "equal-power-head-tail-overlap-v1",
            "crossfade_seconds": 0.25,
            "purpose": (
                "remove capture startup latency and close the runtime seam"
            ),
        }
    ):
        fail("music runtime manifest header is invalid")
    workspace = document.get("workspace")
    if (
        not isinstance(workspace, dict)
        or workspace.get("configured_with") != "STRUDEL_DIR"
        or not isinstance(workspace.get("directory_name"), str)
        or "/" in workspace["directory_name"]
        or "\\" in workspace["directory_name"]
    ):
        fail("music authoring workspace record is invalid")
    artifacts = document.get("artifacts")
    if not isinstance(artifacts, list) or len(artifacts) != 8:
        fail("music runtime manifest must contain eight artifacts")
    declared: set[str] = set()
    installed: dict[str, str] = {}
    seen: set[str] = set()
    loops = 0
    for index, artifact in enumerate(artifacts):
        if not isinstance(artifact, dict):
            fail(f"music artifact {index} is invalid")
        filename = safe_path(
            artifact.get("file"), f"music artifact {index} file"
        )
        if filename not in MUSIC_ARTIFACTS or filename in seen:
            fail(f"music artifact {index} identity is invalid")
        seen.add(filename)
        cue, looping = MUSIC_ARTIFACTS[filename]
        if (
            artifact.get("cue") != cue
            or artifact.get("loop") is not looping
            or artifact.get("sources") != []
            or artifact.get("take") != 1
        ):
            fail(f"music artifact {index} recipe is invalid")
        pattern = artifact.get("pattern")
        if (
            not isinstance(pattern, dict)
            or pattern.get("id") != cue
            or "no sample banks" not in str(pattern.get("synthesis"))
        ):
            fail(f"music artifact {index} pattern record is invalid")
        hash_value(
            pattern.get("sha256"), f"music artifact {index} pattern hash"
        )
        if looping:
            hash_value(
                artifact.get("source_wav_sha256"),
                f"music artifact {index} source capture hash",
            )
            if artifact.get("source_integer_cycles") is not True:
                fail(f"music artifact {index} cycle record is invalid")
            validate_seam(
                artifact.get("seam"), f"music artifact {index}"
            )
            loops += 1
        source = (
            "assets/audio/runtime/showcase/" + filename
        )
        validate_wav(
            root / source,
            artifact.get("sha256"),
            artifact.get("duration_seconds"),
        )
        declared.add(source)
        installed[
            "usr/share/pleb-bound/audio/runtime/showcase/" + filename
        ] = source
    if seen != set(MUSIC_ARTIFACTS) or loops != 4:
        fail("music runtime coverage is incomplete")
    return declared, installed, {
        "music": len(artifacts),
        "music_loops": loops,
    }


def validate_ambience(
    root: Path, relative_manifests: tuple[Path, ...]
) -> tuple[set[str], dict[str, str], dict[str, int]]:
    if len(relative_manifests) != 5:
        fail("five ambience manifests are required")
    declared: set[str] = set()
    installed: dict[str, str] = {}
    seen: set[str] = set()
    for manifest_relative in relative_manifests:
        profile = manifest_relative.parent.name
        if profile not in AMBIENCE_ARTIFACTS or profile in seen:
            fail("ambience profile identity is invalid")
        seen.add(profile)
        document = load_json(root / manifest_relative)
        if (
            document.get("schema_version") != 1
            or document.get("generator") !=
                "environment_ambience_generator"
            or document.get("command") != "render"
            or document.get("format") != FORMAT
            or document.get("audio") != AUDIO_FORMAT
            or document.get("seed_scheme") != "stable-v2"
        ):
            fail(f"{profile} ambience manifest header is invalid")
        artifacts = document.get("artifacts")
        if not isinstance(artifacts, list) or len(artifacts) != 1:
            fail(f"{profile} ambience manifest must contain one artifact")
        artifact = artifacts[0]
        filename, cue = AMBIENCE_ARTIFACTS[profile]
        if (
            not isinstance(artifact, dict)
            or artifact.get("file") != filename
            or artifact.get("cue") != cue
            or artifact.get("loop") is not True
            or artifact.get("variation") != 1
            or artifact.get("sources") != []
        ):
            fail(f"{profile} ambience recipe is invalid")
        validate_seam(artifact.get("seam"), f"{profile} ambience")
        source = (
            f"assets/audio/runtime/ambience/{profile}/{filename}"
        )
        validate_wav(
            root / source,
            artifact.get("sha256"),
            artifact.get("duration_seconds"),
        )
        declared.add(source)
        installed[
            f"usr/share/pleb-bound/audio/runtime/ambience/"
            f"{profile}/{filename}"
        ] = source
    if seen != set(AMBIENCE_ARTIFACTS):
        fail("ambience runtime coverage is incomplete")
    return declared, installed, {"ambience": len(seen)}


def validate_runtime_audio(
    root: Path = ROOT,
    music_manifest: Path = MUSIC_MANIFEST,
    ambience_manifests: tuple[Path, ...] = AMBIENCE_MANIFESTS,
) -> tuple[set[str], dict[str, str], dict[str, int]]:
    music_declared, music_installed, music_summary = validate_music(
        root, music_manifest
    )
    ambience_declared, ambience_installed, ambience_summary = (
        validate_ambience(root, ambience_manifests)
    )
    declared = music_declared | ambience_declared
    installed = dict(music_installed)
    installed.update(ambience_installed)
    if len(declared) != 13 or len(installed) != 13:
        fail("runtime audio artifact coverage drifted")
    return declared, installed, {
        **music_summary,
        **ambience_summary,
        "artifacts": len(declared),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()
    if not arguments.check:
        parser.error("specify --check")
    try:
        _, _, summary = validate_runtime_audio()
    except ValueError as exc:
        print(f"FAIL runtime-audio: {exc}", file=sys.stderr)
        return 1
    print(
        "PASS runtime-audio "
        f"music={summary['music']} loops={summary['music_loops']} "
        f"ambience={summary['ambience']} artifacts={summary['artifacts']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
