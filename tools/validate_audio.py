#!/usr/bin/env python3
"""Validate generated WAV checksums and the bundled CC0 source ledger."""

from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import sys
import wave


def load(path: Path) -> dict:
    with path.open(encoding="utf-8") as stream:
        value = json.load(stream)
    if not isinstance(value, dict):
        raise SystemExit(f"{path}: expected a JSON object")
    return value


def digest(path: Path) -> str:
    result = sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: validate_audio.py MANIFEST SOURCE_LEDGER")
    manifest_path = Path(sys.argv[1])
    ledger_path = Path(sys.argv[2])
    manifest = load(manifest_path)
    ledger = load(ledger_path)
    artifacts = manifest.get("artifacts")
    collections = ledger.get("collections")
    inventory = ledger.get("inventory")
    if manifest.get("schema_version") != 1 or not isinstance(artifacts, list):
        raise SystemExit("invalid generated-audio manifest")
    if manifest.get("source_licensing") != "CC0 1.0":
        raise SystemExit("generated-audio manifest is not CC0-only")
    if ledger.get("schema_version") != 1 or not isinstance(collections, list):
        raise SystemExit("invalid audio source ledger")
    if ledger.get("missing") or ledger.get("invalid"):
        raise SystemExit("audio source ledger reports unresolved inputs")
    if (not isinstance(inventory, list) or
            any(not isinstance(item, str) or not item for item in inventory) or
            len(inventory) != len(set(inventory))):
        raise SystemExit("audio source inventory is invalid")
    approved_sources = set(inventory)
    described_sources: set[str] = set()
    for collection in collections:
        if not isinstance(collection, dict):
            raise SystemExit("audio source ledger collection is invalid")
        if collection.get("license") not in ("CC0", "CC0 1.0", "Public Domain"):
            raise SystemExit("audio source ledger contains a non-CC0 source")
        source_page = str(collection.get("source_page", ""))
        owner = PurePosixPath(str(collection.get("owner_provenance", "")))
        owner_is_safe = (
            str(owner) not in ("", ".")
            and not owner.is_absolute()
            and ".." not in owner.parts
            and owner.name == "provenance.json"
        )
        if not source_page.startswith("https://") and not owner_is_safe:
            raise SystemExit("audio source ledger has no URL or owning ledger")
        logical_files = collection.get("logical_files")
        if (not isinstance(logical_files, list) or
                any(not isinstance(item, str) or not item
                    for item in logical_files)):
            raise SystemExit("audio source collection has invalid logical files")
        described_sources.update(logical_files)
    if described_sources != approved_sources:
        raise SystemExit("audio source inventory and collections disagree")
    foley = 0
    artifact_paths: set[PurePosixPath] = set()
    artifact_cues: set[str] = set()
    for artifact in artifacts:
        if not isinstance(artifact, dict):
            raise SystemExit("invalid audio artifact record")
        raw_path = artifact.get("file", "")
        relative = PurePosixPath(raw_path)
        cue = artifact.get("cue")
        checksum = artifact.get("sha256")
        if (not isinstance(raw_path, str) or "\\" in raw_path or
                relative.is_absolute() or ".." in relative.parts or
                relative.suffix != ".wav"):
            raise SystemExit(f"unsafe audio artifact path: {relative}")
        if relative in artifact_paths:
            raise SystemExit(f"duplicate audio artifact path: {relative}")
        if not isinstance(cue, str) or not cue or cue in artifact_cues:
            raise SystemExit(f"invalid or duplicate audio cue: {cue}")
        if (not isinstance(checksum, str) or len(checksum) != 64 or
                any(character not in "0123456789abcdef" for character in checksum)):
            raise SystemExit(f"invalid audio checksum: {relative}")
        artifact_paths.add(relative)
        artifact_cues.add(cue)
        path = manifest_path.parent.joinpath(*relative.parts)
        if digest(path) != checksum:
            raise SystemExit(f"audio checksum mismatch: {relative}")
        try:
            with wave.open(str(path), "rb") as audio:
                if (audio.getnchannels() != 1 or audio.getsampwidth() != 2 or
                        audio.getframerate() != 44100 or
                        audio.getcomptype() != "NONE" or
                        audio.getnframes() <= 0):
                    raise SystemExit(f"unsupported audio format: {relative}")
        except (EOFError, wave.Error) as exc:
            raise SystemExit(f"invalid WAV file: {relative}: {exc}") from exc
        sources = artifact.get("sources")
        if (not isinstance(sources, list) or
                any(not isinstance(item, str) for item in sources) or
                len(sources) != len(set(sources)) or
                any(item not in approved_sources for item in sources)):
            raise SystemExit(f"invalid source list: {relative}")
        if sources:
            foley += 1
    actual_paths = {
        PurePosixPath(path.relative_to(manifest_path.parent).as_posix())
        for path in manifest_path.parent.rglob("*.wav")
    }
    if actual_paths != artifact_paths:
        raise SystemExit("audio manifest and bundled WAV files disagree")
    print(
        f"PASS audio-manifest wavs={len(artifacts)} "
        f"foley={foley} collections={len(collections)}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
