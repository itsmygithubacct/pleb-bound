#!/usr/bin/env python3
"""Regression tests for local deterministic campaign telemetry."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_campaign_profiles",
    ROOT / "tools" / "validate_campaign_profiles.py",
)
assert SPEC and SPEC.loader
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class CampaignProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.report = json.loads(
            (
                ROOT / "build" / "campaign-profile-report.json"
            ).read_text(encoding="utf-8")
        )

    def test_report_is_complete_and_deterministic(self) -> None:
        first = VALIDATOR.validate_report(deepcopy(self.report))
        second = VALIDATOR.validate_report(deepcopy(self.report))
        self.assertEqual(first, second)
        self.assertEqual(first["schema_version"], 1)
        self.assertEqual(first["category_count"], 7)
        self.assertEqual(first["profile_count"], 4)
        self.assertEqual(first["report_hash"], "0f5da70d")
        self.assertEqual(first["totals"]["encounters"], 26)
        self.assertEqual(first["totals"]["rolling_rescues"], 2)
        self.assertEqual(first["totals"]["pp_spent"], 10)
        self.assertEqual(first["totals"]["goods_used"], 3)
        self.assertEqual(first["totals"]["surrenders"], 8)
        self.assertEqual(first["totals"]["forceful_victories"], 17)
        self.assertEqual(first["totals"]["inventory_rejections"], 4)
        self.assertEqual(first["totals"]["defeats"], 1)
        self.assertEqual(first["totals"]["optional_stories"], 28)
        self.assertEqual(first["totals"]["optional_bosses"], 10)
        self.assertEqual(first["totals"]["save_roundtrips"], 4)

    def test_rejects_network_collection(self) -> None:
        report = deepcopy(self.report)
        report["privacy"]["network"] = True
        with self.assertRaisesRegex(ValueError, "privacy boundary"):
            VALIDATOR.validate_report(report)

    def test_rejects_identifier_field(self) -> None:
        report = deepcopy(self.report)
        report["profiles"][0]["player_name"] = "Pip"
        with self.assertRaisesRegex(ValueError, "keys do not match"):
            VALIDATOR.validate_report(report)

    def test_rejects_variable_seed(self) -> None:
        report = deepcopy(self.report)
        report["profiles"][1]["seed"] += 1
        with self.assertRaisesRegex(ValueError, "fixed seed"):
            VALIDATOR.validate_report(report)

    def test_rejects_incomplete_route(self) -> None:
        report = deepcopy(self.report)
        report["profiles"][3]["completed"] = False
        with self.assertRaisesRegex(ValueError, "did not reach the ending"):
            VALIDATOR.validate_report(report)

    def test_rejects_missing_category(self) -> None:
        report = deepcopy(self.report)
        report["categories"].pop()
        with self.assertRaisesRegex(ValueError, "categories"):
            VALIDATOR.validate_report(report)

    def test_rejects_nonaggregate_value(self) -> None:
        report = deepcopy(self.report)
        report["profiles"][0]["resources"]["pp_spent"] = "five"
        with self.assertRaisesRegex(ValueError, "nonnegative integer"):
            VALIDATOR.validate_report(report)


if __name__ == "__main__":
    unittest.main()
