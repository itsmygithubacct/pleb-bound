#!/usr/bin/env python3
"""Regression tests for the honest production-scale dashboard."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_production_scale",
    ROOT / "tools" / "validate_production_scale.py",
)
assert SPEC and SPEC.loader
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ProductionScaleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.campaign = json.loads(
            (ROOT / "content" / "campaign.json").read_text()
        )
        cls.targets = json.loads(
            (ROOT / "packaging" / "production-scale.json").read_text()
        )

    def test_production_report_is_deterministic_and_honest(self) -> None:
        first = VALIDATOR.validate_all()
        second = VALIDATOR.validate_all()
        self.assertEqual(first, second)
        self.assertTrue(first["complete"])
        self.assertEqual(first["counts"]["core_party_members"], 4)
        self.assertEqual(first["counts"]["major_regions"], 12)
        self.assertEqual(
            first["counts"]["reusable_public_interiors"], 30
        )
        self.assertEqual(first["counts"]["major_milestones"], 8)
        self.assertEqual(first["counts"]["enemy_role_families"], 15)
        self.assertEqual(first["counts"]["enemy_records"], 60)
        self.assertEqual(first["counts"]["bosses_setpieces"], 12)
        self.assertEqual(first["counts"]["encounter_groups"], 100)
        self.assertEqual(first["counts"]["goods"], 80)
        self.assertEqual(first["counts"]["equipment"], 48)
        self.assertEqual(first["counts"]["ability_records"], 32)
        self.assertEqual(
            first["counts"]["stores_service_inventories"], 25
        )
        self.assertEqual(
            first["counts"]["npc_object_interactions"], 300
        )
        self.assertEqual(first["counts"]["optional_side_stories"], 20)
        self.assertEqual(first["counts"]["regional_callbacks"], 12)
        self.assertEqual(first["counts"]["battle_visual_profiles"], 24)
        self.assertTrue(all(value == 0 for value in first["deficits"].values()))
        self.assertEqual(first["deficits"]["major_regions"], 0)
        self.assertEqual(
            first["deficits"]["reusable_public_interiors"], 0
        )
        self.assertEqual(
            first["deficits"]["npc_object_interactions"], 0
        )
        self.assertEqual(first["deficits"]["ability_records"], 0)
        self.assertEqual(first["deficits"]["goods"], 0)
        self.assertEqual(first["deficits"]["equipment"], 0)
        self.assertEqual(
            first["deficits"]["stores_service_inventories"], 0
        )
        self.assertEqual(first["deficits"]["optional_side_stories"], 0)
        self.assertEqual(first["deficits"]["regional_callbacks"], 0)
        self.assertEqual(
            set(first["coverage"]["area_kinds"]),
            VALIDATOR.AREA_KINDS,
        )
        self.assertEqual(
            set(first["coverage"]["environment_profiles"]),
            VALIDATOR.ENVIRONMENTS,
        )
        self.assertEqual(
            set(first["coverage"]["battle_visual_environments"]),
            VALIDATOR.ENVIRONMENTS,
        )
        self.assertEqual(
            set(first["coverage"]["battle_visual_motifs"]),
            VALIDATOR.BATTLE_MOTIFS,
        )
        self.assertEqual(
            len(first["coverage"]["battle_visual_profiles"]), 24
        )
        self.assertEqual(
            set(first["coverage"]["enemy_ai_actions"]),
            set(VALIDATOR.ENEMY_ACTION_WEIGHTS),
        )
        self.assertEqual(
            set(first["coverage"]["enemy_target_policies"]),
            VALIDATOR.ENEMY_TARGET_POLICIES,
        )
        self.assertEqual(
            set(first["coverage"]["enemy_defeat_effects"]),
            VALIDATOR.ENEMY_DEFEAT_EFFECTS,
        )
        self.assertEqual(len(first["coverage"]["enemy_ai_profiles"]), 6)
        self.assertEqual(len(first["coverage"]["reinforcement_groups"]), 29)
        self.assertEqual(first["coverage"]["field_actor_count"], 24)
        self.assertEqual(
            len(first["coverage"]["visible_encounter_groups"]), 89
        )
        self.assertEqual(
            first["coverage"]["callback_regions"], list(range(12))
        )
        self.assertEqual(
            first["coverage"]["service_regions"], list(range(12))
        )
        self.assertEqual(first["coverage"]["store_count"], 11)
        self.assertEqual(first["coverage"]["sellable_good_count"], 78)
        self.assertEqual(first["coverage"]["stocked_good_count"], 78)
        self.assertEqual(
            set(first["coverage"]["public_interior_roles"]),
            {"shop", "save", "recovery", "storage", "hint", "story"},
        )

    def test_rejects_reordered_target_contract(self) -> None:
        targets = deepcopy(self.targets)
        targets["targets"][0], targets["targets"][1] = (
            targets["targets"][1],
            targets["targets"][0],
        )
        with self.assertRaisesRegex(ValueError, "contract order"):
            VALIDATOR.validate_targets(targets)

    def test_removed_region_becomes_a_visible_deficit(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["areas"].pop(11)
        counts, _ = VALIDATOR.count_campaign(campaign)
        minimums = VALIDATOR.validate_targets(self.targets)
        self.assertEqual(
            minimums["major_regions"] - counts["major_regions"], 1
        )

    def test_rejects_unknown_area_profile(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["areas"][0]["kind"] = "orbital"
        with self.assertRaisesRegex(ValueError, "unknown area"):
            VALIDATOR.count_campaign(campaign)


if __name__ == "__main__":
    unittest.main()
