#!/usr/bin/env python3
"""Regression tests for the release-readiness package validator."""

from copy import deepcopy
import importlib.util
import io
import json
from pathlib import Path
import struct
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_release_readiness",
    ROOT / "tools" / "validate_release_readiness.py",
)
assert SPEC and SPEC.loader
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ReleaseReadinessValidatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.contract = json.loads(
            (ROOT / "packaging" / "release-readiness.json").read_text(
                encoding="utf-8"
            )
        )

    def test_checked_contract_is_valid(self) -> None:
        VALIDATOR.validate_contract(deepcopy(self.contract))

    def test_soak_duration_must_equal_24_hours(self) -> None:
        mutated = deepcopy(self.contract)
        mutated["runtime"]["soak_updates"] -= 1
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.validate_contract(mutated)

    def test_dynamic_dependencies_are_a_sorted_allowlist(self) -> None:
        mutated = deepcopy(self.contract)
        mutated["platform"]["dynamic_dependencies"].append("libc.so.6")
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.validate_contract(mutated)

    def test_all_hardening_requirements_are_mandatory(self) -> None:
        for key in (
            "require_pie",
            "require_relro",
            "require_non_executable_stack",
        ):
            with self.subTest(key=key):
                mutated = deepcopy(self.contract)
                mutated["platform"][key] = False
                with self.assertRaises(VALIDATOR.ValidationError):
                    VALIDATOR.validate_contract(mutated)

    def test_clean_install_command_coverage_is_exact(self) -> None:
        mutated = deepcopy(self.contract)
        mutated["runtime"]["clean_install_commands"].pop()
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.validate_contract(mutated)

    def test_unknown_command_placeholder_is_rejected(self) -> None:
        mutated = deepcopy(self.contract)
        mutated["runtime"]["clean_install_commands"][-1]["arguments"][-1] = (
            "{workspace}"
        )
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.validate_contract(mutated)

    def test_elf_header_parser_accepts_only_x86_64_pie(self) -> None:
        header = bytearray(64)
        header[:4] = b"\x7fELF"
        header[4:8] = bytes((2, 1, 1, 0))
        struct.pack_into("<HH", header, 16, 3, 62)
        parsed = VALIDATOR.parse_elf_header(bytes(header))
        self.assertEqual(parsed["machine"], "x86_64")
        mutated = bytearray(header)
        struct.pack_into("<H", mutated, 16, 2)
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.parse_elf_header(bytes(mutated))

    def test_readelf_parser_checks_dependencies_and_hardening(self) -> None:
        output = """
 [Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]
 GNU_STACK 0x000000 0x0 0x0 0x0 0x0 RW 0x10
 GNU_RELRO 0x000100 0x0 0x0 0x10 0x10 R 0x1
 0x1 (NEEDED) Shared library: [libz.so.1]
 0x1 (NEEDED) Shared library: [libm.so.6]
 0x1 (NEEDED) Shared library: [libc.so.6]
 0x6ffffffb (FLAGS_1) Flags: PIE
"""
        parsed = VALIDATOR.parse_readelf(
            output, self.contract["platform"]
        )
        self.assertTrue(parsed["pie"])
        for flags in ("NOW PIE", "PIE NOW"):
            with self.subTest(flags=flags):
                result = VALIDATOR.parse_readelf(
                    output.replace("Flags: PIE", "Flags: " + flags),
                    self.contract["platform"],
                )
                self.assertTrue(result["pie"])
        for flags in ("NOW", "PIE_OTHER", "NOW\n Flags: PIE"):
            with self.subTest(flags=flags), self.assertRaisesRegex(
                VALIDATOR.ValidationError, "PIE dynamic flag"
            ):
                VALIDATOR.parse_readelf(
                    output.replace("Flags: PIE", "Flags: " + flags),
                    self.contract["platform"],
                )
        with self.assertRaises(VALIDATOR.ValidationError):
            VALIDATOR.parse_readelf(
                output.replace(" RW 0x10", " RWE 0x10"),
                self.contract["platform"],
            )

    def test_runtime_log_requires_exact_ascii_records(self) -> None:
        valid = (
            b"PLEB1 seq=1 event=start result=ok code=0 "
            b"content=f415b322 save=22\n"
            b"PLEB1 seq=2 event=stop result=ok code=36000 "
            b"content=f415b322 save=22\n"
        )
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "runtime.log"
            path.write_bytes(valid)
            self.assertEqual(
                VALIDATOR.validate_runtime_log(path, 16 * 1024), 2
            )
            path.write_bytes(valid.replace(b"seq=2", b"seq=3"))
            with self.assertRaises(VALIDATOR.ValidationError):
                VALIDATOR.validate_runtime_log(path, 16 * 1024)

    def test_structural_timing_does_not_change_report_output_hash(self) -> None:
        first = (
            "PASS render-performance frames=184 average-us=12001 "
            "p95-us=17002 worst-us=28003 timing=structural hash=d4013f93\n"
        )
        second = (
            "PASS render-performance frames=184 average-us=13004 "
            "p95-us=18005 worst-us=29006 timing=structural hash=d4013f93\n"
        )
        self.assertEqual(
            VALIDATOR.normalized_command_output(first),
            VALIDATOR.normalized_command_output(second),
        )

    def test_archive_links_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            archive = root / "unsafe.tar.gz"
            with tarfile.open(archive, "w:gz") as output:
                link = tarfile.TarInfo("./usr/bin/pleb-bound")
                link.type = tarfile.SYMTYPE
                link.linkname = "/bin/true"
                output.addfile(link, io.BytesIO())
            destination = root / "install"
            destination.mkdir()
            with self.assertRaises(VALIDATOR.ValidationError):
                VALIDATOR.extract_archive(archive, destination)


if __name__ == "__main__":
    unittest.main()
