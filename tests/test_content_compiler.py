#!/usr/bin/env python3
"""Regression tests for the game-local authored campaign schema."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "compile_content", ROOT / "tools" / "compile_content.py"
)
assert SPEC and SPEC.loader
COMPILER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(COMPILER)


class CampaignCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = (ROOT / "content" / "campaign.json").read_bytes()
        cls.data = json.loads(cls.source)

    def test_production_campaign_is_valid_and_deterministic(self) -> None:
        first = COMPILER.emit(COMPILER.validate(deepcopy(self.data)), self.source)
        second = COMPILER.emit(COMPILER.validate(deepcopy(self.data)), self.source)
        self.assertEqual(first, second)
        self.assertIn("const pleb_progression_def PLEB_PROGRESSION", first)
        self.assertIn("const pleb_member_def PLEB_MEMBERS[]", first)
        self.assertIn(
            "const pleb_role_technique_def PLEB_ROLE_TECHNIQUES[]",
            first,
        )
        self.assertIn(
            "const size_t PLEB_ROLE_TECHNIQUE_DATA_COUNT = 12u",
            first,
        )
        self.assertIn(
            ".effect = PLEB_ROLE_EFFECT_COURTESY_BEEPER", first
        )
        self.assertIn("const pleb_condition_def PLEB_CONDITIONS[]", first)
        self.assertIn("const size_t PLEB_CONDITION_DATA_COUNT = 11u", first)
        self.assertIn(".effect = PLEB_CONDITION_EFFECT_CONTROL", first)
        self.assertIn(".effect = PLEB_HAZARD_DAMAGE_CONDITION", first)
        self.assertIn(".unconscious_xp_percent = 50", first)
        self.assertIn(".catch_up_xp_percent = 150", first)
        self.assertIn('.id = "pip", .name = "PIP"', first)
        self.assertIn("const pleb_area_def PLEB_AREAS[]", first)
        self.assertIn("const size_t PLEB_AREA_COUNT = 39u", first)
        self.assertIn(".width = 40, .height = 24", first)
        self.assertIn(".width = 20, .height = 12", first)
        self.assertIn(".region = 11, .major_region = true", first)
        self.assertIn(".public_interior = true", first)
        self.assertIn(".fast_travel = false", first)
        self.assertIn(".kind = PLEB_AREA_ROAD", first)
        self.assertIn(
            ".environment = PLEB_ENVIRONMENT_UNCANNY", first
        )
        self.assertIn("const pleb_field_enemy_def PLEB_FIELD_ENEMIES[]", first)
        self.assertIn(
            "const pleb_movement_mode_def PLEB_MOVEMENT_MODES[]", first
        )
        self.assertIn(
            "const size_t PLEB_MOVEMENT_MODE_DATA_COUNT = 3u", first
        )
        self.assertIn("const pleb_hazard_def PLEB_HAZARDS[]", first)
        self.assertIn("const size_t PLEB_HAZARD_COUNT = 3u", first)
        self.assertIn(".kind = PLEB_ITEM_HEAD", first)
        self.assertIn(
            ".family = PLEB_ITEM_FAMILY_MODIFIER", first
        )
        self.assertIn("PLEB_ITEM_DELIVERY_RESTRICTED", first)
        self.assertIn("const size_t PLEB_ITEM_COUNT = 80u", first)
        self.assertIn("const size_t PLEB_OBJECT_COUNT = 331u", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_TALK", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_CHECK", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_ITEM_USE", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_CONDITIONAL", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_MOVEMENT", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_CONTAINER", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_DOOR", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_SWITCH", first)
        self.assertIn(".roles = PLEB_OBJECT_ROLE_SEQUENCE", first)
        self.assertIn(".transform_steps = 6", first)
        self.assertIn(".repair_threshold = 12", first)
        self.assertIn(".script = PLEB_SCRIPT_REST", first)
        self.assertIn(".service = PLEB_SERVICE_STORE", first)
        self.assertIn(".buy_price = 8, .sell_price = 4", first)
        self.assertIn(".hint_count = 4", first)
        self.assertIn(".eligible_members = UINT32_C(0x0000000c)", first)
        self.assertIn(".icon_row = 2, .icon_column = 5", first)
        self.assertIn(
            "const pleb_enemy_ai_def PLEB_ENEMY_AI_PROFILES[]",
            first,
        )
        self.assertIn(
            "const size_t PLEB_ENEMY_AI_PROFILE_COUNT = 6u", first
        )
        self.assertIn(".target = PLEB_ENEMY_TARGET_HIGHEST_PP", first)
        self.assertIn(".defeat_effect = PLEB_ENEMY_DEFEAT_FORTIFY", first)
        self.assertIn("const size_t PLEB_ENEMY_COUNT = 60u", first)
        self.assertIn(
            "const pleb_battle_visual_def PLEB_BATTLE_VISUALS[]",
            first,
        )
        self.assertIn(
            "const size_t PLEB_BATTLE_VISUAL_COUNT = 24u", first
        )
        self.assertIn(".motif = PLEB_BATTLE_MOTIF_SIGNAL", first)
        self.assertIn("const size_t PLEB_GROUP_COUNT = 100u", first)
        self.assertIn(".reinforcement_enemy = 5", first)
        self.assertIn('.join_family = "neighborhood"', first)
        self.assertIn(".groups = {0, 24, 25, 26}", first)
        self.assertIn(".status_critical = true", first)
        self.assertIn("const size_t PLEB_PSI_COUNT = 32u", first)
        self.assertIn(".category = PLEB_POWER_TELEPORT", first)
        self.assertIn('.family = "curb_pulse", .tier = 4', first)
        self.assertIn(".contexts = PLEB_POWER_FIELD_USE", first)
        self.assertIn(".unlock_stage = 4", first)
        self.assertIn(
            "const pleb_campaign_milestone_def "
            "PLEB_CAMPAIGN_MILESTONES[]",
            first,
        )
        self.assertIn(
            "const pleb_campaign_program_def PLEB_CAMPAIGN_PROGRAMS[]",
            first,
        )
        self.assertIn(
            "const pleb_campaign_overlay_def PLEB_CAMPAIGN_OVERLAYS[]",
            first,
        )
        self.assertIn(".opcode = PLEB_CAMPAIGN_BATTLE", first)
        self.assertIn("const size_t PLEB_CAMPAIGN_MILESTONE_COUNT = 8u", first)

    def test_rejects_area_larger_than_runtime_grid(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["map"] = [
            row + "#" for row in data["areas"][0]["map"]
        ]
        with self.assertRaisesRegex(
            ValueError, "between 20 and 40 columns"
        ):
            COMPILER.validate(data)

        data = deepcopy(self.data)
        data["areas"][0]["map"].append("#" * 40)
        with self.assertRaisesRegex(
            ValueError, "between 12 and 24 rows"
        ):
            COMPILER.validate(data)

    def test_rejects_missing_object_role_fixture(self) -> None:
        data = deepcopy(self.data)
        sequence = next(
            obj for obj in data["objects"]
            if obj.get("roles") == ["sequence"]
        )
        del sequence["roles"]
        with self.assertRaisesRegex(
            ValueError, "fixture for every object role"
        ):
            COMPILER.validate(data)

    def test_rejects_unknown_object_role(self) -> None:
        data = deepcopy(self.data)
        talk = next(
            obj for obj in data["objects"]
            if obj.get("roles") == ["talk"]
        )
        talk["roles"] = ["monologue"]
        with self.assertRaisesRegex(ValueError, "invalid object role"):
            COMPILER.validate(data)

    def test_rejects_dangling_object_condition(self) -> None:
        data = deepcopy(self.data)
        conditional = next(
            obj for obj in data["objects"]
            if obj.get("roles") == ["conditional"]
        )
        conditional["condition_flag"] = 63
        with self.assertRaisesRegex(
            ValueError, "does not reference an authored object state"
        ):
            COMPILER.validate(data)

    def test_rejects_shared_object_movement_destination(self) -> None:
        data = deepcopy(self.data)
        second = next(
            obj for obj in data["objects"]
            if obj["id"] == "moon_boiler_office_gauge"
        )
        second["roles"] = ["movement"]
        second["flag"] = 47
        second["move_position"] = [6, 5]
        with self.assertRaisesRegex(
            ValueError, "move_position is already occupied"
        ):
            COMPILER.validate(data)

    def test_rejects_unknown_object_use_item(self) -> None:
        data = deepcopy(self.data)
        item_object = next(
            obj for obj in data["objects"]
            if obj.get("roles") == ["item_use"]
        )
        item_object["use_item"] = "missing_token"
        with self.assertRaisesRegex(
            ValueError, "item_use role needs a known item"
        ):
            COMPILER.validate(data)

    def test_rejects_fast_travel_interior_instance(self) -> None:
        data = deepcopy(self.data)
        data["areas"][12]["fast_travel"] = True
        with self.assertRaisesRegex(
            ValueError, "reusable interior metadata"
        ):
            COMPILER.validate(data)

    def test_rejects_interior_without_reciprocal_door(self) -> None:
        data = deepcopy(self.data)
        entry = next(
            obj for obj in data["objects"]
            if obj["id"] == "maple_mailroom_door"
        )
        entry["target"] = [13, 2, 9]
        with self.assertRaisesRegex(
            ValueError, "maple_mailroom needs one regional entrance"
        ):
            COMPILER.validate(data)

    def test_rejects_campaign_milestone_cycle(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["milestones"][0]["prerequisites"] = [
            "listening_vote"
        ]
        with self.assertRaisesRegex(ValueError, "contain a cycle"):
            COMPILER.validate(data)

    def test_rejects_unknown_campaign_opcode(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["programs"][0]["instructions"][0]["op"] = "warp"
        with self.assertRaisesRegex(ValueError, "unknown opcode"):
            COMPILER.validate(data)

    def test_rejects_skippable_campaign_battle(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["programs"][4]["skippable"] = True
        with self.assertRaisesRegex(ValueError, "cannot be skippable"):
            COMPILER.validate(data)

    def test_rejects_campaign_program_without_final_end(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["programs"][0]["instructions"].pop()
        with self.assertRaisesRegex(ValueError, "one final end"):
            COMPILER.validate(data)

    def test_rejects_campaign_program_milestone_mismatch(self) -> None:
        data = deepcopy(self.data)
        milestone = next(
            operation
            for operation in
            data["campaign"]["programs"][0]["instructions"]
            if operation["op"] == "milestone"
        )
        milestone["id"] = "raincheck_ledger"
        with self.assertRaisesRegex(ValueError, "matching milestone"):
            COMPILER.validate(data)

    def test_rejects_early_campaign_completion(self) -> None:
        data = deepcopy(self.data)
        instructions = data["campaign"]["programs"][-1]["instructions"]
        completion = instructions.pop(-2)
        instructions.insert(1, completion)
        with self.assertRaisesRegex(ValueError, "follow the final milestone"):
            COMPILER.validate(data)

    def test_rejects_unknown_campaign_cinematic(self) -> None:
        data = deepcopy(self.data)
        cinematic = next(
            operation
            for operation in
            data["campaign"]["programs"][0]["instructions"]
            if operation["op"] == "cinematic"
        )
        cinematic["id"] = "cin_missing"
        with self.assertRaisesRegex(ValueError, "id is unknown"):
            COMPILER.validate(data)

    def test_rejects_campaign_overlay_base_mismatch(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["overlays"][0]["base_tile"] = "."
        with self.assertRaisesRegex(ValueError, "does not match"):
            COMPILER.validate(data)

    def test_rejects_simultaneous_campaign_overlays(self) -> None:
        data = deepcopy(self.data)
        data["campaign"]["overlays"][0]["forbids"] = []
        with self.assertRaisesRegex(ValueError, "overlaps another"):
            COMPILER.validate(data)

    def test_rejects_reordered_party_member_data(self) -> None:
        data = deepcopy(self.data)
        data["members"][0], data["members"][1] = (
            data["members"][1], data["members"][0]
        )
        with self.assertRaisesRegex(ValueError, "stable core order"):
            COMPILER.validate(data)

    def test_rejects_reordered_role_techniques(self) -> None:
        data = deepcopy(self.data)
        data["role_techniques"][0], data["role_techniques"][1] = (
            data["role_techniques"][1],
            data["role_techniques"][0],
        )
        with self.assertRaisesRegex(ValueError, "owner-major"):
            COMPILER.validate(data)

    def test_rejects_role_target_mismatch(self) -> None:
        data = deepcopy(self.data)
        data["role_techniques"][4]["target"] = "one_ally"
        with self.assertRaisesRegex(ValueError, "incompatible"):
            COMPILER.validate(data)

    def test_rejects_role_unlock_regression(self) -> None:
        data = deepcopy(self.data)
        data["role_techniques"][2]["unlock_bond"] = 1
        with self.assertRaisesRegex(ValueError, "unlock progression"):
            COMPILER.validate(data)

    def test_rejects_missing_role_gadget_gate(self) -> None:
        data = deepcopy(self.data)
        data["role_techniques"][11]["required_item"] = None
        with self.assertRaisesRegex(ValueError, "repaired courtesy"):
            COMPILER.validate(data)

    def test_rejects_missing_core_stat_curve(self) -> None:
        data = deepcopy(self.data)
        del data["members"][0]["stats"]["nerve"]
        with self.assertRaisesRegex(ValueError, "every core stat"):
            COMPILER.validate(data)

    def test_rejects_invalid_growth_bend(self) -> None:
        data = deepcopy(self.data)
        data["members"][0]["stats"]["speed"]["bend"] = 51
        with self.assertRaisesRegex(ValueError, "bend must be between"):
            COMPILER.validate(data)

    def test_rejects_same_level_stat_clone(self) -> None:
        data = deepcopy(self.data)
        data["members"][1]["stats"] = deepcopy(
            data["members"][0]["stats"]
        )
        with self.assertRaisesRegex(ValueError, "stat vectors"):
            COMPILER.validate(data)

    def test_rejects_non_catch_up_reward_policy(self) -> None:
        data = deepcopy(self.data)
        data["progression"]["catch_up_xp_percent"] = 100
        with self.assertRaisesRegex(
            ValueError, "catch_up_xp_percent must be between"
        ):
            COMPILER.validate(data)

    def test_rejects_non_increasing_xp_curve(self) -> None:
        data = deepcopy(self.data)
        data["progression"]["xp_curve"]["gain"] = 1
        with self.assertRaisesRegex(ValueError, "increase safely"):
            COMPILER.validate(data)

    def test_rejects_wrong_map_width(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["map"][0] = "too-short"
        with self.assertRaisesRegex(
            ValueError, "between 20 and 40 columns"
        ):
            COMPILER.validate(data)

    def test_rejects_missing_world_space_kind(self) -> None:
        data = deepcopy(self.data)
        for area in data["areas"]:
            if area["kind"] == "road":
                area["kind"] = "town"
        with self.assertRaisesRegex(ValueError, "world-space kind"):
            COMPILER.validate(data)

    def test_rejects_unknown_environment_profile(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["environment"] = "copied_weather"
        with self.assertRaisesRegex(ValueError, "environment is invalid"):
            COMPILER.validate(data)

    def test_rejects_duplicate_script_flags(self) -> None:
        data = deepcopy(self.data)
        data["objects"][1]["flag"] = data["objects"][0]["flag"]
        with self.assertRaisesRegex(ValueError, "flag must be unique"):
            COMPILER.validate(data)

    def test_rejects_incomplete_arc_callbacks(self) -> None:
        data = deepcopy(self.data)
        arc = next(
            obj for obj in data["objects"] if obj["script"] == "arc"
        )
        del arc["callbacks"]["choice"]
        with self.assertRaisesRegex(ValueError, "complete callbacks"):
            COMPILER.validate(data)

    def test_rejects_unknown_personal_callback_substitution(self) -> None:
        data = deepcopy(self.data)
        arc = next(
            obj
            for obj in data["objects"]
            if "{COMFORT}" in obj.get("callbacks", {}).get("default", "")
        )
        arc["callbacks"]["default"] = arc["callbacks"]["default"].replace(
            "{COMFORT}", "{MASCOT}"
        )
        with self.assertRaisesRegex(
            ValueError, "unknown personal substitution"
        ):
            COMPILER.validate(data)

    def test_rejects_too_few_personal_callbacks(self) -> None:
        data = deepcopy(self.data)
        arc = next(
            obj
            for obj in data["objects"]
            if "{SIGNAL}" in obj.get("callbacks", {}).get("default", "")
        )
        arc["callbacks"]["default"] = arc["callbacks"]["default"].replace(
            "{SIGNAL}", "the station bell"
        )
        with self.assertRaisesRegex(
            ValueError, "at least 2 later callbacks.*SIGNAL"
        ):
            COMPILER.validate(data)

    def test_rejects_arc_that_advances_chapter_state(self) -> None:
        data = deepcopy(self.data)
        arc = next(
            obj for obj in data["objects"] if obj["script"] == "arc"
        )
        arc["set_stage"] = 1
        with self.assertRaisesRegex(ValueError, "cannot advance chapter"):
            COMPILER.validate(data)

    def test_rejects_callbacks_on_non_arc(self) -> None:
        data = deepcopy(self.data)
        source = next(
            obj for obj in data["objects"] if obj["script"] == "arc"
        )
        target = next(
            obj for obj in data["objects"] if obj["script"] == "dialogue"
        )
        target["callbacks"] = deepcopy(source["callbacks"])
        with self.assertRaisesRegex(ValueError, "only valid for arcs"):
            COMPILER.validate(data)

    def test_rejects_region_without_arc(self) -> None:
        data = deepcopy(self.data)
        arc = next(
            obj
            for obj in data["objects"]
            if obj["script"] == "arc" and obj["area"] == 11
        )
        arc["script"] = "dialogue"
        del arc["callbacks"]
        with self.assertRaisesRegex(
            ValueError, "20 arcs.*every region"
        ):
            COMPILER.validate(data)

    def test_rejects_unknown_encounter_reference(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["encounter_groups"] = [999]
        with self.assertRaisesRegex(ValueError, "unknown group"):
            COMPILER.validate(data)

    def test_rejects_boolean_coordinate(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["start"] = [True, 3]
        with self.assertRaisesRegex(ValueError, "start must contain two integers"):
            COMPILER.validate(data)

    def test_rejects_invalid_door_destination(self) -> None:
        data = deepcopy(self.data)
        door = next(
            obj for obj in data["objects"] if obj["id"] == "mart_door"
        )
        door["target"] = [1, 999, 999]
        with self.assertRaisesRegex(ValueError, "door target is invalid"):
            COMPILER.validate(data)

    def test_rejects_hazard_as_area_start(self) -> None:
        data = deepcopy(self.data)
        data["areas"][1]["start"] = [5, 9]
        with self.assertRaisesRegex(ValueError, "start must identify open floor"):
            COMPILER.validate(data)

    def test_rejects_blocked_travel_destination(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["destination"] = [0, 0]
        with self.assertRaisesRegex(
            ValueError, "destination must identify open floor"
        ):
            COMPILER.validate(data)

    def test_rejects_field_enemy_on_travel_destination(self) -> None:
        data = deepcopy(self.data)
        data["areas"][0]["destination"] = [25, 12]
        with self.assertRaisesRegex(ValueError, "position is reserved"):
            COMPILER.validate(data)

    def test_rejects_missing_movement_mode(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"].pop()
        with self.assertRaisesRegex(
            ValueError, "exactly 3 movement modes"
        ):
            COMPILER.validate(data)

    def test_rejects_reordered_movement_kinds(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"][0], data["movement_modes"][1] = (
            data["movement_modes"][1],
            data["movement_modes"][0],
        )
        with self.assertRaisesRegex(
            ValueError, "preserve walk, mount, travel order"
        ):
            COMPILER.validate(data)

    def test_rejects_slow_mount(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"][1]["steps_per_input"] = 1
        with self.assertRaisesRegex(ValueError, "mount metadata"):
            COMPILER.validate(data)

    def test_rejects_unknown_movement_item(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"][1]["required_item"] = "missing_pass"
        with self.assertRaisesRegex(ValueError, "required_item is unknown"):
            COMPILER.validate(data)

    def test_rejects_non_key_movement_item(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"][1]["required_item"] = "hero_sandwich"
        with self.assertRaisesRegex(ValueError, "must be a key item"):
            COMPILER.validate(data)

    def test_rejects_invalid_movement_area(self) -> None:
        data = deepcopy(self.data)
        data["movement_modes"][1]["areas"] = [999]
        with self.assertRaisesRegex(ValueError, "areas is invalid"):
            COMPILER.validate(data)

    def test_rejects_negative_story_gate(self) -> None:
        data = deepcopy(self.data)
        data["objects"][0]["required_stage"] = -1
        with self.assertRaisesRegex(ValueError, "required_stage must be between"):
            COMPILER.validate(data)

    def test_rejects_scalar_that_cannot_be_safely_used(self) -> None:
        data = deepcopy(self.data)
        data["groups"][0]["cash"] = 2**40
        with self.assertRaisesRegex(ValueError, "cash must be between"):
            COMPILER.validate(data)

    def test_rejects_unreachable_campaign_object(self) -> None:
        data = deepcopy(self.data)
        beryl_x, beryl_y = data["objects"][0]["position"]
        for row_index, columns in (
            (beryl_y - 1, (beryl_x,)),
            (beryl_y, (beryl_x - 1, beryl_x + 1)),
            (beryl_y + 1, (beryl_x,)),
        ):
            row = list(data["areas"][0]["map"][row_index])
            for column in columns:
                row[column] = "#"
            data["areas"][0]["map"][row_index] = "".join(row)
        with self.assertRaisesRegex(ValueError, "beryl is unreachable"):
            COMPILER.validate(data)

    def test_rejects_invalid_party_transition(self) -> None:
        data = deepcopy(self.data)
        data["objects"][0]["join_actor"] = 0
        with self.assertRaisesRegex(ValueError, "join_actor is invalid"):
            COMPILER.validate(data)

    def test_rejects_conflicting_party_transition(self) -> None:
        data = deepcopy(self.data)
        data["objects"][0]["leave_actor"] = 3
        with self.assertRaisesRegex(ValueError, "cannot join and leave"):
            COMPILER.validate(data)

    def test_accepts_every_explicit_target_mode(self) -> None:
        data = deepcopy(self.data)
        ally_modes = ["self", "one_ally", "all_allies", "random"]
        enemy_modes = ["one_enemy", "enemy_group", "all_enemies", "random"]
        for mode in ally_modes:
            data["psi"][10]["target"] = mode
            validated = COMPILER.validate(deepcopy(data))
            self.assertEqual(validated["psi"][10]["target"], mode)
        for mode in enemy_modes:
            data["psi"][9]["target"] = mode
            validated = COMPILER.validate(deepcopy(data))
            self.assertEqual(validated["psi"][9]["target"], mode)
        self.assertEqual(
            COMPILER.validate(deepcopy(data))["psi"][25]["target"],
            "none",
        )

    def test_rejects_missing_power_category(self) -> None:
        data = deepcopy(self.data)
        del data["psi"][0]["category"]
        with self.assertRaisesRegex(ValueError, "power schema"):
            COMPILER.validate(data)

    def test_rejects_field_power_that_spends_on_failure(self) -> None:
        data = deepcopy(self.data)
        data["psi"][28]["consume"] = "on_cast"
        with self.assertRaisesRegex(ValueError, "only on effect"):
            COMPILER.validate(data)

    def test_rejects_invalid_power_context(self) -> None:
        data = deepcopy(self.data)
        data["psi"][0]["contexts"] = ["battle", "field"]
        with self.assertRaisesRegex(ValueError, "runtime contexts"):
            COMPILER.validate(data)

    def test_rejects_noncontiguous_power_family(self) -> None:
        data = deepcopy(self.data)
        data["psi"][16]["tier"] = 4
        with self.assertRaisesRegex(ValueError, "contiguous"):
            COMPILER.validate(data)

    def test_rejects_four_tier_family_regression(self) -> None:
        data = deepcopy(self.data)
        data["psi"][16]["accuracy"] = 80
        with self.assertRaisesRegex(ValueError, "improve power"):
            COMPILER.validate(data)

    def test_rejects_unbalanced_power_ownership(self) -> None:
        data = deepcopy(self.data)
        data["psi"][28]["owner"] = 0
        with self.assertRaisesRegex(ValueError, "exactly eight"):
            COMPILER.validate(data)

    def test_rejects_wrong_power_catalog_size(self) -> None:
        data = deepcopy(self.data)
        data["psi"].pop()
        with self.assertRaisesRegex(ValueError, "exactly 32"):
            COMPILER.validate(data)

    def test_rejects_incompatible_target_mode(self) -> None:
        data = deepcopy(self.data)
        data["psi"][0]["target"] = "all_allies"
        with self.assertRaisesRegex(ValueError, "target is incompatible"):
            COMPILER.validate(data)

    def test_rejects_missing_enemy_speed(self) -> None:
        data = deepcopy(self.data)
        del data["enemies"][0]["speed"]
        with self.assertRaisesRegex(ValueError, "speed must be between"):
            COMPILER.validate(data)

    def test_accepts_stunned_condition(self) -> None:
        data = deepcopy(self.data)
        validated = COMPILER.validate(data)
        self.assertEqual(validated["enemies"][7]["inflicts"], "stunned")

    def test_accepts_enemy_psi_immunity(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][1]["psi_immunities"] = ["damage", "sleep"]
        validated = COMPILER.validate(data)
        self.assertEqual(
            validated["enemies"][1]["psi_immunities"],
            ["damage", "sleep"],
        )

    def test_rejects_invalid_enemy_psi_immunity(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][0]["psi_immunities"] = ["heal"]
        with self.assertRaisesRegex(ValueError, "psi_immunities is invalid"):
            COMPILER.validate(data)

    def test_accepts_defense_metadata_and_attack_kind(self) -> None:
        data = deepcopy(self.data)
        validated = COMPILER.validate(data)
        self.assertEqual(validated["psi"][12]["charges"], 2)
        self.assertEqual(validated["psi"][14]["duration"], 2)
        self.assertEqual(validated["enemies"][5]["attack_kind"], "ability")

    def test_accepts_authored_combat_metadata(self) -> None:
        data = deepcopy(self.data)
        validated = COMPILER.validate(data)
        self.assertEqual(
            validated["items"][4]["condition_immunities"],
            ["blue", "chilled"],
        )
        self.assertEqual(validated["psi"][9]["hits"], 2)
        self.assertEqual(validated["enemies"][5]["dispel"], "ability")
        self.assertEqual(validated["enemies"][7]["hits"], 3)

    def test_rejects_invalid_equipment_immunity(self) -> None:
        data = deepcopy(self.data)
        data["items"][4]["condition_immunities"] = ["inspired"]
        with self.assertRaisesRegex(ValueError, "condition_immunities"):
            COMPILER.validate(data)

    def test_rejects_missing_equipment_eligibility(self) -> None:
        data = deepcopy(self.data)
        del data["items"][3]["eligible_members"]
        with self.assertRaisesRegex(ValueError, "eligible_members is invalid"):
            COMPILER.validate(data)

    def test_rejects_duplicate_equipment_eligibility(self) -> None:
        data = deepcopy(self.data)
        data["items"][8]["eligible_members"] = [2, 2]
        with self.assertRaisesRegex(ValueError, "eligible_members is invalid"):
            COMPILER.validate(data)

    def test_rejects_non_equipment_eligibility(self) -> None:
        data = deepcopy(self.data)
        data["items"][0]["eligible_members"] = [0]
        with self.assertRaisesRegex(
            ValueError, "only valid for equipment"
        ):
            COMPILER.validate(data)

    def test_rejects_invalid_item_icon(self) -> None:
        data = deepcopy(self.data)
        data["items"][8]["icon_column"] = 8
        with self.assertRaisesRegex(ValueError, "icon_column must be between"):
            COMPILER.validate(data)

    def test_rejects_missing_explicit_item_policies(self) -> None:
        data = deepcopy(self.data)
        del data["items"][0]["policies"]
        with self.assertRaisesRegex(ValueError, "policies is invalid"):
            COMPILER.validate(data)

    def test_rejects_consumable_reusable_contradiction(self) -> None:
        data = deepcopy(self.data)
        data["items"][0]["policies"].append("reusable")
        with self.assertRaisesRegex(
            ValueError, "cannot be consumable and reusable"
        ):
            COMPILER.validate(data)

    def test_rejects_transform_cycle(self) -> None:
        data = deepcopy(self.data)
        data["items"][11]["transform_result"] = "pocket_dough"
        with self.assertRaisesRegex(
            ValueError, "transformation metadata is invalid"
        ):
            COMPILER.validate(data)

    def test_rejects_incomplete_modifier_preferences(self) -> None:
        data = deepcopy(self.data)
        data["items"][10]["modifier_percent"] = [150, 75, 75, 0]
        with self.assertRaisesRegex(ValueError, "modifier_percent is invalid"):
            COMPILER.validate(data)

    def test_rejects_free_rest_service(self) -> None:
        data = deepcopy(self.data)
        motel = next(
            obj for obj in data["objects"] if obj["id"] == "receipt_motel"
        )
        motel["service_price"] = 0
        with self.assertRaisesRegex(ValueError, "rest service metadata"):
            COMPILER.validate(data)

    def test_rejects_duplicate_store_stock(self) -> None:
        data = deepcopy(self.data)
        cashier = next(
            obj for obj in data["objects"] if obj["id"] == "cashier"
        )
        cashier["stock"][1]["item"] = cashier["stock"][0]["item"]
        with self.assertRaisesRegex(ValueError, "invalid item"):
            COMPILER.validate(data)

    def test_rejects_refund_above_purchase_price(self) -> None:
        data = deepcopy(self.data)
        cashier = next(
            obj for obj in data["objects"] if obj["id"] == "cashier"
        )
        cashier["stock"][0]["sell_price"] = (
            cashier["stock"][0]["buy_price"] + 1
        )
        with self.assertRaisesRegex(ValueError, "refund exceeds"):
            COMPILER.validate(data)

    def test_rejects_sellable_good_without_store_stock(self) -> None:
        data = deepcopy(self.data)
        for obj in data["objects"]:
            if "stock" in obj:
                obj["stock"] = [
                    entry for entry in obj["stock"]
                    if entry["item"] != "listening_pin"
                ]
        with self.assertRaisesRegex(
            ValueError, "sellable goods.*listening_pin"
        ):
            COMPILER.validate(data)

    def test_rejects_stale_hint_ladder(self) -> None:
        data = deepcopy(self.data)
        lantern = next(
            obj for obj in data["objects"] if obj["id"] == "hint_lantern"
        )
        lantern["hints"] = lantern["hints"][:2]
        with self.assertRaisesRegex(ValueError, "three to four authored hints"):
            COMPILER.validate(data)

    def test_rejects_free_remote_delivery(self) -> None:
        data = deepcopy(self.data)
        phone = next(
            obj for obj in data["objects"] if obj["id"] == "maple_phone"
        )
        phone["service_price"] = 0
        with self.assertRaisesRegex(ValueError, "checkpoint service metadata"):
            COMPILER.validate(data)

    def test_rejects_hint_metadata_on_phone(self) -> None:
        data = deepcopy(self.data)
        phone = next(
            obj for obj in data["objects"] if obj["id"] == "maple_phone"
        )
        phone["hints"] = ["One", "Two", "Three"]
        with self.assertRaisesRegex(ValueError, "only valid for hint services"):
            COMPILER.validate(data)

    def test_rejects_duplicate_hazard_tile(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][1]["tile"] = data["hazards"][0]["tile"]
        with self.assertRaisesRegex(ValueError, "tile is already assigned"):
            COMPILER.validate(data)

    def test_rejects_invalid_hazard_damage(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][0]["power"] = 0
        with self.assertRaisesRegex(ValueError, "damage-condition metadata"):
            COMPILER.validate(data)

    def test_rejects_reordered_condition_abi(self) -> None:
        data = deepcopy(self.data)
        data["conditions"][1], data["conditions"][2] = (
            data["conditions"][2], data["conditions"][1]
        )
        with self.assertRaisesRegex(ValueError, "append-only runtime order"):
            COMPILER.validate(data)

    def test_rejects_condition_without_tick(self) -> None:
        data = deepcopy(self.data)
        data["conditions"][6]["ticks"] = []
        with self.assertRaisesRegex(ValueError, "lifecycle metadata"):
            COMPILER.validate(data)

    def test_rejects_condition_with_wrong_cure_class(self) -> None:
        data = deepcopy(self.data)
        data["conditions"][8]["cure"] = "none"
        with self.assertRaisesRegex(ValueError, "lifecycle metadata"):
            COMPILER.validate(data)

    def test_rejects_condition_without_apply_source(self) -> None:
        data = deepcopy(self.data)
        for enemy in data["enemies"]:
            if enemy["inflicts"] == "drowsy":
                enemy["inflicts"] = "blue"
        with self.assertRaisesRegex(ValueError, "authored apply source"):
            COMPILER.validate(data)

    def test_rejects_enemy_condition_without_battle_context(self) -> None:
        data = deepcopy(self.data)
        data["conditions"][8]["contexts"] = ["field"]
        data["conditions"][8]["ticks"] = ["step"]
        with self.assertRaisesRegex(ValueError, "battle condition source"):
            COMPILER.validate(data)

    def test_rejects_zero_chance_condition_source(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][0]["status_chance"] = 0
        with self.assertRaisesRegex(ValueError, "battle condition source"):
            COMPILER.validate(data)

    def test_rejects_hazard_condition_without_field_context(self) -> None:
        data = deepcopy(self.data)
        data["conditions"][10]["contexts"] = ["battle"]
        data["conditions"][10]["ticks"] = ["round"]
        with self.assertRaisesRegex(ValueError, "field condition source"):
            COMPILER.validate(data)

    def test_rejects_invalid_hazard_condition(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][1]["condition"] = "none"
        with self.assertRaisesRegex(ValueError, "condition metadata"):
            COMPILER.validate(data)

    def test_rejects_unknown_hazard_protection(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][0]["protection_item"] = "umbrella_of_uncertainty"
        with self.assertRaisesRegex(ValueError, "protection_item is unknown"):
            COMPILER.validate(data)

    def test_rejects_consumable_hazard_protection(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][0]["protection_item"] = "hero_sandwich"
        with self.assertRaisesRegex(ValueError, "cannot be consumable"):
            COMPILER.validate(data)

    def test_rejects_condition_hazard_without_cure_tile(self) -> None:
        data = deepcopy(self.data)
        data["hazards"][2]["effect"] = "damage"
        data["hazards"][2]["power"] = 1
        with self.assertRaisesRegex(ValueError, "without a cure tile"):
            COMPILER.validate(data)

    def test_rejects_out_of_range_equipment_resistance(self) -> None:
        data = deepcopy(self.data)
        data["items"][4]["resistance"] = 96
        with self.assertRaisesRegex(ValueError, "resistance must be between"):
            COMPILER.validate(data)

    def test_rejects_multi_hit_status_power(self) -> None:
        data = deepcopy(self.data)
        data["psi"][7]["hits"] = 2
        with self.assertRaisesRegex(ValueError, "multi-hit"):
            COMPILER.validate(data)

    def test_rejects_missing_offensive_accuracy(self) -> None:
        data = deepcopy(self.data)
        del data["psi"][0]["accuracy"]
        with self.assertRaisesRegex(ValueError, "accuracy must be positive"):
            COMPILER.validate(data)

    def test_rejects_invalid_enemy_dispel(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][5]["dispel"] = "inventory"
        with self.assertRaisesRegex(ValueError, "dispel"):
            COMPILER.validate(data)

    def test_rejects_invalid_enemy_hit_count(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][5]["hits"] = 4
        with self.assertRaisesRegex(ValueError, "hits must be between"):
            COMPILER.validate(data)

    def test_rejects_invalid_defense_metadata(self) -> None:
        data = deepcopy(self.data)
        data["psi"][12]["duration"] = 2
        with self.assertRaisesRegex(ValueError, "defense metadata is invalid"):
            COMPILER.validate(data)

    def test_rejects_invalid_enemy_attack_kind(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][0]["attack_kind"] = "paperwork"
        with self.assertRaisesRegex(ValueError, "attack kind"):
            COMPILER.validate(data)

    def test_rejects_invalid_enemy_ai_weights(self) -> None:
        data = deepcopy(self.data)
        data["enemy_ai_profiles"][0]["strike_weight"] = 99
        with self.assertRaisesRegex(ValueError, "weights must total 100"):
            COMPILER.validate(data)

    def test_rejects_unknown_enemy_phase_profile(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][0]["phase_profile"] = "panic_button"
        with self.assertRaisesRegex(ValueError, "AI or defeat metadata"):
            COMPILER.validate(data)

    def test_rejects_phase_without_threshold(self) -> None:
        data = deepcopy(self.data)
        data["enemies"][0]["phase_hp_percent"] = 0
        with self.assertRaisesRegex(ValueError, "HP threshold"):
            COMPILER.validate(data)

    def test_rejects_unknown_group_enemy_id(self) -> None:
        data = deepcopy(self.data)
        data["groups"][0]["enemies"][0] = "unfiled_grievance"
        with self.assertRaisesRegex(ValueError, "unknown enemy"):
            COMPILER.validate(data)

    def test_rejects_reinforcement_on_full_group(self) -> None:
        data = deepcopy(self.data)
        data["groups"][4]["reinforcement"] = {
            "enemy": "parking_meter",
            "round": 3,
        }
        with self.assertRaisesRegex(ValueError, "full opening group"):
            COMPILER.validate(data)

    def test_rejects_unknown_field_enemy_group(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["groups"][0] = 999
        with self.assertRaisesRegex(ValueError, "unknown group"):
            COMPILER.validate(data)

    def test_rejects_oversized_field_enemy_group_pool(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["groups"].append(27)
        with self.assertRaisesRegex(ValueError, "one to 4 unique"):
            COMPILER.validate(data)

    def test_rejects_duplicate_field_enemy_group_pool_entry(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["groups"][1] = 0
        with self.assertRaisesRegex(ValueError, "one to 4 unique"):
            COMPILER.validate(data)

    def test_rejects_too_few_field_enemies(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"].pop()
        with self.assertRaisesRegex(ValueError, "requires 24 to 24"):
            COMPILER.validate(data)

    def test_rejects_too_many_field_enemies(self) -> None:
        data = deepcopy(self.data)
        extra = deepcopy(data["field_enemies"][0])
        extra["id"] = "too_many"
        data["field_enemies"].append(extra)
        with self.assertRaisesRegex(ValueError, "requires 24 to 24"):
            COMPILER.validate(data)

    def test_rejects_catalog_only_ordinary_group(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["groups"][0] = 1
        with self.assertRaisesRegex(
            ValueError, "ordinary encounter group.*visible field actor"
        ):
            COMPILER.validate(data)

    def test_rejects_unknown_battle_visual_profile(self) -> None:
        data = deepcopy(self.data)
        data["groups"][0]["visual_profile"] = "blank_screen"
        with self.assertRaisesRegex(ValueError, "visual_profile"):
            COMPILER.validate(data)

    def test_rejects_unreferenced_boss_group(self) -> None:
        data = deepcopy(self.data)
        data["objects"][242]["script"] = "dialogue"
        data["objects"][242]["kind"] = "npc"
        data["objects"][242].pop("encounter_group")
        with self.assertRaisesRegex(ValueError, "boss groups need"):
            COMPILER.validate(data)

    def test_rejects_invalid_group_join_family(self) -> None:
        data = deepcopy(self.data)
        data["groups"][0]["join_family"] = "not a family"
        with self.assertRaisesRegex(ValueError, "join_family"):
            COMPILER.validate(data)

    def test_rejects_non_boolean_instant_safety_flag(self) -> None:
        data = deepcopy(self.data)
        data["groups"][0]["dangerous"] = 1
        with self.assertRaisesRegex(ValueError, "dangerous must be boolean"):
            COMPILER.validate(data)

    def test_rejects_field_enemy_on_transition(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["position"] = [20, 12]
        with self.assertRaisesRegex(ValueError, "reserved"):
            COMPILER.validate(data)

    def test_rejects_field_enemy_on_authored_object(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["position"] = list(
            data["objects"][0]["position"]
        )
        with self.assertRaisesRegex(ValueError, "open floor"):
            COMPILER.validate(data)

    def test_rejects_inverted_field_enemy_radii(self) -> None:
        data = deepcopy(self.data)
        data["field_enemies"][0]["patrol_radius"] = 5
        data["field_enemies"][0]["notice_radius"] = 2
        with self.assertRaisesRegex(ValueError, "patrol <= notice <= leash"):
            COMPILER.validate(data)


if __name__ == "__main__":
    unittest.main()
