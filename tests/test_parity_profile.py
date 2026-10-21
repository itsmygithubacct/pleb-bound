#!/usr/bin/env python3
"""Regression tests for the machine-readable parity evidence profile."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_parity", ROOT / "tools" / "validate_parity.py"
)
assert SPEC and SPEC.loader
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ParityProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.profile = json.loads(
            (ROOT / "packaging" / "full-parity.json").read_text()
        )
        cls.registry = json.loads(
            (ROOT / "content" / "stable_ids.json").read_text()
        )
        cls.campaign = json.loads(
            (ROOT / "content" / "campaign.json").read_text()
        )
        cls.cinematics = json.loads(
            (ROOT / "assets" / "graphics" / "cinematics" / "index.json")
            .read_text()
        )

    def test_production_profile_is_complete_and_deterministic(self) -> None:
        first = VALIDATOR.validate_all()
        second = VALIDATOR.validate_all()
        self.assertEqual(first, second)
        self.assertEqual(first["requirement_count"], 87)
        self.assertEqual(first["implementation_phase"], 7)
        self.assertEqual(
            first["status_counts"],
            {"DONE": 87, "PARTIAL": 0, "MISSING": 0},
        )
        self.assertEqual(first["evidence_links"], 1332)
        self.assertEqual(first["stable_id_counts"]["party"], 4)
        self.assertEqual(first["stable_id_counts"]["role_techniques"], 12)
        self.assertEqual(first["stable_id_counts"]["abilities"], 32)
        self.assertEqual(first["stable_id_counts"]["goods"], 80)
        self.assertEqual(first["stable_id_counts"]["conditions"], 11)
        self.assertEqual(first["stable_id_counts"]["milestones"], 8)
        self.assertEqual(first["stable_id_counts"]["campaign_flags"], 9)
        self.assertEqual(first["stable_id_counts"]["campaign_variables"], 4)
        self.assertEqual(first["stable_id_counts"]["campaign_programs"], 8)
        self.assertEqual(first["stable_id_counts"]["world_overlays"], 8)
        self.assertEqual(first["stable_id_counts"]["services"], 9)
        self.assertEqual(first["stable_id_counts"]["destinations"], 12)
        self.assertEqual(first["stable_id_counts"]["enemy_ai_profiles"], 6)
        self.assertEqual(first["stable_id_counts"]["enemies"], 60)
        self.assertEqual(
            first["stable_id_counts"]["battle_visual_profiles"], 24
        )
        self.assertEqual(first["stable_id_counts"]["encounter_groups"], 100)
        self.assertEqual(first["stable_id_counts"]["field_enemies"], 24)
        self.assertEqual(first["stable_id_counts"]["hazards"], 3)
        self.assertEqual(first["stable_id_counts"]["movement_modes"], 3)

    def test_final_usability_rows_are_closed_with_runtime_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        expected = {
            "PB-START-002": (
                "src/save_slots.c",
                "tests/fixtures/save-v21.hex",
                "tests/test_content_compiler.py",
            ),
            "PB-WORLD-012": (
                "src/render.c",
                "src/audio.c",
                "assets/graphics/manifest.json",
            ),
            "PB-ITEM-008": (
                "src/game.c",
                "src/input.c",
                "src/render.c",
            ),
        }
        for requirement_id, evidence in expected.items():
            requirement = requirements[requirement_id]
            self.assertEqual(requirement["status"], "DONE")
            for path in evidence:
                self.assertIn(path, requirement["evidence"])

    def test_save_slot_requirements_are_closed_with_runtime_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        for requirement_id in ("PB-START-001", "PB-SERVICE-003"):
            requirement = requirements[requirement_id]
            self.assertEqual(requirement["status"], "DONE")
            self.assertIn("src/save_slots.c", requirement["evidence"])
            self.assertIn("src/save_slots.h", requirement["evidence"])
            self.assertIn("tests/fixtures/save-v19.hex", requirement["evidence"])

    def test_campaign_profile_requirements_are_closed_with_local_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        for requirement_id in ("PB-PROD-009", "PB-PROD-010"):
            requirement = requirements[requirement_id]
            self.assertEqual(requirement["status"], "DONE")
            self.assertIn(
                "tools/validate_campaign_profiles.py",
                requirement["evidence"],
            )
            self.assertIn(
                "tests/test_campaign_profiles.py",
                requirement["evidence"],
            )

    def test_release_requirements_are_closed_with_blocking_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        for requirement_id in ("PB-PROD-006", "PB-PROD-013"):
            requirement = requirements[requirement_id]
            self.assertEqual(requirement["status"], "DONE")
            self.assertIn(
                "packaging/release-artifacts.json",
                requirement["evidence"],
            )
            self.assertIn(
                "tools/validate_release_artifacts.py",
                requirement["evidence"],
            )
            self.assertIn(
                "tests/test_release_artifacts.py",
                requirement["evidence"],
            )
            self.assertIn("Makefile", requirement["evidence"])

    def test_rolling_hp_timing_is_closed_with_blocking_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-BATTLE-003"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "src/game.c",
            "src/game.h",
            "src/main.c",
            "docs/STATE_MODEL.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_optional_timing_and_causal_logs_are_closed_with_replay_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        timing = requirements["PB-BATTLE-016"]
        self.assertEqual(timing["status"], "DONE")
        for path in (
            "src/accessibility.c",
            "src/accessibility.h",
            "src/game.c",
            "src/game.h",
            "src/input.c",
            "src/input.h",
            "src/main.c",
            "src/render.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, timing["evidence"])
        causal_log = requirements["PB-BATTLE-017"]
        self.assertEqual(causal_log["status"], "DONE")
        for path in (
            "src/game.c",
            "src/game.h",
            "src/main.c",
            "src/render.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, causal_log["evidence"])
        self.assertIn(
            "#define INPUT_REPLAY_TIMING_ALL UINT32_C(0xff)",
            (ROOT / "src" / "input.c").read_text(),
        )
        self.assertIn(
            "#define GAME_REPLAY_USABILITY_ALL UINT32_C(1023)",
            (ROOT / "tests" / "replay_internal.h").read_text(),
        )
        self.assertIn(
            "#define ACCESSIBILITY_SETTINGS_VERSION UINT32_C(2)",
            (ROOT / "src" / "accessibility.c").read_text(),
        )

    def test_field_actions_and_status_are_closed_with_blocking_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        for requirement_id in ("PB-WORLD-002", "PB-PARTY-008"):
            requirement = requirements[requirement_id]
            self.assertEqual(requirement["status"], "DONE")
            for path in (
                "src/game.c",
                "src/game.h",
                "src/main.c",
                "src/render.c",
                "docs/STATE_MODEL.md",
                "README.md",
                "Makefile",
            ):
                self.assertIn(path, requirement["evidence"])

    def test_object_roles_are_closed_with_blocking_evidence(self) -> None:
        requirement = next(
            item
            for item in self.profile["requirements"]
            if item["id"] == "PB-WORLD-007"
        )
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "Makefile",
            "content/campaign.json",
            "tools/compile_content.py",
            "tests/test_content_compiler.py",
            "src/content.c",
            "src/content.h",
            "src/game.c",
            "src/game.h",
            "src/main.c",
            "src/render.c",
            "docs/STATE_MODEL.md",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_destination_ui_is_closed_with_localization_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-WORLD-011"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "content/campaign.json",
            "src/game.c",
            "src/render.c",
            "content/locales/en-US.json",
            "tools/compile_localization.py",
            "tests/test_localization.py",
            "src/localization_replay.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_device_neutral_input_is_closed_with_blocking_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-007"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "src/input.c",
            "src/input.h",
            "src/main.c",
            "src/render.c",
            "src/save_slots.h",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_accessibility_matrix_is_closed_with_blocking_evidence(
        self,
    ) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-008"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "src/accessibility.c",
            "src/accessibility.h",
            "src/audio.c",
            "src/game.c",
            "src/game.h",
            "src/input.c",
            "src/input.h",
            "src/main.c",
            "src/render.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_audio_runtime_is_closed_with_blocking_evidence(self) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-005"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "assets/audio/runtime/showcase/manifest.json",
            "assets/audio/runtime/ambience/neighborhood/manifest.json",
            "src/audio.c",
            "src/game.h",
            "src/main.c",
            "src/profile.c",
            "tools/postprocess_music_loops.py",
            "tools/validate_runtime_audio.py",
            "packaging/release-artifacts.json",
            "tests/test_release_artifacts.py",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_render_performance_is_closed_with_blocking_evidence(self) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-004"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "assets/graphics/manifest.json",
            "src/render.c",
            "src/performance.c",
            "src/game.h",
            "src/main.c",
            "tests/test_render_noalloc.c",
            "@kilix-top-down/src/soft.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_render_evidence_honors_top_down_override(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            top_down_root = Path(directory)
            source = top_down_root / "src" / "soft.c"
            source.parent.mkdir()
            source.write_text("/* override evidence */\n", encoding="utf-8")
            VALIDATOR.validate_profile(
                self.profile, {"@kilix-top-down": top_down_root}
            )
            source.unlink()
            with self.assertRaisesRegex(
                ValueError,
                "PB-PROD-004 evidence does not exist",
            ):
                VALIDATOR.validate_profile(
                    self.profile, {"@kilix-top-down": top_down_root}
                )

    def test_localization_is_closed_with_blocking_evidence(self) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-011"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "content/locales/en-US.json",
            "tools/compile_localization.py",
            "tests/test_localization.py",
            "src/localization.c",
            "src/localization.h",
            "src/localization_replay.c",
            "src/render.c",
            "src/main.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_release_readiness_is_closed_with_blocking_evidence(self) -> None:
        requirements = {
            requirement["id"]: requirement
            for requirement in self.profile["requirements"]
        }
        requirement = requirements["PB-PROD-012"]
        self.assertEqual(requirement["status"], "DONE")
        for path in (
            "src/release.c",
            "src/release.h",
            "packaging/release-readiness.json",
            "packaging/release-artifacts.json",
            "tools/validate_release_readiness.py",
            "tests/test_release_readiness.py",
            "src/game.c",
            "src/main.c",
            "docs/STATE_MODEL.md",
            "README.md",
            "Makefile",
        ):
            self.assertIn(path, requirement["evidence"])

    def test_rejects_omitted_requirement(self) -> None:
        profile = deepcopy(self.profile)
        profile["requirements"].pop()
        with self.assertRaisesRegex(ValueError, "omits PB-PROD-013"):
            VALIDATOR.validate_profile(profile)

    def test_rejects_claim_without_evidence(self) -> None:
        profile = deepcopy(self.profile)
        profile["requirements"][0]["evidence"] = []
        with self.assertRaisesRegex(ValueError, "needs evidence"):
            VALIDATOR.validate_profile(profile)

    def test_rejects_untracked_runtime_id(self) -> None:
        registry = deepcopy(self.registry)
        registry["abilities"].pop()
        with self.assertRaisesRegex(ValueError, "do not match campaign psi"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_runtime_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["abilities"][0], registry["abilities"][1] = (
            registry["abilities"][1], registry["abilities"][0]
        )
        with self.assertRaisesRegex(ValueError, "do not match campaign psi"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_role_technique_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["role_techniques"][0], registry["role_techniques"][1] = (
            registry["role_techniques"][1],
            registry["role_techniques"][0],
        )
        with self.assertRaisesRegex(ValueError, "role-technique stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_condition_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["conditions"][1], registry["conditions"][2] = (
            registry["conditions"][2], registry["conditions"][1]
        )
        with self.assertRaisesRegex(ValueError, "condition stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_core_party(self) -> None:
        registry = deepcopy(self.registry)
        registry["party"][0], registry["party"][1] = (
            registry["party"][1], registry["party"][0]
        )
        with self.assertRaisesRegex(ValueError, "preserve.*order"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_member_data_outside_stable_party_order(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["members"][0], campaign["members"][1] = (
            campaign["members"][1], campaign["members"][0]
        )
        with self.assertRaisesRegex(ValueError, "campaign member ids"):
            VALIDATOR.validate_registry(
                self.registry, campaign, self.cinematics
            )

    def test_rejects_reordered_field_actor_slots(self) -> None:
        registry = deepcopy(self.registry)
        registry["field_enemies"][0], registry["field_enemies"][1] = (
            registry["field_enemies"][1],
            registry["field_enemies"][0],
        )
        with self.assertRaisesRegex(ValueError, "field-enemy stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_enemy_ai_profiles(self) -> None:
        registry = deepcopy(self.registry)
        registry["enemy_ai_profiles"][0], registry["enemy_ai_profiles"][1] = (
            registry["enemy_ai_profiles"][1],
            registry["enemy_ai_profiles"][0],
        )
        with self.assertRaisesRegex(ValueError, "enemy-AI stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_enemy_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["enemies"][0], registry["enemies"][1] = (
            registry["enemies"][1],
            registry["enemies"][0],
        )
        with self.assertRaisesRegex(ValueError, "enemy stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_encounter_group_ids(self) -> None:
        registry = deepcopy(self.registry)
        (
            registry["encounter_groups"][0],
            registry["encounter_groups"][1],
        ) = (
            registry["encounter_groups"][1],
            registry["encounter_groups"][0],
        )
        with self.assertRaisesRegex(ValueError, "encounter-group stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_battle_visual_profile_ids(self) -> None:
        registry = deepcopy(self.registry)
        (
            registry["battle_visual_profiles"][0],
            registry["battle_visual_profiles"][1],
        ) = (
            registry["battle_visual_profiles"][1],
            registry["battle_visual_profiles"][0],
        )
        with self.assertRaisesRegex(ValueError, "battle-visual stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_hazard_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["hazards"][0], registry["hazards"][1] = (
            registry["hazards"][1],
            registry["hazards"][0],
        )
        with self.assertRaisesRegex(ValueError, "hazard stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )

    def test_rejects_reordered_movement_mode_ids(self) -> None:
        registry = deepcopy(self.registry)
        registry["movement_modes"][0], registry["movement_modes"][1] = (
            registry["movement_modes"][1],
            registry["movement_modes"][0],
        )
        with self.assertRaisesRegex(ValueError, "movement-mode stable ids"):
            VALIDATOR.validate_registry(
                registry, self.campaign, self.cinematics
            )


if __name__ == "__main__":
    unittest.main()
