#!/usr/bin/env python3
"""Adversarial tests for the release-artifact allowlist."""

from copy import copy, deepcopy
import importlib.util
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "build" / "dist" / "pleb-bound-0.3.0.tar.gz"
CONTRACT_PATH = ROOT / "packaging" / "release-artifacts.json"
SPEC = importlib.util.spec_from_file_location(
    "validate_release_artifacts",
    ROOT / "tools" / "validate_release_artifacts.py",
)
assert SPEC and SPEC.loader
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ReleaseArtifactTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        if not ARCHIVE.is_file():
            raise AssertionError("make package must run before this suite")
        cls.contract = json.loads(CONTRACT_PATH.read_text(encoding="utf-8"))
        media = cls.contract["media"]
        cls.audio = json.loads(
            (ROOT / media["audio_manifest"]).read_text(encoding="utf-8")
        )
        cls.audio_provenance = json.loads(
            (ROOT / media["audio_provenance"]).read_text(encoding="utf-8")
        )
        cls.graphics = json.loads(
            (ROOT / media["graphics_manifest"]).read_text(encoding="utf-8")
        )
        cls.cinematics = json.loads(
            (ROOT / media["cinematic_index"]).read_text(encoding="utf-8")
        )

    def rewrite_archive(
        self,
        destination: Path,
        *,
        replace: tuple[str, bytes] | None = None,
        extra: tuple[tarfile.TarInfo, bytes | None] | None = None,
    ) -> None:
        with (
            tarfile.open(ARCHIVE, "r:gz") as source,
            tarfile.open(destination, "w:gz") as target,
        ):
            for member in source:
                copied = copy(member)
                data: bytes | None = None
                if member.isfile():
                    stream = source.extractfile(member)
                    assert stream is not None
                    data = stream.read()
                normalized = VALIDATOR.normalize_archive_name(member.name)
                if replace is not None and normalized == replace[0]:
                    data = replace[1]
                    copied.size = len(data)
                target.addfile(
                    copied,
                    io.BytesIO(data) if data is not None else None,
                )
            if extra is not None:
                member, data = extra
                target.addfile(
                    member,
                    io.BytesIO(data) if data is not None else None,
                )

    @staticmethod
    def archive_member(
        name: str,
        *,
        data: bytes = b"x",
        member_type: bytes = tarfile.REGTYPE,
    ) -> tuple[tarfile.TarInfo, bytes | None]:
        member = tarfile.TarInfo(name)
        member.type = member_type
        member.uid = 0
        member.gid = 0
        member.mtime = 1767225600
        member.mode = 0o644
        if member_type == tarfile.REGTYPE:
            member.size = len(data)
            return member, data
        member.size = 0
        member.linkname = "usr/bin/pleb-bound"
        return member, None

    def test_real_release_is_deterministic(self) -> None:
        first = VALIDATOR.validate_all(ROOT, CONTRACT_PATH, ARCHIVE)
        second = VALIDATOR.validate_all(ROOT, CONTRACT_PATH, ARCHIVE)
        self.assertEqual(first, second)
        self.assertEqual(first["source"]["media"], 125)
        self.assertEqual(first["audio"]["artifacts"], 64)
        self.assertEqual(first["graphics"]["runtime_media"], 41)
        self.assertEqual(first["licenses"]["verified"], 14)
        self.assertEqual(first["archive"]["regular_files"], 130)
        self.assertEqual(first["archive"]["directories"], 28)

    def test_rejects_audio_hash_drift(self) -> None:
        manifest = deepcopy(self.audio)
        manifest["artifacts"][0]["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "hash drifted"):
            VALIDATOR.validate_audio(
                ROOT,
                manifest,
                self.audio_provenance,
            )

    def test_rejects_undeclared_audio_source(self) -> None:
        manifest = deepcopy(self.audio)
        manifest["artifacts"][0]["sources"].append(
            "unarmed_foley_generator/sources/unlisted.wav"
        )
        with self.assertRaisesRegex(ValueError, "undeclared source"):
            VALIDATOR.validate_audio(
                ROOT,
                manifest,
                self.audio_provenance,
            )

    def test_rejects_audio_license_drift(self) -> None:
        provenance = deepcopy(self.audio_provenance)
        provenance["collections"][0]["license"] = "unverified"
        with self.assertRaisesRegex(ValueError, "invalid license"):
            VALIDATOR.validate_audio(ROOT, self.audio, provenance)

    def test_rejects_missing_graphics_source_hash(self) -> None:
        manifest = deepcopy(self.graphics)
        del manifest["atlases"][0]["sha256_source"]
        with self.assertRaisesRegex(ValueError, "lowercase SHA-256"):
            VALIDATOR.validate_graphics(
                ROOT,
                manifest,
                self.cinematics,
            )

    def test_rejects_unverified_graphics_origin(self) -> None:
        manifest = deepcopy(self.graphics)
        manifest["provenance"]["original_project_material_only"] = False
        with self.assertRaisesRegex(ValueError, "generation policy"):
            VALIDATOR.validate_graphics(
                ROOT,
                manifest,
                self.cinematics,
            )

    def test_rejects_unlisted_source_media(self) -> None:
        audio, _, _ = VALIDATOR.validate_audio(
            ROOT,
            self.audio,
            self.audio_provenance,
        )
        graphics, _, _ = VALIDATOR.validate_graphics(
            ROOT,
            self.graphics,
            self.cinematics,
        )
        entries = VALIDATOR.tracked_entries(ROOT)
        entries.append(
            (
                "100644",
                "assets/audio/core/suburban/interface/unlisted.wav",
            )
        )
        with self.assertRaisesRegex(ValueError, "declaration mismatch"):
            VALIDATOR.validate_tracked_paths(
                entries,
                audio | graphics,
                set(self.contract["submodules"]),
            )

    def test_rejects_incomplete_license_mapping(self) -> None:
        contract = deepcopy(self.contract)
        contract["licenses"].pop()
        with self.assertRaisesRegex(ValueError, "fourteen license mappings"):
            VALIDATOR.validate_contract(contract, ROOT)

    def test_rejects_license_hash_drift(self) -> None:
        contract = deepcopy(self.contract)
        contract["licenses"][0]["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "hash drifted"):
            VALIDATOR.validate_contract(contract, ROOT)

    def test_rejects_unsafe_archive_member(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            archive = Path(temporary) / "unsafe.tar.gz"
            with tarfile.open(archive, "w:gz") as target:
                member, data = self.archive_member("../outside")
                target.addfile(member, io.BytesIO(data))
            with self.assertRaisesRegex(ValueError, "safe relative path"):
                VALIDATOR.validate_archive(
                    ROOT,
                    archive,
                    self.contract,
                    {},
                )

    def test_rejects_archive_link(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            archive = Path(temporary) / "link.tar.gz"
            with tarfile.open(archive, "w:gz") as target:
                member, _ = self.archive_member(
                    "usr/share/pleb-bound/link",
                    member_type=tarfile.SYMTYPE,
                )
                target.addfile(member)
            with self.assertRaisesRegex(ValueError, "unsupported member"):
                VALIDATOR.validate_archive(
                    ROOT,
                    archive,
                    self.contract,
                    {},
                )

    def test_rejects_extra_packaged_file(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            archive = Path(temporary) / "extra.tar.gz"
            self.rewrite_archive(
                archive,
                extra=self.archive_member(
                    "usr/share/pleb-bound/unlisted.bin"
                ),
            )
            with self.assertRaisesRegex(ValueError, "allowlist mismatch"):
                VALIDATOR.validate_all(ROOT, CONTRACT_PATH, archive)

    def test_rejects_packaged_byte_drift(self) -> None:
        installed = (
            "usr/share/pleb-bound/audio/core/suburban/"
            "interface/cursor_move.wav"
        )
        with tempfile.TemporaryDirectory() as temporary:
            archive = Path(temporary) / "changed.tar.gz"
            self.rewrite_archive(
                archive,
                replace=(installed, b"changed"),
            )
            with self.assertRaisesRegex(ValueError, "differs from its checked"):
                VALIDATOR.validate_all(ROOT, CONTRACT_PATH, archive)


if __name__ == "__main__":
    unittest.main()
