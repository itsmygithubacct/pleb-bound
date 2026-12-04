#!/usr/bin/env python3
"""Regression and mutation tests for the localization catalog."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "compile_localization",
    ROOT / "tools" / "compile_localization.py",
)
assert SPEC and SPEC.loader
LOCALIZATION = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(LOCALIZATION)


class LocalizationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.catalog = json.loads(
            (ROOT / "content" / "locales" / "en-US.json").read_text(
                encoding="utf-8"
            )
        )
        cls.expected = LOCALIZATION.expected_catalog()

    def test_catalog_is_complete_deterministic_and_sorted(self) -> None:
        LOCALIZATION.validate_catalog(self.catalog, self.expected)
        self.assertEqual(
            LOCALIZATION.expected_catalog(),
            LOCALIZATION.expected_catalog(),
        )
        self.assertEqual(len(self.catalog["formats"]), 3)
        self.assertEqual(len(self.catalog["strings"]), 3660)
        domains: dict[str, int] = {}
        for entry in self.catalog["strings"]:
            domains[entry["domain"]] = (
                domains.get(entry["domain"], 0) + 1
            )
        self.assertEqual(
            domains,
            {
                "accessibility": 26,
                "content": 482,
                "dialogue": 689,
                "runtime": 2463,
            },
        )
        header = LOCALIZATION.emit_header(self.catalog)
        self.assertEqual(
            header, LOCALIZATION.emit_header(self.catalog)
        )
        ids = [
            entry["id"]
            for entry in (
                self.catalog["formats"] + self.catalog["strings"]
            )
        ]
        positions = [header.index(f'"{text_id}"') for text_id in ids]
        expected_positions = sorted(positions)
        sorted_ids = sorted(ids)
        self.assertEqual(
            [ids[positions.index(position)] for position in expected_positions],
            sorted_ids,
        )

    def test_pseudolocale_is_ascii_and_expands_vowels(self) -> None:
        pseudo = LOCALIZATION.pseudo_text("Maple Loop")
        self.assertEqual(pseudo, "[!! Maaplee Loooop !!]")
        self.assertTrue(all(32 <= ord(char) <= 126 for char in pseudo))

    def test_runtime_ids_survive_source_splits_and_duplicate_literals(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            original = root / "game.c"
            first = root / "battle.c"
            second = root / "world.c"
            original.write_text('const char *a = "Battle";\n'
                                'const char *b = "World";\n')
            first.write_text('#include "private.h"\n'
                             'const char *a = "Battle";\n')
            second.write_text('const char *b = "World";\n'
                              'const char *shared = "Battle";\n')
            expected = LOCALIZATION.runtime_entries((original,))
            split = LOCALIZATION.runtime_entries(
                (first, second), namespace="game",
            )
            self.assertEqual(split, expected)
            self.assertEqual(
                LOCALIZATION.runtime_entries(
                    (second, first), namespace="game",
                ),
                expected,
            )

    def test_rejects_missing_stable_string(self) -> None:
        catalog = deepcopy(self.catalog)
        catalog["strings"].pop()
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "missing stable strings",
        ):
            LOCALIZATION.validate_catalog(catalog, self.expected)

    def test_rejects_stale_stable_string(self) -> None:
        catalog = deepcopy(self.catalog)
        extra = deepcopy(catalog["strings"][-1])
        extra["id"] = "runtime.stale.deadbeef"
        catalog["strings"].append(extra)
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "stale stable strings",
        ):
            LOCALIZATION.validate_catalog(catalog, self.expected)

    def test_rejects_source_or_layout_drift(self) -> None:
        catalog = deepcopy(self.catalog)
        catalog["strings"][0]["text"] += " drift"
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "text or layout metadata drifted",
        ):
            LOCALIZATION.validate_catalog(catalog, self.expected)

    def test_rejects_duplicate_stable_id(self) -> None:
        catalog = deepcopy(self.catalog)
        duplicate = deepcopy(catalog["strings"][0])
        catalog["strings"].append(duplicate)
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "duplicate stable text id",
        ):
            LOCALIZATION.validate_catalog(catalog, catalog)

    def test_rejects_unsupported_glyph(self) -> None:
        catalog = deepcopy(self.catalog)
        catalog["strings"][0]["text"] += "\N{SNOWMAN}"
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "unsupported glyph",
        ):
            LOCALIZATION.validate_catalog(catalog, catalog)

    def test_rejects_invalid_layout_contract(self) -> None:
        catalog = deepcopy(self.catalog)
        catalog["strings"][0]["columns"] = 0
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "invalid layout metadata",
        ):
            LOCALIZATION.validate_catalog(catalog, catalog)

    def test_rejects_pseudolocale_layout_overflow(self) -> None:
        catalog = deepcopy(self.catalog)
        catalog["strings"][0]["columns"] = 1
        catalog["strings"][0]["lines"] = 1
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "layout contract",
        ):
            LOCALIZATION.validate_catalog(catalog, catalog)

    def test_rejects_placeholder_metadata_mismatch(self) -> None:
        entry = deepcopy(self.catalog["formats"][0])
        entry["variables"].pop("description")
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "variables differ",
        ):
            LOCALIZATION.parse_format(entry)

    def test_rejects_invalid_plural_syntax(self) -> None:
        entry = deepcopy(self.catalog["formats"][0])
        entry["text"] = (
            "CHANGES IN {count} {count|single:STEP|other:STEPS} "
            "// {description}"
        )
        with self.assertRaisesRegex(
            LOCALIZATION.LocalizationError,
            "invalid plural syntax",
        ):
            LOCALIZATION.parse_format(entry)


if __name__ == "__main__":
    unittest.main()
