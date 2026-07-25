#!/usr/bin/env python3
"""Close captured music loops with a measured equal-power overlap."""

from __future__ import annotations

import argparse
from array import array
import hashlib
import json
import math
from pathlib import Path
import sys
import wave


SAMPLE_RATE = 44_100
SAMPLE_WIDTH = 2
CHANNELS = 1
CROSSFADE_SECONDS = 0.25
ALGORITHM = "equal-power-head-tail-overlap-v1"
MAX_STEP_RATIO = 1.0
MAX_LEVEL_DRIFT = 4.0


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def read_wav(path: Path) -> array:
    with wave.open(str(path), "rb") as stream:
        if (
            stream.getnchannels() != CHANNELS
            or stream.getsampwidth() != SAMPLE_WIDTH
            or stream.getframerate() != SAMPLE_RATE
            or stream.getcomptype() != "NONE"
        ):
            raise ValueError(f"{path}: expected mono 44100 Hz PCM16 WAV")
        frames = array("h")
        frames.frombytes(stream.readframes(stream.getnframes()))
    if sys.byteorder != "little":
        frames.byteswap()
    if len(frames) < 2:
        raise ValueError(f"{path}: audio is empty")
    return frames


def write_wav(path: Path, frames: array) -> None:
    payload = array("h", frames)
    if sys.byteorder != "little":
        payload.byteswap()
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(CHANNELS)
        stream.setsampwidth(SAMPLE_WIDTH)
        stream.setframerate(SAMPLE_RATE)
        stream.writeframes(payload.tobytes())


def rms(frames: array) -> float:
    if not frames:
        return 0.0
    return math.sqrt(
        sum(float(sample) * float(sample) for sample in frames) /
        len(frames)
    )


def seam_metrics(frames: array) -> dict[str, float | bool]:
    largest_step = max(
        abs(frames[index] - frames[index - 1])
        for index in range(1, len(frames))
    )
    step = abs(frames[0] - frames[-1])
    window = max(1, min(len(frames) // 2, round(0.05 * SAMPLE_RATE)))
    head_rms = rms(frames[:window])
    tail_rms = rms(frames[-window:])
    step_ratio = step / max(float(largest_step), 1.0)
    level_ratio = tail_rms / max(head_rms, 1.0e-12)
    seamless = (
        step_ratio <= MAX_STEP_RATIO
        and 1.0 / MAX_LEVEL_DRIFT <= level_ratio <= MAX_LEVEL_DRIFT
    )
    return {
        "step_ratio": round(step_ratio, 6),
        "level_ratio": round(level_ratio, 6),
        "seamless": seamless,
    }


def overlap_loop(frames: array) -> array:
    overlap = round(CROSSFADE_SECONDS * SAMPLE_RATE)
    if len(frames) <= overlap * 2:
        raise ValueError("music loop is too short for the overlap")
    result = array("h")
    denominator = float(overlap - 1)
    for index in range(overlap):
        phase = (math.pi * 0.5) * (float(index) / denominator)
        mixed = (
            float(frames[-overlap + index]) * math.cos(phase) +
            float(frames[index]) * math.sin(phase)
        )
        result.append(max(-32768, min(32767, round(mixed))))
    result.extend(frames[overlap:-overlap])
    return result


def load_manifest(path: Path) -> dict:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"{path}: {exc}") from exc
    if (
        not isinstance(document, dict)
        or document.get("schema_version") != 1
        or document.get("generator") != "music_sound_generator"
        or not isinstance(document.get("artifacts"), list)
    ):
        raise ValueError(f"{path}: unsupported music manifest")
    return document


def checked_artifact_path(manifest_path: Path, artifact: dict) -> Path:
    filename = artifact.get("file")
    if (
        not isinstance(filename, str)
        or not filename
        or Path(filename).name != filename
        or not filename.endswith(".wav")
    ):
        raise ValueError("music artifact path is invalid")
    path = manifest_path.parent / filename
    if not path.is_file():
        raise ValueError(f"{path}: music artifact is missing")
    return path


def process(manifest_path: Path) -> None:
    document = load_manifest(manifest_path)
    if "runtime_postprocess" in document:
        raise ValueError("music manifest is already postprocessed")
    loop_count = 0
    for raw_artifact in document["artifacts"]:
        if not isinstance(raw_artifact, dict):
            raise ValueError("music artifact is not an object")
        artifact = raw_artifact
        path = checked_artifact_path(manifest_path, artifact)
        expected = artifact.get("sha256")
        actual = sha256_file(path)
        if expected != actual:
            raise ValueError(f"{path}: source capture hash does not match")
        if artifact.get("loop") is not True:
            continue
        frames = read_wav(path)
        closed = overlap_loop(frames)
        write_wav(path, closed)
        metrics = seam_metrics(closed)
        if metrics["seamless"] is not True:
            raise ValueError(f"{path}: postprocessed loop still has a seam")
        artifact["source_wav_sha256"] = actual
        artifact["source_integer_cycles"] = bool(
            artifact.pop("integer_cycles", False)
        )
        artifact["duration_seconds"] = round(
            len(closed) / SAMPLE_RATE, 6
        )
        artifact["sha256"] = sha256_file(path)
        artifact["seam"] = metrics | {
            "note": "measured on the runtime WAV after equal-power overlap"
        }
        loop_count += 1
    if loop_count < 1:
        raise ValueError("music manifest contains no loops")
    document["runtime_postprocess"] = {
        "algorithm": ALGORITHM,
        "crossfade_seconds": CROSSFADE_SECONDS,
        "purpose": "remove capture startup latency and close the runtime seam",
    }
    manifest_path.write_text(
        json.dumps(document, indent=2, ensure_ascii=True) + "\n",
        encoding="utf-8",
    )


def check(manifest_path: Path) -> None:
    document = load_manifest(manifest_path)
    if document.get("runtime_postprocess") != {
        "algorithm": ALGORITHM,
        "crossfade_seconds": CROSSFADE_SECONDS,
        "purpose": "remove capture startup latency and close the runtime seam",
    }:
        raise ValueError("music runtime postprocess record is invalid")
    loops = 0
    for raw_artifact in document["artifacts"]:
        if not isinstance(raw_artifact, dict):
            raise ValueError("music artifact is not an object")
        artifact = raw_artifact
        path = checked_artifact_path(manifest_path, artifact)
        if sha256_file(path) != artifact.get("sha256"):
            raise ValueError(f"{path}: runtime hash drifted")
        frames = read_wav(path)
        if abs(
            len(frames) / SAMPLE_RATE -
            float(artifact.get("duration_seconds", -1.0))
        ) > 1.0 / SAMPLE_RATE:
            raise ValueError(f"{path}: duration drifted")
        if artifact.get("loop") is True:
            source_hash = artifact.get("source_wav_sha256")
            if (
                not isinstance(source_hash, str)
                or len(source_hash) != 64
                or any(character not in "0123456789abcdef"
                       for character in source_hash)
                or artifact.get("source_integer_cycles") is not True
            ):
                raise ValueError(f"{path}: source-loop record is invalid")
            measured = seam_metrics(frames)
            recorded = artifact.get("seam")
            if (
                not isinstance(recorded, dict)
                or recorded.get("seamless") is not True
                or recorded.get("note") !=
                    "measured on the runtime WAV after equal-power overlap"
                or measured["seamless"] is not True
                or measured["step_ratio"] != recorded.get("step_ratio")
                or measured["level_ratio"] != recorded.get("level_ratio")
            ):
                raise ValueError(f"{path}: loop seam record drifted")
            loops += 1
    if loops != 4:
        raise ValueError("music manifest must contain four closed loops")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()
    try:
        if arguments.check:
            check(arguments.manifest)
        else:
            process(arguments.manifest)
    except (OSError, ValueError, wave.Error) as exc:
        print(f"FAIL music-loops: {exc}", file=sys.stderr)
        return 1
    print(
        "PASS music-loops "
        f"mode={'check' if arguments.check else 'process'} "
        "loops=4 seam=closed"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
