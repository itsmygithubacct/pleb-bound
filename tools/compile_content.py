#!/usr/bin/env python3
"""Validate and compile Pleb-Bound's authoritative campaign JSON."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import sys
import tempfile
import zlib


MIN_AREA_ROWS = 12
MIN_AREA_COLUMNS = 20
MAX_AREA_ROWS = 24
MAX_AREA_COLUMNS = 40
MAX_AREA_GROUPS = 5
MIN_AREAS = 12
MAX_AREAS = 64
EXPECTED_MAJOR_REGIONS = 12
MAX_DIALOGUE = 4
MAX_STORE_STOCK = 8
MAX_SERVICE_HINTS = 4
MAX_CAMPAIGN_INSTRUCTIONS = 24
EXPECTED_CAMPAIGN_MILESTONES = 8
EXPECTED_REGIONAL_ARCS = 20
PERSONAL_CALLBACK_TOKENS = ("{COMFORT}", "{SIGNAL}")
MIN_PERSONAL_CALLBACKS_PER_VALUE = 2
MAX_CAMPAIGN_FLAGS = 64
MAX_CAMPAIGN_VARIABLES = 8
MAX_ENEMIES = 3
MAX_FIELD_GROUPS = 4
MIN_FIELD_ENEMIES = 24
MAX_FIELD_ENEMIES = 24
EXPECTED_ITEMS = 80
MIN_ENEMIES = 8
MIN_GROUPS = 6
MIN_OBJECTS = 12
MIN_HAZARDS = 3
EXPECTED_MOVEMENT_MODES = 3
PUBLIC_INTERIOR_ROLES = {
    "shop", "save", "recovery", "storage", "hint", "story",
}
MAX_STAGE = 20
MAX_LEVEL = 20
MAX_BOND = 10
MAX_MOOD = 140
MAX_CASH = 999_999
MAX_STAT = 100_000
PARTY_COUNT = 4
PSI_COUNT = 32
ROLE_TECHNIQUES_PER_MEMBER = 3
ROLE_TECHNIQUE_COUNT = PARTY_COUNT * ROLE_TECHNIQUES_PER_MEMBER
OBJECT_TILE_CHARS = set("NDPO")
HAZARD_TILE_CHARS = set("!?+")
TILE_CHARS = set("#.~") | OBJECT_TILE_CHARS | HAZARD_TILE_CHARS
CAMPAIGN_OVERLAY_TILES = set("X=")

AREA_KINDS = {
    "town": "PLEB_AREA_TOWN",
    "road": "PLEB_AREA_ROAD",
    "interior": "PLEB_AREA_INTERIOR",
    "dungeon": "PLEB_AREA_DUNGEON",
    "special": "PLEB_AREA_SPECIAL",
}
ENVIRONMENT_PROFILES = {
    "neighborhood": "PLEB_ENVIRONMENT_NEIGHBORHOOD",
    "mercantile": "PLEB_ENVIRONMENT_MERCANTILE",
    "civic": "PLEB_ENVIRONMENT_CIVIC",
    "uncanny": "PLEB_ENVIRONMENT_UNCANNY",
}
AREA_AMBIENCE_BEDS = {
    "neighborhood": "PLEB_AREA_AMBIENCE_NEIGHBORHOOD",
    "mercantile": "PLEB_AREA_AMBIENCE_MERCANTILE",
    "civic": "PLEB_AREA_AMBIENCE_CIVIC",
    "uncanny": "PLEB_AREA_AMBIENCE_UNCANNY",
    "maple": "PLEB_AREA_AMBIENCE_MAPLE",
}
AREA_MUSIC_TRACKS = {
    "town": "PLEB_AREA_MUSIC_TOWN",
    "strange": "PLEB_AREA_MUSIC_STRANGE",
}
BATTLE_MOTIFS = {
    "rings": "PLEB_BATTLE_MOTIF_RINGS",
    "rails": "PLEB_BATTLE_MOTIF_RAILS",
    "forms": "PLEB_BATTLE_MOTIF_FORMS",
    "weather": "PLEB_BATTLE_MOTIF_WEATHER",
    "signal": "PLEB_BATTLE_MOTIF_SIGNAL",
    "tide": "PLEB_BATTLE_MOTIF_TIDE",
}

CAMPAIGN_OPCODES = {
    "dialogue": "PLEB_CAMPAIGN_DIALOGUE",
    "camera": "PLEB_CAMPAIGN_CAMERA",
    "wait": "PLEB_CAMPAIGN_WAIT",
    "audio": "PLEB_CAMPAIGN_AUDIO",
    "effect": "PLEB_CAMPAIGN_EFFECT",
    "cinematic": "PLEB_CAMPAIGN_CINEMATIC",
    "join_party": "PLEB_CAMPAIGN_JOIN_PARTY",
    "leave_party": "PLEB_CAMPAIGN_LEAVE_PARTY",
    "set_flag": "PLEB_CAMPAIGN_SET_FLAG",
    "clear_flag": "PLEB_CAMPAIGN_CLEAR_FLAG",
    "set_variable": "PLEB_CAMPAIGN_SET_VARIABLE",
    "add_variable": "PLEB_CAMPAIGN_ADD_VARIABLE",
    "set_stage": "PLEB_CAMPAIGN_SET_STAGE",
    "milestone": "PLEB_CAMPAIGN_MILESTONE",
    "discover_destination": "PLEB_CAMPAIGN_DISCOVER_DESTINATION",
    "choice": "PLEB_CAMPAIGN_CHOICE",
    "give_item": "PLEB_CAMPAIGN_GIVE_ITEM",
    "set_condition": "PLEB_CAMPAIGN_SET_CONDITION",
    "move": "PLEB_CAMPAIGN_MOVE",
    "transition": "PLEB_CAMPAIGN_TRANSITION",
    "battle": "PLEB_CAMPAIGN_BATTLE",
    "give_cash": "PLEB_CAMPAIGN_GIVE_CASH",
    "complete_campaign": "PLEB_CAMPAIGN_COMPLETE",
    "end": "PLEB_CAMPAIGN_END",
}
CAMPAIGN_EFFECTS = {
    "fade": "PLEB_CAMPAIGN_EFFECT_FADE",
    "pulse": "PLEB_CAMPAIGN_EFFECT_PULSE",
    "shake": "PLEB_CAMPAIGN_EFFECT_SHAKE",
}
CAMPAIGN_AUDIO = {
    "dialogue": "GAME_EVENT_DIALOGUE",
    "party": "GAME_EVENT_PARTY",
    "notice": "GAME_EVENT_NOTICE",
}
CAMPAIGN_MILESTONE_IDS = [
    "dusk_arrival",
    "raincheck_ledger",
    "plain_forecast",
    "open_route",
    "second_plan",
    "public_comment",
    "dead_letter",
    "listening_vote",
]
CAMPAIGN_CINEMATIC_IDS = [
    "cin_dusk_arrival",
    "cin_raincheck_ledger",
    "cin_glasshouse_plain_forecast",
    "cin_wqst_ten_seconds",
    "cin_library_open_route",
    "cin_fair_second_plan",
    "cin_office_public_comment",
    "cin_dead_letter_arrival",
    "cin_unanimous_confrontation",
    "cin_ending_listening",
    "cin_ending_rebuild",
    "cin_ending_patchwork",
    "cin_dinner_coda",
]

ITEM_KINDS = {
    "consumable": "PLEB_ITEM_CONSUMABLE",
    "weapon": "PLEB_ITEM_WEAPON",
    "body": "PLEB_ITEM_BODY",
    "head": "PLEB_ITEM_HEAD",
    "charm": "PLEB_ITEM_CHARM",
    "key": "PLEB_ITEM_KEY",
}
EQUIPMENT_KINDS = {"weapon", "body", "head", "charm"}
ITEM_FAMILIES = {
    "recovery": "PLEB_ITEM_FAMILY_RECOVERY",
    "equipment": "PLEB_ITEM_FAMILY_EQUIPMENT",
    "key": "PLEB_ITEM_FAMILY_KEY",
    "modifier": "PLEB_ITEM_FAMILY_MODIFIER",
    "transforming": "PLEB_ITEM_FAMILY_TRANSFORMING",
    "gadget": "PLEB_ITEM_FAMILY_GADGET",
}
ITEM_POLICIES = {
    "field_use": "PLEB_ITEM_FIELD_USE",
    "battle_use": "PLEB_ITEM_BATTLE_USE",
    "consumable": "PLEB_ITEM_CONSUMES",
    "reusable": "PLEB_ITEM_REUSABLE",
    "sellable": "PLEB_ITEM_SELLABLE",
    "droppable": "PLEB_ITEM_DROPPABLE",
    "delivery_restricted": "PLEB_ITEM_DELIVERY_RESTRICTED",
}
MODIFIER_KINDS = {
    "none": "PLEB_MODIFIER_NONE",
    "savory": "PLEB_MODIFIER_SAVORY",
}
PSI_EFFECTS = {
    "damage": "PLEB_PSI_DAMAGE",
    "heal": "PLEB_PSI_HEAL",
    "mood": "PLEB_PSI_MOOD",
    "sleep": "PLEB_PSI_SLEEP",
    "cure": "PLEB_PSI_CURE",
    "inspire": "PLEB_PSI_INSPIRE",
    "physical_shield": "PLEB_PSI_PHYSICAL_SHIELD",
    "ability_shield": "PLEB_PSI_ABILITY_SHIELD",
    "counter": "PLEB_PSI_COUNTER",
    "reflect": "PLEB_PSI_REFLECT",
    "restore_pp": "PLEB_PSI_RESTORE_PP",
    "revive": "PLEB_PSI_REVIVE",
    "recall": "PLEB_PSI_RECALL",
    "travel": "PLEB_PSI_TRAVEL",
}
PSI_CATEGORIES = {
    "offense": "PLEB_POWER_OFFENSE",
    "recovery": "PLEB_POWER_RECOVERY",
    "status": "PLEB_POWER_STATUS",
    "defense": "PLEB_POWER_DEFENSE",
    "assist": "PLEB_POWER_ASSIST",
    "field": "PLEB_POWER_FIELD",
    "teleport": "PLEB_POWER_TELEPORT",
    "special": "PLEB_POWER_SPECIAL",
}
PSI_RESOURCES = {
    "pp": "PLEB_POWER_RESOURCE_PP",
}
PSI_CONTEXTS = {
    "battle": "PLEB_POWER_BATTLE",
    "field": "PLEB_POWER_FIELD_USE",
}
PSI_CONSUME_POLICIES = {
    "on_cast": "PLEB_POWER_CONSUME_ON_CAST",
    "on_effect": "PLEB_POWER_CONSUME_ON_EFFECT",
}
TARGET_MODES = {
    "self": "PLEB_TARGET_SELF",
    "one_ally": "PLEB_TARGET_ONE_ALLY",
    "all_allies": "PLEB_TARGET_ALL_ALLIES",
    "one_enemy": "PLEB_TARGET_ONE_ENEMY",
    "enemy_group": "PLEB_TARGET_ENEMY_GROUP",
    "all_enemies": "PLEB_TARGET_ALL_ENEMIES",
    "random": "PLEB_TARGET_RANDOM",
    "none": "PLEB_TARGET_NONE",
}
ROLE_EFFECTS = {
    "curve_damage": "PLEB_ROLE_EFFECT_CURVE_DAMAGE",
    "curve_group": "PLEB_ROLE_EFFECT_CURVE_GROUP",
    "curve_mercy": "PLEB_ROLE_EFFECT_CURVE_MERCY",
    "cover": "PLEB_ROLE_EFFECT_COVER",
    "cover_line": "PLEB_ROLE_EFFECT_COVER_LINE",
    "last_stand": "PLEB_ROLE_EFFECT_LAST_STAND",
    "forecast_confuse": "PLEB_ROLE_EFFECT_FORECAST_CONFUSE",
    "forecast_sleep": "PLEB_ROLE_EFFECT_FORECAST_SLEEP",
    "forecast_inspire": "PLEB_ROLE_EFFECT_FORECAST_INSPIRE",
    "diagnose": "PLEB_ROLE_EFFECT_DIAGNOSE",
    "debug_ping": "PLEB_ROLE_EFFECT_DEBUG_PING",
    "courtesy_beeper": "PLEB_ROLE_EFFECT_COURTESY_BEEPER",
}
ROLE_EFFECT_TARGETS = {
    "curve_damage": "one_enemy",
    "curve_group": "all_enemies",
    "curve_mercy": "one_enemy",
    "cover": "one_ally",
    "cover_line": "all_allies",
    "last_stand": "one_ally",
    "forecast_confuse": "one_enemy",
    "forecast_sleep": "enemy_group",
    "forecast_inspire": "all_allies",
    "diagnose": "one_enemy",
    "debug_ping": "enemy_group",
    "courtesy_beeper": "all_allies",
}
ALLY_EFFECTS = {
    "heal",
    "cure",
    "inspire",
    "physical_shield",
    "ability_shield",
    "counter",
    "reflect",
    "restore_pp",
    "revive",
}
NEUTRAL_EFFECTS = {"recall", "travel"}
ENEMY_EFFECTS = set(PSI_EFFECTS) - ALLY_EFFECTS - NEUTRAL_EFFECTS
ALLY_TARGETS = {"self", "one_ally", "all_allies", "random", "none"}
ENEMY_TARGETS = {"one_enemy", "enemy_group", "all_enemies", "random", "none"}
TARGET_BREADTH = {
    "one_enemy": 1,
    "enemy_group": 2,
    "all_enemies": 3,
}
TIMING = {
    "center": "PLEB_TIMING_CENTER",
    "bounce": "PLEB_TIMING_BOUNCE",
    "double": "PLEB_TIMING_DOUBLE",
}
ATTACK_KINDS = {
    "physical": "PLEB_ATTACK_PHYSICAL",
    "ability": "PLEB_ATTACK_ABILITY",
}
DISPEL_KINDS = {
    "none": "PLEB_DISPEL_NONE",
    "physical": "PLEB_DISPEL_PHYSICAL",
    "ability": "PLEB_DISPEL_ABILITY",
    "all": "PLEB_DISPEL_ALL",
}
ENEMY_TARGET_POLICIES = {
    "random": "PLEB_ENEMY_TARGET_RANDOM",
    "lowest_hp": "PLEB_ENEMY_TARGET_LOWEST_HP",
    "highest_pp": "PLEB_ENEMY_TARGET_HIGHEST_PP",
    "front": "PLEB_ENEMY_TARGET_FRONT",
    "back": "PLEB_ENEMY_TARGET_BACK",
}
ENEMY_DEFEAT_EFFECTS = {
    "none": "PLEB_ENEMY_DEFEAT_NONE",
    "soften": "PLEB_ENEMY_DEFEAT_SOFTEN",
    "fortify": "PLEB_ENEMY_DEFEAT_FORTIFY",
    "harden": "PLEB_ENEMY_DEFEAT_HARDEN",
}
CONDITIONS = {
    "none": "PLEB_CONDITION_NONE",
    "blue": "PLEB_CONDITION_BLUE",
    "strange": "PLEB_CONDITION_STRANGE",
    "homesick": "PLEB_CONDITION_HOMESICK",
    "dizzy": "PLEB_CONDITION_DIZZY",
    "inspired": "PLEB_CONDITION_INSPIRED",
    "nauseous": "PLEB_CONDITION_NAUSEOUS",
    "stunned": "PLEB_CONDITION_STUNNED",
    "drowsy": "PLEB_CONDITION_DROWSY",
    "rerouted": "PLEB_CONDITION_REROUTED",
    "chilled": "PLEB_CONDITION_CHILLED",
}
CONDITION_CONTEXTS = {
    "battle": "PLEB_CONDITION_BATTLE",
    "field": "PLEB_CONDITION_FIELD",
}
CONDITION_TICKS = {
    "turn": "PLEB_CONDITION_TICK_TURN",
    "round": "PLEB_CONDITION_TICK_ROUND",
    "step": "PLEB_CONDITION_TICK_STEP",
    "action": "PLEB_CONDITION_TICK_ACTION",
}
CONDITION_EFFECTS = {
    "none": "PLEB_CONDITION_EFFECT_NONE",
    "hesitate": "PLEB_CONDITION_EFFECT_HESITATE",
    "strange": "PLEB_CONDITION_EFFECT_STRANGE",
    "field_control": "PLEB_CONDITION_EFFECT_FIELD_CONTROL",
    "inspire": "PLEB_CONDITION_EFFECT_INSPIRE",
    "damage_over_time": "PLEB_CONDITION_EFFECT_DAMAGE_OVER_TIME",
    "stun": "PLEB_CONDITION_EFFECT_STUN",
    "sleep": "PLEB_CONDITION_EFFECT_SLEEP",
    "control": "PLEB_CONDITION_EFFECT_CONTROL",
    "chill": "PLEB_CONDITION_EFFECT_CHILL",
}
CONDITION_CURES = {
    "none": "PLEB_CONDITION_CURE_NONE",
    "ordinary": "PLEB_CONDITION_CURE_ORDINARY",
    "specialist": "PLEB_CONDITION_CURE_SPECIALIST",
}
EQUIPMENT_IMMUNITIES = set(CONDITIONS) - {"none", "inspired"}
HAZARD_EFFECTS = {
    "damage": "PLEB_HAZARD_DAMAGE",
    "condition": "PLEB_HAZARD_CONDITION",
    "cure": "PLEB_HAZARD_CURE",
    "damage_condition": "PLEB_HAZARD_DAMAGE_CONDITION",
}
MOVEMENT_KINDS = {
    "walk": "PLEB_MOVEMENT_KIND_WALK",
    "mount": "PLEB_MOVEMENT_KIND_MOUNT",
    "travel": "PLEB_MOVEMENT_KIND_TRAVEL",
}
OBJECT_KINDS = {
    "npc": "PLEB_OBJECT_NPC",
    "door": "PLEB_OBJECT_DOOR",
    "phone": "PLEB_OBJECT_PHONE",
    "prop": "PLEB_OBJECT_PROP",
    "shop": "PLEB_OBJECT_SHOP",
    "service": "PLEB_OBJECT_SERVICE",
    "boss": "PLEB_OBJECT_BOSS",
    "ending": "PLEB_OBJECT_ENDING",
}
OBJECT_ROLES = {
    "talk": "PLEB_OBJECT_ROLE_TALK",
    "check": "PLEB_OBJECT_ROLE_CHECK",
    "item_use": "PLEB_OBJECT_ROLE_ITEM_USE",
    "conditional": "PLEB_OBJECT_ROLE_CONDITIONAL",
    "movement": "PLEB_OBJECT_ROLE_MOVEMENT",
    "container": "PLEB_OBJECT_ROLE_CONTAINER",
    "door": "PLEB_OBJECT_ROLE_DOOR",
    "switch": "PLEB_OBJECT_ROLE_SWITCH",
    "sequence": "PLEB_OBJECT_ROLE_SEQUENCE",
}
SCRIPTS = {
    "dialogue": "PLEB_SCRIPT_DIALOGUE",
    "gift": "PLEB_SCRIPT_GIFT",
    "door": "PLEB_SCRIPT_DOOR",
    "phone": "PLEB_SCRIPT_PHONE",
    "shop": "PLEB_SCRIPT_SHOP",
    "rest": "PLEB_SCRIPT_REST",
    "surreal": "PLEB_SCRIPT_SURREAL",
    "arc": "PLEB_SCRIPT_ARC",
    "boss": "PLEB_SCRIPT_BOSS",
    "ending": "PLEB_SCRIPT_ENDING",
    "service": "PLEB_SCRIPT_SERVICE",
}
ARC_CALLBACK_KEYS = (
    "default",
    "party",
    "milestone",
    "condition",
    "choice",
)
SERVICES = {
    "checkpoint_phone": "PLEB_SERVICE_CHECKPOINT",
    "corner_mart_shop": "PLEB_SERVICE_STORE",
    "neighborhood_bank": "PLEB_SERVICE_BANK",
    "parcel_storage": "PLEB_SERVICE_STORAGE",
    "overnight_lodging": "PLEB_SERVICE_LODGING",
    "condition_clinic": "PLEB_SERVICE_CLINIC",
    "specialist_care": "PLEB_SERVICE_SPECIALIST",
    "objective_hint": "PLEB_SERVICE_HINT",
}
STATS = (
    "offense",
    "defense",
    "speed",
    "nerve",
    "vitality",
    "intellect",
    "luck",
    "resistance",
)


def fail(message: str) -> None:
    raise ValueError(message)


def is_integer(value: object) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def area_width(area: dict) -> int:
    rows = area["map"]
    return len(rows[0])


def area_height(area: dict) -> int:
    return len(area["map"])


def area_contains(area: dict, x: int, y: int) -> bool:
    return 0 <= x < area_width(area) and 0 <= y < area_height(area)


def integer(record: dict, key: str, default: int = 0) -> int:
    value = record.get(key, default)
    if not is_integer(value):
        fail(f"{key} must be an integer")
    return value


def bounded_integer(
    record: dict,
    key: str,
    minimum: int,
    maximum: int,
    default: int = 0,
) -> int:
    value = integer(record, key, default)
    if value < minimum or value > maximum:
        fail(f"{key} must be between {minimum} and {maximum}")
    return value


def identifier(record: dict, context: str) -> str:
    value = record.get("id")
    if not isinstance(value, str) or not value or not value.replace("_", "").isalnum():
        fail(f"{context} has an invalid id")
    return value


def unique_ids(records: list[dict], context: str) -> None:
    ids = [identifier(record, context) for record in records]
    if len(ids) != len(set(ids)):
        fail(f"{context} ids must be unique")


def identifier_list(value: object, context: str) -> list[str]:
    if (
        not isinstance(value, list)
        or not value
        or any(
            not isinstance(item, str)
            or not item
            or not item.replace("_", "").isalnum()
            for item in value
        )
    ):
        fail(f"{context} must be a non-empty identifier array")
    if len(value) != len(set(value)):
        fail(f"{context} ids must be unique")
    return value


def require_string(record: dict, key: str, context: str) -> str:
    value = record.get(key)
    if not isinstance(value, str) or not value:
        fail(f"{context}.{key} must be a non-empty string")
    return value


def validate_curve(
    value: object,
    context: str,
    *,
    minimum_base: int = 0,
) -> dict:
    if not isinstance(value, dict) or set(value) != {"base", "gain", "bend"}:
        fail(f"{context} must define base, gain, and bend")
    bounded_integer(value, "base", minimum_base, MAX_STAT)
    bounded_integer(value, "gain", 1, MAX_STAT)
    bounded_integer(value, "bend", -50, 50)
    return value


def curve_value(curve: dict, level: int, max_level: int = MAX_LEVEL) -> int:
    if level < 1 or level > max_level or max_level < 2:
        fail("growth curve level is invalid")
    step = level - 1
    span = max_level - 1
    denominator = span * span * 100
    progress = (
        step * span * 100
        + integer(curve, "bend") * step * (span - step)
    )
    numerator = integer(curve, "gain") * progress
    return (
        integer(curve, "base")
        + (numerator + denominator // 2) // denominator
    )


def validate_campaign(data: dict) -> None:
    campaign = data.get("campaign")
    if not isinstance(campaign, dict) or set(campaign) != {
        "flags", "variables", "milestones", "programs", "overlays"
    }:
        fail("campaign runtime keys do not match schema")

    flags = identifier_list(campaign["flags"], "campaign.flags")
    variables = identifier_list(
        campaign["variables"], "campaign.variables"
    )
    if len(flags) > MAX_CAMPAIGN_FLAGS:
        fail(f"campaign.flags may contain at most {MAX_CAMPAIGN_FLAGS} ids")
    if len(variables) > MAX_CAMPAIGN_VARIABLES:
        fail(
            "campaign.variables may contain at most "
            f"{MAX_CAMPAIGN_VARIABLES} ids"
        )
    flag_ids = {value: index for index, value in enumerate(flags)}
    variable_ids = {
        value: index for index, value in enumerate(variables)
    }

    milestones = campaign.get("milestones")
    if (
        not isinstance(milestones, list)
        or len(milestones) != EXPECTED_CAMPAIGN_MILESTONES
    ):
        fail(
            "campaign must define exactly "
            f"{EXPECTED_CAMPAIGN_MILESTONES} milestones"
        )
    unique_ids(milestones, "campaign milestones")
    if [record["id"] for record in milestones] != CAMPAIGN_MILESTONE_IDS:
        fail("campaign milestones must preserve the stable runtime order")
    milestone_ids = {
        record["id"]: index for index, record in enumerate(milestones)
    }
    program_links: set[str] = set()
    prerequisite_masks: list[int] = []
    for milestone in milestones:
        milestone_id = identifier(milestone, "campaign milestone")
        context = f"campaign milestone {milestone_id}"
        if set(milestone) != {
            "id", "name", "objective", "prerequisites", "program"
        }:
            fail(f"{context} keys do not match schema")
        require_string(milestone, "name", context)
        objective = require_string(milestone, "objective", context)
        if len(objective) > 127:
            fail(f"{context}.objective exceeds the runtime text bound")
        prerequisites = milestone["prerequisites"]
        if (
            not isinstance(prerequisites, list)
            or len(prerequisites) != len(set(prerequisites))
            or any(
                not isinstance(value, str) or value not in milestone_ids
                for value in prerequisites
            )
        ):
            fail(f"{context}.prerequisites contains an unknown milestone")
        if milestone_id in prerequisites:
            fail(f"{context} cannot depend on itself")
        mask = 0
        for value in prerequisites:
            mask |= 1 << milestone_ids[value]
        prerequisite_masks.append(mask)
        program = require_string(milestone, "program", context)
        if not program.replace("_", "").isalnum():
            fail(f"{context}.program must be an identifier")
        if program in program_links:
            fail("each campaign milestone must reference a unique program")
        program_links.add(program)

    resolved = 0
    pending = set(range(len(milestones)))
    while pending:
        ready = {
            index for index in pending
            if prerequisite_masks[index] & ~resolved == 0
        }
        if not ready:
            fail("campaign milestone prerequisites contain a cycle")
        for index in ready:
            resolved |= 1 << index
        pending -= ready
    if prerequisite_masks[0] != 0:
        fail("the first campaign milestone must be immediately reachable")
    for index in range(1, len(milestones)):
        if prerequisite_masks[index] == 0:
            fail("only the first campaign milestone may omit prerequisites")

    programs = campaign.get("programs")
    if (
        not isinstance(programs, list)
        or len(programs) != EXPECTED_CAMPAIGN_MILESTONES
    ):
        fail(
            "campaign must define exactly "
            f"{EXPECTED_CAMPAIGN_MILESTONES} programs"
        )
    unique_ids(programs, "campaign programs")
    program_ids = {record["id"] for record in programs}
    if program_ids != program_links:
        fail("campaign milestone program references are not one-to-one")
    milestone_for_program = {
        record["program"]: index for index, record in enumerate(milestones)
    }
    area_ids = {
        record["id"]: index for index, record in enumerate(data["areas"])
    }
    item_ids = {
        record["id"]: index for index, record in enumerate(data["items"])
    }
    group_ids = {
        record["id"]: index for index, record in enumerate(data["groups"])
    }
    condition_ids = {
        record["id"]: index
        for index, record in enumerate(data["conditions"])
    }
    cinematic_ids = {
        value: index
        for index, value in enumerate(CAMPAIGN_CINEMATIC_IDS)
    }
    represented_ops: set[str] = set()

    for program in programs:
        program_id = identifier(program, "campaign program")
        context = f"campaign program {program_id}"
        if set(program) != {"id", "skippable", "instructions"}:
            fail(f"{context} keys do not match schema")
        if not isinstance(program["skippable"], bool):
            fail(f"{context}.skippable must be boolean")
        instructions = program["instructions"]
        if (
            not isinstance(instructions, list)
            or not 1 <= len(instructions) <= MAX_CAMPAIGN_INSTRUCTIONS
        ):
            fail(
                f"{context}.instructions must contain one to "
                f"{MAX_CAMPAIGN_INSTRUCTIONS} operations"
            )
        if any(not isinstance(instruction, dict) for instruction in instructions):
            fail(f"{context}.instructions must contain objects")
        ops = [instruction.get("op") for instruction in instructions]
        if any(op not in CAMPAIGN_OPCODES for op in ops):
            fail(f"{context} contains an unknown opcode")
        if ops.count("end") != 1 or ops[-1] != "end":
            fail(f"{context} must contain one final end opcode")
        if "battle" in ops and program["skippable"]:
            fail(f"{context} battle programs cannot be skippable")
        milestone_index = milestone_for_program[program_id]
        milestone_id = milestones[milestone_index]["id"]
        milestone_ops = [
            instruction for instruction in instructions
            if instruction["op"] == "milestone"
        ]
        if (
            len(milestone_ops) != 1
            or milestone_ops[0].get("id") != milestone_id
        ):
            fail(f"{context} must complete its matching milestone exactly once")
        completion_count = ops.count("complete_campaign")
        if milestone_index == len(milestones) - 1:
            if completion_count != 1:
                fail("the final campaign program must complete the campaign")
            if ops.index("complete_campaign") < ops.index("milestone"):
                fail("campaign completion must follow the final milestone")
        elif completion_count:
            fail("only the final campaign program may complete the campaign")

        for instruction_index, instruction in enumerate(instructions):
            op = instruction["op"]
            represented_ops.add(op)
            instruction_context = (
                f"{context} instruction {instruction_index} ({op})"
            )
            if op == "dialogue":
                if set(instruction) != {"op", "text"}:
                    fail(f"{instruction_context} keys do not match schema")
                text = require_string(instruction, "text", instruction_context)
                if len(text) > 127:
                    fail(f"{instruction_context}.text exceeds the runtime bound")
            elif op == "camera":
                if set(instruction) != {"op", "offset", "ticks"}:
                    fail(f"{instruction_context} keys do not match schema")
                offset = instruction["offset"]
                if (
                    not isinstance(offset, list)
                    or len(offset) != 2
                    or not all(is_integer(value) for value in offset)
                    or any(abs(value) > 8 for value in offset)
                ):
                    fail(f"{instruction_context}.offset is invalid")
                bounded_integer(instruction, "ticks", 1, 600)
            elif op == "wait":
                if set(instruction) != {"op", "ticks"}:
                    fail(f"{instruction_context} keys do not match schema")
                bounded_integer(instruction, "ticks", 1, 600)
            elif op == "audio":
                if set(instruction) != {"op", "cue"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("cue") not in CAMPAIGN_AUDIO:
                    fail(f"{instruction_context}.cue is unknown")
            elif op == "effect":
                if set(instruction) != {"op", "effect", "ticks"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("effect") not in CAMPAIGN_EFFECTS:
                    fail(f"{instruction_context}.effect is unknown")
                bounded_integer(instruction, "ticks", 1, 600)
            elif op == "cinematic":
                if set(instruction) != {"op", "id"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("id") not in cinematic_ids:
                    fail(f"{instruction_context}.id is unknown")
            elif op in {"join_party", "leave_party"}:
                if set(instruction) != {"op", "actor"}:
                    fail(f"{instruction_context} keys do not match schema")
                bounded_integer(instruction, "actor", 1, PARTY_COUNT - 1)
            elif op in {"set_flag", "clear_flag"}:
                if set(instruction) != {"op", "flag"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("flag") not in flag_ids:
                    fail(f"{instruction_context}.flag is unknown")
            elif op in {"set_variable", "add_variable"}:
                if set(instruction) != {"op", "variable", "value"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("variable") not in variable_ids:
                    fail(f"{instruction_context}.variable is unknown")
                bounded_integer(
                    instruction, "value", -MAX_CASH, MAX_CASH
                )
            elif op == "set_stage":
                if set(instruction) != {"op", "stage"}:
                    fail(f"{instruction_context} keys do not match schema")
                bounded_integer(instruction, "stage", 0, MAX_STAGE)
            elif op == "milestone":
                if set(instruction) != {"op", "id"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("id") not in milestone_ids:
                    fail(f"{instruction_context}.id is unknown")
            elif op == "discover_destination":
                if set(instruction) != {"op", "area"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("area") not in area_ids:
                    fail(f"{instruction_context}.area is unknown")
            elif op == "choice":
                if set(instruction) != {
                    "op", "variable", "labels", "values"
                }:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("variable") not in variable_ids:
                    fail(f"{instruction_context}.variable is unknown")
                labels = instruction["labels"]
                values = instruction["values"]
                if (
                    not isinstance(labels, list)
                    or len(labels) != 2
                    or any(
                        not isinstance(label, str)
                        or not label
                        or len(label) > 31
                        for label in labels
                    )
                    or not isinstance(values, list)
                    or len(values) != 2
                    or not all(
                        is_integer(value) and -MAX_CASH <= value <= MAX_CASH
                        for value in values
                    )
                    or values[0] == values[1]
                ):
                    fail(f"{instruction_context} choice payload is invalid")
            elif op == "give_item":
                if set(instruction) != {"op", "item", "actor"}:
                    fail(f"{instruction_context} keys do not match schema")
                if instruction.get("item") not in item_ids:
                    fail(f"{instruction_context}.item is unknown")
                bounded_integer(instruction, "actor", 0, PARTY_COUNT - 1)
            elif op == "set_condition":
                if set(instruction) != {"op", "actor", "condition"}:
                    fail(f"{instruction_context} keys do not match schema")
                bounded_integer(instruction, "actor", 0, PARTY_COUNT - 1)
                if instruction.get("condition") not in condition_ids:
                    fail(f"{instruction_context}.condition is unknown")
            elif op == "move":
                if set(instruction) != {"op", "position"}:
                    fail(f"{instruction_context} keys do not match schema")
                position = instruction["position"]
                if (
                    not isinstance(position, list)
                    or len(position) != 2
                    or not all(is_integer(value) for value in position)
                    or not (0 <= position[0] < MAX_AREA_COLUMNS)
                    or not (0 <= position[1] < MAX_AREA_ROWS)
                ):
                    fail(f"{instruction_context}.position is invalid")
            elif op == "transition":
                if set(instruction) != {"op", "area", "position"}:
                    fail(f"{instruction_context} keys do not match schema")
                area_id = instruction.get("area")
                position = instruction["position"]
                if (
                    area_id not in area_ids
                    or not isinstance(position, list)
                    or len(position) != 2
                    or not all(is_integer(value) for value in position)
                ):
                    fail(f"{instruction_context} transition target is invalid")
                x, y = position
                target_area = data["areas"][area_ids[area_id]]
                if (
                    not area_contains(target_area, x, y)
                    or target_area["map"][y][x] != "."
                ):
                    fail(f"{instruction_context} transition target is blocked")
            elif op == "battle":
                if set(instruction) != {"op", "group"}:
                    fail(f"{instruction_context} keys do not match schema")
                group = instruction.get("group")
                if (
                    group not in group_ids
                    or data["groups"][group_ids[group]].get("boss", False)
                ):
                    fail(f"{instruction_context}.group is invalid")
            elif op == "give_cash":
                if set(instruction) != {"op", "amount"}:
                    fail(f"{instruction_context} keys do not match schema")
                bounded_integer(instruction, "amount", 1, MAX_CASH)
            elif op in {"complete_campaign", "end"}:
                if set(instruction) != {"op"}:
                    fail(f"{instruction_context} keys do not match schema")

    if represented_ops != set(CAMPAIGN_OPCODES):
        missing = sorted(set(CAMPAIGN_OPCODES) - represented_ops)
        fail(
            "campaign programs must exercise every runtime opcode"
            + (f": missing {', '.join(missing)}" if missing else "")
        )

    overlays = campaign.get("overlays")
    if not isinstance(overlays, list) or not overlays:
        fail("campaign.overlays must be a non-empty array")
    unique_ids(overlays, "campaign overlays")
    overlays_by_position: dict[tuple[int, int, int], list[tuple[int, int]]] = {}
    for overlay in overlays:
        overlay_id = identifier(overlay, "campaign overlay")
        context = f"campaign overlay {overlay_id}"
        if set(overlay) != {
            "id", "area", "position", "base_tile", "tile",
            "requires", "forbids"
        }:
            fail(f"{context} keys do not match schema")
        area_id = overlay.get("area")
        position = overlay.get("position")
        base_tile = overlay.get("base_tile")
        tile = overlay.get("tile")
        if (
            area_id not in area_ids
            or not isinstance(position, list)
            or len(position) != 2
            or not all(is_integer(value) for value in position)
        ):
            fail(f"{context} position is invalid")
        x, y = position
        area_index = area_ids[area_id]
        if not area_contains(data["areas"][area_index], x, y):
            fail(f"{context} position is invalid")
        if (
            not isinstance(base_tile, str)
            or len(base_tile) != 1
            or data["areas"][area_index]["map"][y][x] != base_tile
        ):
            fail(f"{context}.base_tile does not match the authored map")
        if not isinstance(tile, str) or tile not in CAMPAIGN_OVERLAY_TILES:
            fail(f"{context}.tile is not a campaign overlay tile")
        requires = overlay["requires"]
        forbids = overlay["forbids"]
        if (
            not isinstance(requires, list)
            or not requires
            or len(requires) != len(set(requires))
            or any(value not in milestone_ids for value in requires)
            or not isinstance(forbids, list)
            or len(forbids) != len(set(forbids))
            or any(value not in milestone_ids for value in forbids)
            or set(requires) & set(forbids)
        ):
            fail(f"{context} milestone conditions are invalid")
        require_mask = 0
        forbid_mask = 0
        for value in requires:
            require_mask |= 1 << milestone_ids[value]
        for value in forbids:
            forbid_mask |= 1 << milestone_ids[value]
        location = (area_index, x, y)
        previous = overlays_by_position.setdefault(location, [])
        for other_require, other_forbid in previous:
            if not (
                require_mask & other_forbid
                or other_require & forbid_mask
            ):
                fail(f"{context} overlaps another active overlay")
        previous.append((require_mask, forbid_mask))


def validate(data: object) -> dict:
    if not isinstance(data, dict) or data.get("schema_version") != 1:
        fail("campaign schema_version must be 1")
    required = {
        "schema_version",
        "progression",
        "campaign",
        "conditions",
        "members",
        "role_techniques",
        "areas",
        "items",
        "psi",
        "enemy_ai_profiles",
        "enemies",
        "battle_visual_profiles",
        "groups",
        "field_enemies",
        "movement_modes",
        "hazards",
        "objects",
    }
    if set(data) != required:
        fail("campaign top-level keys do not match schema")
    for key in required - {"schema_version", "progression", "campaign"}:
        if not isinstance(data[key], list) or not data[key]:
            fail(f"{key} must be a non-empty array")
        unique_ids(data[key], key)

    progression = data["progression"]
    if not isinstance(progression, dict) or set(progression) != {
        "max_level",
        "xp_curve",
        "unconscious_xp_percent",
        "catch_up_level_gap",
        "catch_up_xp_percent",
    }:
        fail("progression keys do not match schema")
    if integer(progression, "max_level") != MAX_LEVEL:
        fail(f"progression.max_level must remain {MAX_LEVEL}")
    xp_curve = validate_curve(
        progression.get("xp_curve"),
        "progression.xp_curve",
        minimum_base=1,
    )
    bounded_integer(
        progression, "unconscious_xp_percent", 0, 100
    )
    bounded_integer(
        progression, "catch_up_level_gap", 1, MAX_LEVEL - 1
    )
    bounded_integer(
        progression, "catch_up_xp_percent", 101, 200
    )
    previous_xp = 0
    for level in range(1, MAX_LEVEL + 1):
        required_xp = curve_value(xp_curve, level)
        if required_xp <= previous_xp or required_xp > MAX_CASH:
            fail("progression.xp_curve must increase safely at every level")
        previous_xp = required_xp

    conditions = data["conditions"]
    if len(conditions) != len(CONDITIONS):
        fail(f"campaign must define exactly {len(CONDITIONS)} conditions")
    if [condition["id"] for condition in conditions] != list(CONDITIONS):
        fail("conditions must preserve the append-only runtime order")
    represented_condition_effects: set[str] = set()
    required_condition_keys = {
        "id",
        "name",
        "description",
        "contexts",
        "ticks",
        "effect",
        "cure",
        "resistible",
        "magnitude",
        "period",
    }
    for condition in conditions:
        condition_id = identifier(condition, "condition")
        context = f"condition {condition_id}"
        if set(condition) != required_condition_keys:
            fail(f"{context} keys do not match the condition schema")
        require_string(condition, "name", context)
        require_string(condition, "description", context)
        contexts = condition.get("contexts")
        ticks = condition.get("ticks")
        effect = condition.get("effect")
        cure = condition.get("cure")
        resistible = condition.get("resistible")
        if (
            not isinstance(contexts, list)
            or any(value not in CONDITION_CONTEXTS for value in contexts)
            or len(contexts) != len(set(contexts))
        ):
            fail(f"{context}.contexts is invalid")
        if (
            not isinstance(ticks, list)
            or any(value not in CONDITION_TICKS for value in ticks)
            or len(ticks) != len(set(ticks))
        ):
            fail(f"{context}.ticks is invalid")
        if effect not in CONDITION_EFFECTS or cure not in CONDITION_CURES:
            fail(f"{context} effect or cure is invalid")
        if not isinstance(resistible, bool):
            fail(f"{context}.resistible must be boolean")
        magnitude = bounded_integer(condition, "magnitude", 0, 99)
        period = bounded_integer(condition, "period", 0, 99)
        represented_condition_effects.add(effect)
        context_set = set(contexts)
        tick_set = set(ticks)
        if condition_id == "none":
            if (
                contexts
                or ticks
                or effect != "none"
                or cure != "none"
                or resistible
                or magnitude != 0
                or period != 0
            ):
                fail("condition none metadata is invalid")
            continue
        if condition_id == "inspired":
            if (
                context_set != {"battle"}
                or tick_set != {"action"}
                or effect != "inspire"
                or cure != "none"
                or resistible
                or magnitude < 1
                or period != 1
            ):
                fail("condition inspired metadata is invalid")
            continue
        if (
            not contexts
            or not ticks
            or effect in {"none", "inspire"}
            or cure == "none"
            or not resistible
            or period < 1
        ):
            fail(f"{context} adverse lifecycle metadata is incomplete")
        if "step" in tick_set and "field" not in context_set:
            fail(f"{context} step ticks require a field context")
        if tick_set & {"turn", "round", "action"} and (
            "battle" not in context_set
        ):
            fail(f"{context} battle ticks require a battle context")
    if represented_condition_effects != set(CONDITION_EFFECTS):
        fail("conditions must represent every persistent effect family")
    condition_definitions = {
        condition["id"]: condition for condition in conditions
    }

    members = data["members"]
    if len(members) != PARTY_COUNT:
        fail(f"campaign must define exactly {PARTY_COUNT} party members")
    if [member["id"] for member in members] != [
        "pip", "mo", "dot", "beryl"
    ]:
        fail("party members must preserve the stable core order")
    roles: list[str] = []
    commands: list[str] = []
    for member in members:
        context = f"member {identifier(member, 'member')}"
        require_string(member, "name", context)
        roles.append(require_string(member, "role", context))
        commands.append(require_string(member, "command", context))
        require_string(member, "field_trait", context)
        stats = member.get("stats")
        if not isinstance(stats, dict) or set(stats) != set(STATS):
            fail(f"{context}.stats must define every core stat")
        for stat in STATS:
            validate_curve(
                stats[stat], f"{context}.stats.{stat}", minimum_base=1
            )
        hp_base = bounded_integer(member, "hp_base", 0, MAX_STAT)
        hp_scale = bounded_integer(member, "hp_per_vitality", 1, 20)
        pp_base = bounded_integer(member, "pp_base", 0, MAX_STAT)
        pp_scale = bounded_integer(member, "pp_per_intellect", 1, 20)
        bounded_integer(member, "evasion_bias", -20, 20)
        previous_stats = [0] * len(STATS)
        for level in range(1, MAX_LEVEL + 1):
            values = [
                curve_value(stats[stat], level)
                for stat in STATS
            ]
            if any(
                value < previous
                for value, previous in zip(values, previous_stats)
            ):
                fail(f"{context} stat curves must be monotonic")
            previous_stats = values
            vitality = values[STATS.index("vitality")]
            intellect = values[STATS.index("intellect")]
            if (
                hp_base + hp_scale * vitality > MAX_STAT
                or pp_base + pp_scale * intellect > MAX_STAT
            ):
                fail(f"{context} derived HP or PP exceeds the runtime bound")
    if len(set(roles)) != PARTY_COUNT or len(set(commands)) != PARTY_COUNT:
        fail("party roles and commands must be unique")
    for level in range(1, MAX_LEVEL + 1):
        vectors = [
            tuple(
                curve_value(member["stats"][stat], level)
                for stat in STATS
            )
            for member in members
        ]
        if len(set(vectors)) != PARTY_COUNT:
            fail("same-level party stat vectors must remain distinct")

    areas = data["areas"]
    if len(areas) < MIN_AREAS:
        fail(f"at least {MIN_AREAS} authored areas are required")
    if len(areas) > MAX_AREAS:
        fail(f"campaign cannot define more than {MAX_AREAS} areas")
    if len(data["enemies"]) < MIN_ENEMIES:
        fail(f"at least {MIN_ENEMIES} enemies are required")
    if len(data["groups"]) < MIN_GROUPS:
        fail(f"at least {MIN_GROUPS} encounter groups are required")
    if len(data["objects"]) < MIN_OBJECTS:
        fail(f"at least {MIN_OBJECTS} campaign objects are required")
    represented_area_kinds: set[str] = set()
    represented_environments: set[str] = set()
    represented_ambience_beds: set[str] = set()
    represented_music_tracks: set[str] = set()
    major_region_indices: list[int] = []
    for area_index, area in enumerate(areas):
        context = f"area {identifier(area, 'area')}"
        require_string(area, "name", context)
        require_string(area, "location", context)
        if area.get("kind") not in AREA_KINDS:
            fail(f"{context}.kind is invalid")
        if area.get("environment") not in ENVIRONMENT_PROFILES:
            fail(f"{context}.environment is invalid")
        if area.get("ambience") not in AREA_AMBIENCE_BEDS:
            fail(f"{context}.ambience is invalid")
        if area.get("music") not in AREA_MUSIC_TRACKS:
            fail(f"{context}.music is invalid")
        represented_area_kinds.add(area["kind"])
        represented_environments.add(area["environment"])
        represented_ambience_beds.add(area["ambience"])
        represented_music_tracks.add(area["music"])
        region = bounded_integer(area, "region", 0, len(areas) - 1)
        major_region = area.get("major_region")
        public_interior = area.get("public_interior")
        fast_travel = area.get("fast_travel")
        if (
            not isinstance(major_region, bool)
            or not isinstance(public_interior, bool)
            or not isinstance(fast_travel, bool)
        ):
            fail(f"{context} area-role metadata must be boolean")
        if major_region:
            major_region_indices.append(area_index)
            if region != area_index or not fast_travel or area_index >= 32:
                fail(
                    f"{context} major region metadata is invalid"
                )
        elif (
            fast_travel
            or not public_interior
            or area.get("kind") != "interior"
        ):
            fail(
                f"{context} reusable interior metadata is invalid"
            )
        if public_interior and area.get("kind") != "interior":
            fail(f"{context} public interior must use interior kind")
        start = area.get("start")
        destination = area.get("destination")
        rows = area.get("map")
        groups = area.get("encounter_groups")
        if not isinstance(start, list) or len(start) != 2 or not all(is_integer(v) for v in start):
            fail(f"{context}.start must contain two integers")
        if (
            not isinstance(rows, list)
            or not MIN_AREA_ROWS <= len(rows) <= MAX_AREA_ROWS
        ):
            fail(
                f"{context}.map must have between "
                f"{MIN_AREA_ROWS} and {MAX_AREA_ROWS} rows"
            )
        width = (
            len(rows[0])
            if rows and isinstance(rows[0], str)
            else 0
        )
        if not MIN_AREA_COLUMNS <= width <= MAX_AREA_COLUMNS:
            fail(
                f"{context}.map must have between "
                f"{MIN_AREA_COLUMNS} and {MAX_AREA_COLUMNS} columns"
            )
        for row in rows:
            if (
                not isinstance(row, str)
                or len(row) != width
                or set(row) - TILE_CHARS
            ):
                fail(f"{context} has an invalid map row")
        x, y = start
        if not area_contains(area, x, y) or rows[y][x] != ".":
            fail(f"{context}.start must identify open floor")
        if (
            not isinstance(destination, list)
            or len(destination) != 2
            or not all(is_integer(value) for value in destination)
        ):
            fail(f"{context}.destination must contain two integers")
        destination_x, destination_y = destination
        if (
            not area_contains(area, destination_x, destination_y)
            or rows[destination_y][destination_x] != "."
        ):
            fail(f"{context}.destination must identify open floor")
        bounded_integer(
            area, "destination_unlock_stage", 0, MAX_STAGE
        )
        if not isinstance(groups, list) or len(groups) > MAX_AREA_GROUPS or not all(is_integer(v) for v in groups):
            fail(f"{context}.encounter_groups is invalid")
        bounded_integer(area, "encounter_stride", 0, MAX_STAT)
    if major_region_indices != list(range(EXPECTED_MAJOR_REGIONS)):
        fail(
            "campaign must preserve twelve leading major regions"
        )
    for area_index, area in enumerate(areas):
        parent = area["region"]
        if not areas[parent]["major_region"]:
            fail(
                f"area {area['id']}.region must reference a major region"
            )
        if area["major_region"] != (parent == area_index):
            fail(
                f"area {area['id']} has inconsistent region ownership"
            )
    if represented_area_kinds != set(AREA_KINDS):
        fail("campaign areas must represent every world-space kind")
    if represented_environments != set(ENVIRONMENT_PROFILES):
        fail("campaign areas must represent every environment profile")
    if represented_ambience_beds != set(AREA_AMBIENCE_BEDS):
        fail("campaign areas must represent every ambience bed")
    if represented_music_tracks != set(AREA_MUSIC_TRACKS):
        fail("campaign areas must represent every music track")
    if [
        area["id"] for area in areas if area["ambience"] == "maple"
    ] != ["maple_loop"]:
        fail("the maple ambience bed belongs to Maple Loop alone")

    items = data["items"]
    if len(items) != EXPECTED_ITEMS:
        fail(f"campaign must define exactly {EXPECTED_ITEMS} inventory items")
    item_ids = {
        item["id"]: index
        for index, item in enumerate(items)
    }
    represented_families: set[str] = set()
    represented_policies: set[str] = set()
    for item_index, item in enumerate(items):
        context = f"item {identifier(item, 'item')}"
        require_string(item, "name", context)
        require_string(item, "description", context)
        kind = item.get("kind")
        family = item.get("family")
        policies = item.get("policies")
        if kind not in ITEM_KINDS:
            fail(f"{context}.kind is invalid")
        if family not in ITEM_FAMILIES:
            fail(f"{context}.family is invalid")
        represented_families.add(family)
        if (
            not isinstance(policies, list)
            or any(
                not isinstance(policy, str)
                or policy not in ITEM_POLICIES
                for policy in policies
            )
            or len(policies) != len(set(policies))
        ):
            fail(f"{context}.policies is invalid")
        policy_set = set(policies)
        represented_policies.update(policy_set)
        if {"consumable", "reusable"} <= policy_set:
            fail(f"{context} cannot be consumable and reusable")
        usable = bool({"field_use", "battle_use"} & policy_set)
        if usable != bool({"consumable", "reusable"} & policy_set):
            fail(f"{context} use and lifecycle policies contradict")
        price = bounded_integer(item, "price", 0, MAX_CASH)
        if "sellable" in policy_set and price == 0:
            fail(f"{context} sellable goods need a positive price")
        for field in ("power", "defense", "heal_hp", "heal_pp"):
            bounded_integer(item, field, 0, MAX_STAT)
        bounded_integer(item, "accuracy", 0, 100)
        bounded_integer(item, "evasion", 0, 95)
        bounded_integer(item, "resistance", 0, 95)
        immunities = item.get("condition_immunities", [])
        if (
            not isinstance(immunities, list)
            or any(
                not isinstance(condition, str)
                or condition not in EQUIPMENT_IMMUNITIES
                for condition in immunities
            )
            or len(immunities) != len(set(immunities))
        ):
            fail(f"{context}.condition_immunities is invalid")
        if not isinstance(item.get("cures_condition", False), bool):
            fail(f"{context}.cures_condition must be boolean")
        eligible_members = item.get("eligible_members", [])
        if kind in EQUIPMENT_KINDS:
            if (
                not isinstance(eligible_members, list)
                or not eligible_members
                or any(
                    not is_integer(member)
                    or member < 0
                    or member >= 4
                    for member in eligible_members
                )
                or len(eligible_members) != len(set(eligible_members))
            ):
                fail(f"{context}.eligible_members is invalid")
        elif "eligible_members" in item:
            fail(f"{context}.eligible_members is only valid for equipment")
        default_icon = item_index % 32
        bounded_integer(
            item, "icon_row", 0, 3, default_icon // 8
        )
        bounded_integer(
            item, "icon_column", 0, 7, default_icon % 8
        )
        accepted_modifier = item.get("accepted_modifier", "none")
        modifier_kind = item.get("modifier_kind", "none")
        if accepted_modifier not in MODIFIER_KINDS:
            fail(f"{context}.accepted_modifier is invalid")
        if modifier_kind not in MODIFIER_KINDS:
            fail(f"{context}.modifier_kind is invalid")
        modifier_percent = item.get("modifier_percent", [])
        if family == "modifier":
            if (
                modifier_kind == "none"
                or not isinstance(modifier_percent, list)
                or len(modifier_percent) != 4
                or any(
                    not is_integer(percent)
                    or percent < 0
                    or percent > 200
                    for percent in modifier_percent
                )
                or 0 not in modifier_percent
                or 100 not in modifier_percent
                or not any(percent > 100 for percent in modifier_percent)
            ):
                fail(f"{context}.modifier_percent is invalid")
        elif modifier_kind != "none" or "modifier_percent" in item:
            fail(f"{context} modifier effects require modifier family")
        transform_result = item.get("transform_result")
        transform_steps = bounded_integer(
            item, "transform_steps", 0, 255
        )
        repair_result = item.get("repair_result")
        repair_threshold = bounded_integer(
            item, "repair_threshold", 0, 255
        )
        if family == "recovery":
            if (
                kind != "consumable"
                or not (
                    integer(item, "heal_hp") > 0
                    or integer(item, "heal_pp") > 0
                    or item.get("cures_condition", False)
                )
                or not {
                    "field_use", "battle_use", "consumable"
                } <= policy_set
                or transform_result is not None
                or transform_steps != 0
                or repair_result is not None
                or repair_threshold != 0
            ):
                fail(f"{context} recovery metadata is invalid")
        elif family == "equipment":
            if (
                kind not in EQUIPMENT_KINDS
                or not {"field_use", "reusable"} <= policy_set
                or "battle_use" in policy_set
                or accepted_modifier != "none"
                or transform_result is not None
                or transform_steps != 0
                or repair_result is not None
                or repair_threshold != 0
            ):
                fail(f"{context} equipment family metadata is invalid")
        elif family == "key":
            if (
                kind != "key"
                or policy_set != {"delivery_restricted"}
                or accepted_modifier != "none"
                or transform_result is not None
                or transform_steps != 0
                or repair_result is not None
                or repair_threshold != 0
            ):
                fail(f"{context} key policy metadata is invalid")
        elif family == "modifier":
            if (
                kind != "consumable"
                or not {
                    "field_use", "battle_use", "consumable"
                } <= policy_set
                or accepted_modifier != "none"
                or transform_result is not None
                or transform_steps != 0
                or repair_result is not None
                or repair_threshold != 0
            ):
                fail(f"{context} modifier family metadata is invalid")
        elif family == "transforming":
            if (
                kind != "consumable"
                or usable
                or accepted_modifier != "none"
                or not isinstance(transform_result, str)
                or transform_result not in item_ids
                or transform_result == item["id"]
                or transform_steps < 1
                or repair_result is not None
                or repair_threshold != 0
            ):
                fail(f"{context} transformation metadata is invalid")
            if items[item_ids[transform_result]].get("family") != "recovery":
                fail(f"{context}.transform_result must be recovery goods")
        elif family == "gadget":
            if (
                kind != "consumable"
                or usable
                or accepted_modifier != "none"
                or transform_result is not None
                or transform_steps != 0
            ):
                fail(f"{context} gadget family metadata is invalid")
            if repair_result is None:
                if repair_threshold != 0:
                    fail(f"{context} repaired gadget has stray progress")
            elif (
                not isinstance(repair_result, str)
                or repair_result not in item_ids
                or repair_result == item["id"]
                or repair_threshold < 1
                or items[item_ids[repair_result]].get("family") != "gadget"
            ):
                fail(f"{context} repair metadata is invalid")
        if family != "recovery" and accepted_modifier != "none":
            fail(f"{context} accepted modifiers require recovery family")
    if represented_families != set(ITEM_FAMILIES):
        fail("campaign must represent every item family")
    if represented_policies != set(ITEM_POLICIES):
        fail("campaign must represent every item policy")

    role_techniques = data["role_techniques"]
    required_role_keys = {
        "id",
        "name",
        "description",
        "owner",
        "family",
        "tier",
        "unlock_level",
        "unlock_bond",
        "unlock_stage",
        "effect",
        "target",
        "power",
        "accuracy",
        "required_item",
    }
    if len(role_techniques) != ROLE_TECHNIQUE_COUNT:
        fail(
            "campaign must define exactly "
            f"{ROLE_TECHNIQUE_COUNT} role techniques"
        )
    owner_counts = [0] * PARTY_COUNT
    represented_role_effects: set[str] = set()
    previous_unlocks: list[tuple[int, int, int] | None] = [
        None
    ] * PARTY_COUNT
    for role_index, technique in enumerate(role_techniques):
        context = (
            f"role technique {identifier(technique, 'role technique')}"
        )
        if set(technique) != required_role_keys:
            fail(f"{context} keys do not match the role schema")
        require_string(technique, "name", context)
        require_string(technique, "description", context)
        owner = bounded_integer(
            technique, "owner", 0, PARTY_COUNT - 1
        )
        tier = bounded_integer(
            technique, "tier", 1, ROLE_TECHNIQUES_PER_MEMBER
        )
        family = require_string(technique, "family", context)
        effect = technique.get("effect")
        target = technique.get("target")
        required_item = technique.get("required_item")
        expected_owner = role_index // ROLE_TECHNIQUES_PER_MEMBER
        expected_tier = role_index % ROLE_TECHNIQUES_PER_MEMBER + 1
        if owner != expected_owner or tier != expected_tier:
            fail(
                "role techniques must preserve owner-major, "
                "contiguous tier order"
            )
        if family != members[owner]["command"].lower():
            fail(f"{context}.family must match its member command")
        if effect not in ROLE_EFFECTS:
            fail(f"{context}.effect is invalid")
        if target != ROLE_EFFECT_TARGETS[effect]:
            fail(f"{context}.target is incompatible with its effect")
        if effect in represented_role_effects:
            fail(f"{context}.effect must be represented exactly once")
        represented_role_effects.add(effect)
        level = bounded_integer(
            technique, "unlock_level", 1, MAX_LEVEL
        )
        bond = bounded_integer(
            technique, "unlock_bond", 0, MAX_BOND
        )
        stage = bounded_integer(
            technique, "unlock_stage", 0, MAX_STAGE
        )
        unlocks = (level, bond, stage)
        previous = previous_unlocks[owner]
        if previous is not None and (
            any(left < right for left, right in zip(unlocks, previous))
            or unlocks == previous
        ):
            fail(f"{context} unlock progression must increase")
        previous_unlocks[owner] = unlocks
        power = bounded_integer(technique, "power", 1, 99)
        accuracy = bounded_integer(
            technique, "accuracy", 0, 100
        )
        if target in {"one_ally", "all_allies"}:
            if accuracy != 0:
                fail(f"{context} ally technique accuracy must be zero")
        elif accuracy < 1:
            fail(f"{context} enemy technique accuracy must be positive")
        if effect == "courtesy_beeper":
            if (
                required_item != "courtesy_beeper"
                or required_item not in item_ids
                or items[item_ids[required_item]].get("family") !=
                    "gadget"
            ):
                fail(f"{context} requires the repaired courtesy gadget")
        elif required_item is not None:
            fail(f"{context} has an unexpected required item")
        if power < tier:
            fail(f"{context}.power is too small for its tier")
        owner_counts[owner] += 1
    if owner_counts != [ROLE_TECHNIQUES_PER_MEMBER] * PARTY_COUNT:
        fail("each party member must own three role techniques")
    if represented_role_effects != set(ROLE_EFFECTS):
        fail("campaign must represent every role effect family")

    movement_modes = data["movement_modes"]
    if len(movement_modes) != EXPECTED_MOVEMENT_MODES:
        fail(
            f"campaign must define exactly {EXPECTED_MOVEMENT_MODES} "
            "movement modes"
        )
    movement_kinds: list[str] = []
    all_area_indices = set(range(len(areas)))
    for mode in movement_modes:
        context = f"movement mode {identifier(mode, 'movement mode')}"
        require_string(mode, "name", context)
        kind = mode.get("kind")
        if kind not in MOVEMENT_KINDS:
            fail(f"{context}.kind is invalid")
        movement_kinds.append(kind)
        steps_per_input = bounded_integer(
            mode, "steps_per_input", 0, 3
        )
        required_stage = bounded_integer(
            mode, "required_stage", 0, MAX_STAGE
        )
        required_item = mode.get("required_item")
        area_indices = mode.get("areas")
        if (
            not isinstance(area_indices, list)
            or not area_indices
            or any(
                not is_integer(area_index)
                or area_index < 0
                or area_index >= len(areas)
                for area_index in area_indices
            )
            or len(area_indices) != len(set(area_indices))
        ):
            fail(f"{context}.areas is invalid")
        if required_item is not None:
            if (
                not isinstance(required_item, str)
                or required_item not in item_ids
            ):
                fail(f"{context}.required_item is unknown")
            if items[item_ids[required_item]]["kind"] != "key":
                fail(f"{context}.required_item must be a key item")
        if kind == "walk":
            if (
                steps_per_input != 1
                or required_stage != 0
                or required_item is not None
                or set(area_indices) != all_area_indices
            ):
                fail(f"{context} walking metadata is invalid")
        elif kind == "mount":
            if (
                steps_per_input < 2
                or required_stage < 1
                or required_item is None
            ):
                fail(f"{context} mount metadata is invalid")
        elif (
            steps_per_input != 0
            or required_stage < 1
            or required_item is None
            or set(area_indices) != all_area_indices
        ):
            fail(f"{context} travel metadata is invalid")
    if movement_kinds != ["walk", "mount", "travel"]:
        fail("movement modes must preserve walk, mount, travel order")

    hazards = data["hazards"]
    if len(hazards) < MIN_HAZARDS:
        fail(f"campaign must define at least {MIN_HAZARDS} field hazards")
    hazard_tiles: dict[str, dict] = {}
    for hazard in hazards:
        context = f"hazard {identifier(hazard, 'hazard')}"
        require_string(hazard, "name", context)
        tile = hazard.get("tile")
        effect = hazard.get("effect")
        condition = hazard.get("condition", "none")
        protection_item = hazard.get("protection_item")
        if (
            not isinstance(tile, str)
            or len(tile) != 1
            or tile not in HAZARD_TILE_CHARS
        ):
            fail(f"{context}.tile is invalid")
        if tile in hazard_tiles:
            fail(f"{context}.tile is already assigned")
        hazard_tiles[tile] = hazard
        if effect not in HAZARD_EFFECTS:
            fail(f"{context}.effect is invalid")
        power = bounded_integer(hazard, "power", 0, 99)
        if condition not in CONDITIONS:
            fail(f"{context}.condition is invalid")
        if effect == "damage":
            if power < 1 or condition != "none":
                fail(f"{context} damage metadata is invalid")
        elif effect == "damage_condition":
            if power < 1 or condition in {"none", "inspired"}:
                fail(f"{context} damage-condition metadata is invalid")
        elif effect == "condition":
            if power != 0 or condition in {"none", "inspired"}:
                fail(f"{context} condition metadata is invalid")
        elif power != 0 or condition != "none":
            fail(f"{context} cure metadata is invalid")
        if (
            effect in {"condition", "damage_condition"}
            and "field" not in condition_definitions[condition]["contexts"]
        ):
            fail(f"{context} field condition source lacks field context")
        if protection_item is not None:
            if not isinstance(protection_item, str) or protection_item not in item_ids:
                fail(f"{context}.protection_item is unknown")
            if items[item_ids[protection_item]]["kind"] == "consumable":
                fail(f"{context}.protection_item cannot be consumable")

    used_hazard_tiles = {
        tile
        for area in areas
        for row in area["map"]
        for tile in row
        if tile in HAZARD_TILE_CHARS
    }
    if used_hazard_tiles != set(hazard_tiles):
        fail("hazard tiles and authored hazard definitions do not match")
    for area in areas:
        area_tiles = set("".join(area["map"]))
        has_condition = any(
            tile in area_tiles
            and hazard["effect"] in {"condition", "damage_condition"}
            for tile, hazard in hazard_tiles.items()
        )
        has_cure = any(
            tile in area_tiles and hazard["effect"] == "cure"
            for tile, hazard in hazard_tiles.items()
        )
        if has_condition and not has_cure:
            fail(
                f"area {area['id']} has a condition hazard without a cure tile"
            )

    psi = data["psi"]
    owners = {0: 0, 1: 0, 2: 0, 3: 0}
    category_counts = {category: 0 for category in PSI_CATEGORIES}
    families: dict[str, list[dict]] = {}
    required_power_keys = {
        "id",
        "name",
        "description",
        "owner",
        "unlock_level",
        "unlock_bond",
        "unlock_stage",
        "resource",
        "cost",
        "consume",
        "category",
        "family",
        "tier",
        "contexts",
        "power",
        "effect",
        "target",
    }
    optional_power_keys = {"accuracy", "hits", "charges", "duration"}
    if len(psi) != PSI_COUNT:
        fail(f"campaign must define exactly {PSI_COUNT} PSI powers")
    for power in psi:
        context = f"psi {identifier(power, 'psi')}"
        if (
            not required_power_keys <= set(power)
            or set(power) - required_power_keys - optional_power_keys
        ):
            fail(f"{context} keys do not match the power schema")
        require_string(power, "name", context)
        require_string(power, "description", context)
        owner = integer(power, "owner", -1)
        effect = power.get("effect")
        target = power.get("target")
        category = power.get("category")
        resource = power.get("resource")
        consume = power.get("consume")
        family = require_string(power, "family", context)
        contexts = power.get("contexts")
        if owner not in owners or effect not in PSI_EFFECTS:
            fail(f"{context} owner or effect is invalid")
        if category not in PSI_CATEGORIES:
            fail(f"{context}.category is invalid")
        if resource not in PSI_RESOURCES:
            fail(f"{context}.resource is invalid")
        if consume not in PSI_CONSUME_POLICIES:
            fail(f"{context}.consume is invalid")
        if not family.replace("_", "").isalnum():
            fail(f"{context}.family must be an identifier")
        if (
            not isinstance(contexts, list)
            or not contexts
            or any(value not in PSI_CONTEXTS for value in contexts)
            or len(contexts) != len(set(contexts))
        ):
            fail(f"{context}.contexts is invalid")
        if target not in TARGET_MODES:
            fail(f"{context}.target is invalid")
        compatible_targets = (
            ALLY_TARGETS
            if effect in ALLY_EFFECTS
            else {"none"}
            if effect in NEUTRAL_EFFECTS
            else ENEMY_TARGETS
        )
        if target not in compatible_targets:
            fail(f"{context}.target is incompatible with {effect}")
        if effect in ALLY_EFFECTS and target == "none":
            fail(f"{context} ally effect requires an ally target")
        if effect in ENEMY_EFFECTS and target == "none":
            fail(f"{context} enemy effect requires an enemy target")
        if effect == "revive" and target not in {"one_ally", "all_allies"}:
            fail(f"{context} revive requires one or all allies")
        expected_effects = {
            "offense": {"damage"},
            "recovery": {"heal", "revive"},
            "status": {"mood", "sleep"},
            "defense": {
                "physical_shield",
                "ability_shield",
                "counter",
                "reflect",
            },
            "assist": {"cure", "inspire", "restore_pp"},
            "field": {"heal", "cure"},
            "teleport": {"recall", "travel"},
            "special": {"damage", "revive"},
        }
        if effect not in expected_effects[category]:
            fail(f"{context} effect is incompatible with {category}")
        context_set = set(contexts)
        if category in {"field", "teleport"} and context_set != {"field"}:
            fail(f"{context} {category} power must be field-only")
        if category not in {"field", "teleport", "recovery"} and (
            context_set != {"battle"}
        ):
            fail(f"{context} category has invalid runtime contexts")
        if "field" in context_set and effect not in {
            "heal",
            "cure",
            "revive",
            "recall",
            "travel",
        }:
            fail(f"{context} effect cannot resolve in the field")
        if "field" in context_set and consume != "on_effect":
            fail(f"{context} field use must consume PP only on effect")
        if effect in NEUTRAL_EFFECTS and (
            target != "none" or context_set != {"field"}
        ):
            fail(f"{context} travel metadata is invalid")
        owners[owner] += 1
        category_counts[category] += 1
        families.setdefault(family, []).append(power)
        bounded_integer(power, "unlock_level", 1, MAX_LEVEL)
        bounded_integer(power, "unlock_bond", 0, MAX_BOND)
        bounded_integer(power, "unlock_stage", 0, MAX_STAGE)
        bounded_integer(power, "tier", 1, 4)
        bounded_integer(power, "cost", 1, MAX_STAT)
        power_value = bounded_integer(power, "power", 0, MAX_STAT)
        accuracy = bounded_integer(power, "accuracy", 0, 100)
        hits = bounded_integer(power, "hits", 1, 3, 1)
        charges = bounded_integer(power, "charges", 0, 8)
        duration = bounded_integer(power, "duration", 0, 8)
        if effect in ENEMY_EFFECTS and accuracy < 1:
            fail(f"{context} offensive accuracy must be positive")
        if effect in ALLY_EFFECTS and accuracy != 0:
            fail(f"{context} ally accuracy must be zero")
        if hits > 1 and effect != "damage":
            fail(f"{context} multi-hit is only valid for damage")
        if effect in {
            "damage",
            "heal",
            "mood",
            "restore_pp",
            "revive",
        } and power_value < 1:
            fail(f"{context} powered effect must have positive power")
        if effect in {"physical_shield", "counter"}:
            if power_value < 1 or charges < 1 or duration != 0:
                fail(f"{context} charged defense metadata is invalid")
        elif effect == "ability_shield":
            if power_value < 1 or charges != 0 or duration < 1:
                fail(f"{context} duration defense metadata is invalid")
        elif effect == "reflect":
            if power_value != 0 or charges < 1 or duration != 0:
                fail(f"{context} reflection metadata is invalid")
        elif charges != 0 or duration != 0:
            fail(f"{context} non-defense metadata is invalid")
    if set(owners.values()) != {PSI_COUNT // PARTY_COUNT}:
        fail("each companion must define exactly eight PSI powers")
    if any(count < 2 for count in category_counts.values()):
        fail("every power category must define at least two PSI powers")
    four_tier_family = False
    for family, members in families.items():
        tiers = sorted(integer(power, "tier") for power in members)
        if tiers != list(range(1, len(tiers) + 1)):
            fail(f"psi family {family} tiers must be contiguous from one")
        if len({integer(power, "owner") for power in members}) != 1:
            fail(f"psi family {family} must have one owner")
        if len({power["category"] for power in members}) != 1:
            fail(f"psi family {family} must have one category")
        if len(members) == 4:
            ordered = sorted(members, key=lambda power: integer(power, "tier"))
            powers = [integer(power, "power") for power in ordered]
            accuracies = [integer(power, "accuracy") for power in ordered]
            costs = [integer(power, "cost") for power in ordered]
            breadths = [
                TARGET_BREADTH.get(power["target"], 0)
                for power in ordered
            ]
            if (
                any(left >= right for left, right in zip(powers, powers[1:]))
                or any(
                    left >= right
                    for left, right in zip(accuracies, accuracies[1:])
                )
                or any(left >= right for left, right in zip(costs, costs[1:]))
                or any(
                    left > right
                    for left, right in zip(breadths, breadths[1:])
                )
                or len(set(breadths)) < 3
            ):
                fail(
                    f"psi family {family} must improve power, target "
                    "breadth, reliability, and cost across four tiers"
                )
            four_tier_family = True
    if not four_tier_family:
        fail("one PSI family must demonstrate all four authored tiers")

    enemy_ai_profiles = data["enemy_ai_profiles"]
    if len(enemy_ai_profiles) < len(ENEMY_TARGET_POLICIES):
        fail(
            "enemy AI needs at least one reusable profile per "
            "target policy"
        )
    profile_ids = {
        profile["id"]: index
        for index, profile in enumerate(enemy_ai_profiles)
    }
    represented_targets: set[str] = set()
    represented_actions: set[str] = set()
    for profile in enemy_ai_profiles:
        context = f"enemy AI profile {identifier(profile, 'profile')}"
        if set(profile) != {
            "id", "target", "strike_weight",
            "mend_weight", "rally_weight",
        }:
            fail(f"{context} keys do not match the AI schema")
        target = profile.get("target")
        if target not in ENEMY_TARGET_POLICIES:
            fail(f"{context}.target is invalid")
        represented_targets.add(target)
        weights = {
            action: bounded_integer(
                profile, f"{action}_weight", 0, 100
            )
            for action in ("strike", "mend", "rally")
        }
        if sum(weights.values()) != 100 or weights["strike"] < 1:
            fail(f"{context} action weights must total 100 with a strike")
        represented_actions.update(
            action for action, weight in weights.items() if weight > 0
        )
    if represented_targets != set(ENEMY_TARGET_POLICIES):
        fail("enemy AI profiles must cover every target policy")
    if represented_actions != {"strike", "mend", "rally"}:
        fail("enemy AI profiles must cover every weighted action")

    enemies = data["enemies"]
    used_profiles: set[str] = set()
    represented_defeat_effects: set[str] = set()
    phased_enemies = 0
    for enemy in enemies:
        context = f"enemy {identifier(enemy, 'enemy')}"
        require_string(enemy, "name", context)
        immunities = enemy.get("psi_immunities", [])
        inflicts = enemy.get("inflicts", "none")
        ai_profile = enemy.get("ai_profile")
        phase_profile = enemy.get("phase_profile")
        defeat_effect = enemy.get("defeat_effect")
        if enemy.get("timing") not in TIMING:
            fail(f"{context} timing pattern is invalid")
        if inflicts not in CONDITIONS:
            fail(f"{context} condition is invalid")
        if enemy.get("attack_kind", "physical") not in ATTACK_KINDS:
            fail(f"{context} attack kind is invalid")
        if enemy.get("dispel", "none") not in DISPEL_KINDS:
            fail(f"{context} dispel kind is invalid")
        if (
            ai_profile not in profile_ids
            or phase_profile not in profile_ids
            or defeat_effect not in ENEMY_DEFEAT_EFFECTS
        ):
            fail(f"{context} AI or defeat metadata is invalid")
        used_profiles.update((ai_profile, phase_profile))
        represented_defeat_effects.add(defeat_effect)
        if (
            not isinstance(immunities, list)
            or any(
                not isinstance(effect, str) or effect not in ENEMY_EFFECTS
                for effect in immunities
            )
            or len(immunities) != len(set(immunities))
        ):
            fail(f"{context}.psi_immunities is invalid")
        bounded_integer(enemy, "max_hp", 1, MAX_STAT)
        mood = bounded_integer(enemy, "mood", 1, MAX_MOOD)
        bounded_integer(enemy, "attack", 0, MAX_STAT)
        bounded_integer(enemy, "defense", 0, MAX_STAT)
        bounded_integer(enemy, "speed", 1, MAX_STAT)
        bounded_integer(enemy, "accuracy", 1, 100)
        bounded_integer(enemy, "evasion", 0, 95)
        bounded_integer(enemy, "damage_variance", 0, 6)
        bounded_integer(enemy, "hits", 1, 3)
        status_chance = bounded_integer(enemy, "status_chance", 0, 95)
        bounded_integer(enemy, "status_resistance", 0, 95)
        bounded_integer(enemy, "surrender_threshold", 0, mood)
        phase_hp_percent = bounded_integer(
            enemy, "phase_hp_percent", 0, 99
        )
        support_power = bounded_integer(enemy, "support_power", 0, 99)
        defeat_power = bounded_integer(enemy, "defeat_power", 0, 99)
        if phase_profile != ai_profile:
            if phase_hp_percent < 1:
                fail(f"{context} phase profile needs an HP threshold")
            phased_enemies += 1
        elif phase_hp_percent != 0:
            fail(f"{context} has a threshold without a phase change")
        selected_profiles = (
            enemy_ai_profiles[profile_ids[ai_profile]],
            enemy_ai_profiles[profile_ids[phase_profile]],
        )
        if (
            any(
                profile["mend_weight"] > 0
                or profile["rally_weight"] > 0
                for profile in selected_profiles
            )
            and support_power < 1
        ):
            fail(f"{context} support AI needs positive support power")
        if (
            (defeat_effect == "none" and defeat_power != 0)
            or (defeat_effect != "none" and defeat_power < 1)
        ):
            fail(f"{context} defeat effect power is invalid")
        if inflicts == "none":
            if status_chance != 0:
                fail(f"{context} has status chance without a condition")
        elif (
            inflicts == "inspired"
            or "battle" not in condition_definitions[inflicts]["contexts"]
            or not condition_definitions[inflicts]["resistible"]
            or status_chance < 1
        ):
            fail(f"{context} battle condition source metadata is invalid")
    if used_profiles != set(profile_ids):
        fail("every enemy AI profile needs an authored user")
    if phased_enemies < 1:
        fail("enemy catalog needs at least one low-HP phase change")
    if represented_defeat_effects != set(ENEMY_DEFEAT_EFFECTS):
        fail("enemy catalog must cover every defeat effect")
    enemy_ids = {
        enemy["id"]: index for index, enemy in enumerate(enemies)
    }
    applied_conditions = {
        enemy.get("inflicts", "none")
        for enemy in enemies
        if enemy.get("inflicts", "none") != "none"
    } | {
        hazard.get("condition", "none")
        for hazard in hazards
        if hazard.get("condition", "none") != "none"
    }
    required_applied_conditions = set(CONDITIONS) - {"none", "inspired"}
    if applied_conditions != required_applied_conditions:
        fail("every adverse condition needs an authored apply source")

    battle_visual_profiles = data["battle_visual_profiles"]
    battle_visual_ids = {
        profile["id"]: index
        for index, profile in enumerate(battle_visual_profiles)
    }
    represented_visual_environments: set[str] = set()
    represented_visual_motifs: set[str] = set()
    for profile in battle_visual_profiles:
        context = (
            f"battle visual profile "
            f"{identifier(profile, 'battle visual profile')}"
        )
        if set(profile) != {"id", "name", "environment", "motif"}:
            fail(f"{context} keys do not match the visual schema")
        require_string(profile, "name", context)
        environment = profile.get("environment")
        motif = profile.get("motif")
        if environment not in ENVIRONMENT_PROFILES:
            fail(f"{context}.environment is invalid")
        if motif not in BATTLE_MOTIFS:
            fail(f"{context}.motif is invalid")
        represented_visual_environments.add(environment)
        represented_visual_motifs.add(motif)
    if represented_visual_environments != set(ENVIRONMENT_PROFILES):
        fail("battle visuals must cover every environment profile")
    if represented_visual_motifs != set(BATTLE_MOTIFS):
        fail("battle visuals must cover every motif")

    groups = data["groups"]
    used_battle_visuals: set[str] = set()
    for group in groups:
        context = f"group {identifier(group, 'group')}"
        members = group.get("enemies")
        join_family = require_string(group, "join_family", context)
        visual_profile = group.get("visual_profile")
        if not join_family.replace("_", "").isalnum():
            fail(f"{context}.join_family must be an identifier")
        if visual_profile not in battle_visual_ids:
            fail(f"{context}.visual_profile is invalid")
        used_battle_visuals.add(visual_profile)
        if not isinstance(members, list) or not 1 <= len(members) <= MAX_ENEMIES:
            fail(f"{context}.enemies must contain one to {MAX_ENEMIES} ids")
        if not all(
            isinstance(value, str) and value in enemy_ids
            for value in members
        ):
            fail(f"{context}.enemies contains an unknown enemy")
        bounded_integer(group, "cash", 0, MAX_CASH)
        bounded_integer(group, "xp", 0, MAX_CASH)
        for field in ("boss", "dangerous", "status_critical"):
            if not isinstance(group.get(field, False), bool):
                fail(f"{context}.{field} must be boolean")
        reinforcement = group.get("reinforcement")
        if reinforcement is not None:
            if (
                not isinstance(reinforcement, dict)
                or set(reinforcement) != {"enemy", "round"}
                or reinforcement.get("enemy") not in enemy_ids
            ):
                fail(f"{context}.reinforcement is invalid")
            bounded_integer(reinforcement, "round", 2, 20)
            if len(members) >= MAX_ENEMIES:
                fail(
                    f"{context} cannot reinforce a full opening group"
                )
    if used_battle_visuals != set(battle_visual_ids):
        fail("every battle visual profile needs an authored encounter")
    for area in areas:
        if not all(0 <= value < len(groups) for value in area["encounter_groups"]):
            fail(f"area {area['id']} references an unknown group")

    objects = data["objects"]
    flags: set[int] = set()
    positions: set[tuple[int, int, int]] = set()
    moved_positions: list[tuple[str, tuple[int, int, int]]] = []
    condition_references: list[tuple[str, int]] = []
    represented_object_roles: set[str] = set()
    arc_regions: set[int] = set()
    personal_callback_counts = {
        token: 0 for token in PERSONAL_CALLBACK_TOKENS
    }
    stocked_item_ids: set[str] = set()
    arc_count = 0
    for obj in objects:
        context = f"object {identifier(obj, 'object')}"
        area_index = integer(obj, "area", -1)
        position = obj.get("position")
        if area_index < 0 or area_index >= len(areas):
            fail(f"{context}.area is invalid")
        if not isinstance(position, list) or len(position) != 2 or not all(is_integer(v) for v in position):
            fail(f"{context}.position must contain two integers")
        x, y = position
        if (
            not area_contains(areas[area_index], x, y)
            or areas[area_index]["map"][y][x] not in OBJECT_TILE_CHARS
        ):
            fail(f"{context}.position does not identify an authored object tile")
        location = (area_index, x, y)
        if location in positions:
            fail(f"{context}.position is already occupied")
        positions.add(location)
        kind = obj.get("kind")
        script = obj.get("script")
        if kind not in OBJECT_KINDS or script not in SCRIPTS:
            fail(f"{context} kind or script is invalid")
        roles = obj.get("roles", [])
        if (
            not isinstance(roles, list)
            or not roles
            or len(roles) != len(set(roles))
            or any(
                not isinstance(role, str) or role not in OBJECT_ROLES
                for role in roles
            )
        ):
            if roles:
                fail(f"{context}.roles contains an invalid object role")
            roles = []
        represented_object_roles.update(roles)
        dialogue = obj.get("dialogue", [])
        if not isinstance(dialogue, list) or not 1 <= len(dialogue) <= MAX_DIALOGUE or not all(isinstance(v, str) and v for v in dialogue):
            fail(f"{context}.dialogue must contain one to {MAX_DIALOGUE} lines")
        bounded_integer(obj, "required_stage", 0, MAX_STAGE)
        set_stage = bounded_integer(obj, "set_stage", 0, MAX_STAGE)
        flag = bounded_integer(obj, "flag", -1, 63, -1)
        if flag >= 0:
            if flag in flags:
                fail(f"{context}.flag must be unique and below 64")
            flags.add(flag)
        if not isinstance(obj.get("once", False), bool):
            fail(f"{context}.once must be boolean")
        check_text = obj.get("check_text")
        if "check" in roles:
            if not isinstance(check_text, str) or not check_text:
                fail(f"{context} check role needs authored check_text")
        elif check_text is not None:
            fail(f"{context}.check_text requires the check role")
        blocked_text = obj.get("blocked_text")
        condition_flag = bounded_integer(
            obj, "condition_flag", -1, 63, -1
        )
        condition_set = obj.get("condition_set", True)
        if "conditional" in roles:
            if (
                condition_flag < 0
                or not isinstance(condition_set, bool)
                or not isinstance(blocked_text, str)
                or not blocked_text
            ):
                fail(
                    f"{context} conditional role needs a flag, "
                    "boolean state, and blocked_text"
                )
            condition_references.append((context, condition_flag))
        elif (
            condition_flag != -1
            or "condition_set" in obj
            or blocked_text is not None
        ):
            fail(
                f"{context} conditional metadata requires the "
                "conditional role"
            )
        use_item_id = obj.get("use_item")
        consume_item = obj.get("consume_item", False)
        if "item_use" in roles:
            if (
                not isinstance(use_item_id, str)
                or use_item_id not in item_ids
                or not isinstance(consume_item, bool)
            ):
                fail(
                    f"{context} item_use role needs a known item "
                    "and boolean consumption policy"
                )
        elif use_item_id is not None or "consume_item" in obj:
            fail(
                f"{context} item metadata requires the item_use role"
            )
        move_position = obj.get("move_position", [-1, -1])
        if (
            not isinstance(move_position, list)
            or len(move_position) != 2
            or not all(is_integer(value) for value in move_position)
        ):
            fail(f"{context}.move_position must contain two integers")
        if "movement" in roles:
            move_x, move_y = move_position
            if (
                flag < 0
                or obj.get("once", False)
                or not area_contains(
                    areas[area_index], move_x, move_y
                )
                or areas[area_index]["map"][move_y][move_x] != "."
                or move_position == position
            ):
                fail(
                    f"{context} movement role needs a reusable flag "
                    "and distinct open-floor destination"
                )
            moved_positions.append(
                (context, (area_index, move_x, move_y))
            )
        elif move_position != [-1, -1]:
            fail(
                f"{context}.move_position requires the movement role"
            )
        target = obj.get("target", [-1, 0, 0])
        if not isinstance(target, list) or len(target) != 3 or not all(is_integer(v) for v in target):
            fail(f"{context}.target must contain area, x, y")
        if obj.get("script") == "door":
            target_area, target_x, target_y = target
            if not (0 <= target_area < len(areas) and
                    area_contains(
                        areas[target_area], target_x, target_y
                    ) and
                    areas[target_area]["map"][target_y][target_x] == "."):
                fail(f"{context} door target is invalid")
        elif target != [-1, 0, 0]:
            fail(f"{context} has a target but is not a door")
        reward_item = bounded_integer(obj, "reward_item", -1, len(items) - 1, -1)
        encounter_group = bounded_integer(
            obj, "encounter_group", -1, len(groups) - 1, -1
        )
        bounded_integer(obj, "reward_cash", 0, MAX_CASH)
        if "talk" in roles and kind != "npc":
            fail(f"{context} talk role needs an NPC fixture")
        if "container" in roles and (
            flag < 0
            or obj.get("once") is not True
            or (reward_item < 0 and integer(obj, "reward_cash") == 0)
        ):
            fail(
                f"{context} container role needs a one-shot flag "
                "and an authored reward"
            )
        if "door" in roles and (
            kind != "door" or script != "door"
        ):
            fail(f"{context} door role needs door kind and script")
        if "switch" in roles and (
            flag < 0
            or obj.get("once") is not True
            or reward_item >= 0
            or integer(obj, "reward_cash") != 0
        ):
            fail(
                f"{context} switch role needs a one-shot state flag "
                "without a reward"
            )
        if "sequence" in roles and script != "ending":
            fail(
                f"{context} sequence role needs a campaign ending script"
            )
        actor = integer(obj, "actor", -1)
        if actor not in (-1, 0, 1, 2, 3):
            fail(f"{context}.actor is invalid")
        callbacks = obj.get("callbacks")
        if script == "arc":
            if (
                actor < 0
                or flag < 0
                or obj.get("once") is not True
                or set_stage != 0
                or not isinstance(callbacks, dict)
                or set(callbacks) != set(ARC_CALLBACK_KEYS)
                or any(
                    not isinstance(callbacks[key], str)
                    or not callbacks[key]
                    for key in ARC_CALLBACK_KEYS
                )
            ):
                fail(
                    f"{context} arc needs an actor, one-shot flag, "
                    "complete callbacks, and cannot advance chapter state"
                )
            arc_count += 1
            arc_regions.add(areas[area_index]["region"])
            for callback in callbacks.values():
                remaining = callback
                for token in PERSONAL_CALLBACK_TOKENS:
                    personal_callback_counts[token] += (
                        callback.count(token)
                    )
                    remaining = remaining.replace(token, "")
                if "{" in remaining or "}" in remaining:
                    fail(
                        f"{context}.callbacks contains an unknown "
                        "personal substitution"
                    )
        elif callbacks is not None:
            fail(f"{context}.callbacks is only valid for arcs")
        join_actor = integer(obj, "join_actor", -1)
        leave_actor = integer(obj, "leave_actor", -1)
        if join_actor not in (-1, 1, 2, 3):
            fail(f"{context}.join_actor is invalid")
        if leave_actor not in (-1, 1, 2, 3):
            fail(f"{context}.leave_actor is invalid")
        if join_actor >= 0 and leave_actor >= 0:
            fail(f"{context} cannot join and leave a member together")
        service_id = obj.get("service_id")
        service_price = bounded_integer(
            obj, "service_price", 0, MAX_CASH
        )
        service = SERVICES.get(service_id)
        stock = obj.get("stock", [])
        hints = obj.get("hints", [])
        if not isinstance(stock, list) or len(stock) > MAX_STORE_STOCK:
            fail(f"{context}.stock is invalid")
        if not isinstance(hints, list) or len(hints) > MAX_SERVICE_HINTS:
            fail(f"{context}.hints is invalid")
        if script == "shop":
            stock_ids: set[str] = set()
            if (
                kind != "shop"
                or service != "PLEB_SERVICE_STORE"
                or reward_item >= 0
                or encounter_group >= 0
                or not stock
            ):
                fail(f"{context} shop service metadata is invalid")
            for entry in stock:
                if not isinstance(entry, dict):
                    fail(f"{context}.stock entries must be objects")
                item_id = entry.get("item")
                if (
                    set(entry) != {"item", "buy_price", "sell_price"}
                    or not isinstance(item_id, str)
                    or item_id not in item_ids
                    or item_id in stock_ids
                    or "sellable" not in
                        items[item_ids[item_id]]["policies"]
                ):
                    fail(f"{context}.stock contains an invalid item")
                stock_ids.add(item_id)
                buy_price = bounded_integer(
                    entry, "buy_price", 1, MAX_CASH
                )
                sell_price = bounded_integer(
                    entry, "sell_price", 1, MAX_CASH
                )
                if sell_price > buy_price:
                    fail(f"{context}.stock refund exceeds purchase price")
            stocked_item_ids.update(stock_ids)
        elif script == "phone":
            if (
                kind != "phone"
                or service != "PLEB_SERVICE_CHECKPOINT"
                or service_price < 1
                or reward_item >= 0
                or encounter_group >= 0
            ):
                fail(f"{context} checkpoint service metadata is invalid")
        elif script == "rest":
            if (
                kind != "service"
                or service != "PLEB_SERVICE_LODGING"
                or service_price < 1
                or reward_item >= 0
                or encounter_group >= 0
            ):
                fail(f"{context} rest service metadata is invalid")
        elif script == "service":
            if (
                kind != "service"
                or service not in {
                    "PLEB_SERVICE_BANK",
                    "PLEB_SERVICE_STORAGE",
                    "PLEB_SERVICE_CLINIC",
                    "PLEB_SERVICE_SPECIALIST",
                    "PLEB_SERVICE_HINT",
                }
                or reward_item >= 0
                or encounter_group >= 0
            ):
                fail(f"{context} service metadata is invalid")
            if service in {
                "PLEB_SERVICE_CLINIC",
                "PLEB_SERVICE_SPECIALIST",
            }:
                if service_price < 1:
                    fail(f"{context} care service needs a price")
            elif service_price != 0:
                fail(f"{context} free service has an unexpected price")
            if service == "PLEB_SERVICE_HINT":
                if (
                    len(hints) < 3
                    or not all(
                        isinstance(hint, str) and hint for hint in hints
                    )
                ):
                    fail(f"{context} needs three to four authored hints")
            elif hints:
                fail(f"{context} has hints but is not a hint service")
        elif (
            service_id is not None
            or service_price != 0
            or stock
            or hints
        ):
            fail(f"{context} has service metadata without a service script")
        if script != "shop" and stock:
            fail(f"{context}.stock is only valid for shops")
        if service != "PLEB_SERVICE_HINT" and hints:
            fail(f"{context}.hints is only valid for hint services")
        if obj.get("script") == "boss" and encounter_group < 0:
            fail(f"{context} boss encounter is missing")
    if represented_object_roles != set(OBJECT_ROLES):
        missing = sorted(
            set(OBJECT_ROLES) - represented_object_roles
        )
        fail(
            "campaign needs one fixture for every object role: "
            + ", ".join(missing)
        )
    for context, condition_flag in condition_references:
        if condition_flag not in flags:
            fail(
                f"{context}.condition_flag does not reference "
                "an authored object state"
            )
    moved_locations: set[tuple[int, int, int]] = set()
    for context, location in moved_positions:
        if location in positions or location in moved_locations:
            fail(f"{context}.move_position is already occupied")
        moved_locations.add(location)
    referenced_boss_groups = {
        obj["encounter_group"]
        for obj in objects
        if obj.get("script") == "boss"
    }
    unreferenced_boss_groups = {
        group["id"]
        for index, group in enumerate(groups)
        if group.get("boss", False)
        and index not in referenced_boss_groups
    }
    if unreferenced_boss_groups:
        fail(
            "boss groups need authored world encounters: "
            + ", ".join(sorted(unreferenced_boss_groups))
        )
    sellable_item_ids = {
        item["id"] for item in items
        if "sellable" in item["policies"]
    }
    if stocked_item_ids != sellable_item_ids:
        missing = sorted(sellable_item_ids - stocked_item_ids)
        fail(
            "sellable goods need authored store stock: "
            + ", ".join(missing)
        )
    if (
        arc_count != EXPECTED_REGIONAL_ARCS
        or arc_regions != set(major_region_indices)
    ):
        fail(
            f"campaign requires {EXPECTED_REGIONAL_ARCS} arcs "
            "with at least one in every region"
        )
    for token, count in personal_callback_counts.items():
        if count < MIN_PERSONAL_CALLBACKS_PER_VALUE:
            fail(
                f"campaign needs at least "
                f"{MIN_PERSONAL_CALLBACKS_PER_VALUE} later callbacks "
                f"for personal value {token}"
            )
    public_interior_roles: set[str] = set()
    for area_index, area in enumerate(areas):
        if area["public_interior"]:
            for obj in objects:
                if obj["area"] != area_index:
                    continue
                script = obj["script"]
                service_id = obj.get("service_id")
                if script == "shop":
                    public_interior_roles.add("shop")
                if script == "phone":
                    public_interior_roles.add("save")
                if script == "rest" or service_id in {
                    "condition_clinic", "specialist_care",
                }:
                    public_interior_roles.add("recovery")
                if service_id == "parcel_storage":
                    public_interior_roles.add("storage")
                if service_id == "objective_hint":
                    public_interior_roles.add("hint")
                if script == "arc":
                    public_interior_roles.add("story")
        if area["major_region"]:
            continue
        entrances = [
            obj for obj in objects
            if obj["script"] == "door"
            and obj["area"] == area["region"]
            and obj.get("target", [-1])[0] == area_index
        ]
        exits = [
            obj for obj in objects
            if obj["script"] == "door"
            and obj["area"] == area_index
            and obj.get("target", [-1])[0] == area["region"]
        ]
        interactions = [
            obj for obj in objects if obj["area"] == area_index
        ]
        if (
            len(entrances) != 1
            or len(exits) != 1
            or len(interactions) < 6
        ):
            fail(
                f"public interior {area['id']} needs one regional "
                "entrance, one exit, and at least five local interactions"
            )
    if public_interior_roles != PUBLIC_INTERIOR_ROLES:
        missing = sorted(
            PUBLIC_INTERIOR_ROLES - public_interior_roles
        )
        fail(
            "public interiors need complete service-role coverage: "
            + ", ".join(missing)
        )

    field_enemies = data["field_enemies"]
    if not MIN_FIELD_ENEMIES <= len(field_enemies) <= MAX_FIELD_ENEMIES:
        fail(
            f"campaign requires {MIN_FIELD_ENEMIES} to "
            f"{MAX_FIELD_ENEMIES} field enemies"
        )
    field_positions: set[tuple[int, int, int]] = set()
    field_group_indices: set[int] = set()
    reserved_positions = set(positions)
    reserved_positions.update(moved_locations)
    reserved_positions.update(
        (area_index, area["start"][0], area["start"][1])
        for area_index, area in enumerate(areas)
    )
    reserved_positions.update(
        tuple(obj["target"])
        for obj in objects
        if obj.get("script") == "door"
    )
    reserved_positions.update(
        (area_index, area["destination"][0], area["destination"][1])
        for area_index, area in enumerate(areas)
    )
    for field_enemy in field_enemies:
        context = (
            f"field enemy {identifier(field_enemy, 'field enemy')}"
        )
        area_index = integer(field_enemy, "area", -1)
        group_indices = field_enemy.get("groups")
        position = field_enemy.get("position")
        if area_index < 0 or area_index >= len(areas):
            fail(f"{context}.area is invalid")
        if (
            not isinstance(position, list)
            or len(position) != 2
            or not all(is_integer(value) for value in position)
        ):
            fail(f"{context}.position must contain two integers")
        x, y = position
        if (
            not area_contains(areas[area_index], x, y)
            or areas[area_index]["map"][y][x] != "."
        ):
            fail(f"{context}.position must identify open floor")
        location = (area_index, x, y)
        if location in field_positions:
            fail(f"{context}.position is already occupied")
        if location in reserved_positions:
            fail(f"{context}.position is reserved for an object or transition")
        field_positions.add(location)
        if (
            not isinstance(group_indices, list)
            or not 1 <= len(group_indices) <= MAX_FIELD_GROUPS
            or any(not is_integer(value) for value in group_indices)
            or len(group_indices) != len(set(group_indices))
        ):
            fail(
                f"{context}.groups must contain one to "
                f"{MAX_FIELD_GROUPS} unique group indices"
            )
        for group_index in group_indices:
            if group_index < 0 or group_index >= len(groups):
                fail(f"{context}.groups references an unknown group")
            if groups[group_index].get("boss", False):
                fail(f"{context}.groups cannot reference a boss")
            field_group_indices.add(group_index)
        patrol_radius = bounded_integer(
            field_enemy, "patrol_radius", 1,
            area_width(areas[area_index]) +
            area_height(areas[area_index])
        )
        notice_radius = bounded_integer(
            field_enemy, "notice_radius", 1,
            area_width(areas[area_index]) +
            area_height(areas[area_index])
        )
        leash_radius = bounded_integer(
            field_enemy, "leash_radius", 1,
            area_width(areas[area_index]) +
            area_height(areas[area_index])
        )
        if not patrol_radius <= notice_radius <= leash_radius:
            fail(f"{context} radii must satisfy patrol <= notice <= leash")
        bounded_integer(field_enemy, "pace", 1, 8)
        bounded_integer(field_enemy, "flee_level", 1, MAX_LEVEL)
        bounded_integer(field_enemy, "respawn_steps", 1, 99)
    ordinary_group_indices = {
        group_index
        for group_index, group in enumerate(groups)
        if not group.get("boss", False)
    }
    if field_group_indices != ordinary_group_indices:
        fail(
            "every ordinary encounter group must have a visible field actor"
        )

    for area_index, area in enumerate(areas):
        reachable = {tuple(area["start"])}
        pending = list(reachable)
        while pending:
            current_x, current_y = pending.pop()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                next_x, next_y = current_x + dx, current_y + dy
                candidate = (next_x, next_y)
                if (candidate not in reachable and
                        area_contains(area, next_x, next_y) and
                        area["map"][next_y][next_x] not in "#~"):
                    reachable.add(candidate)
                    pending.append(candidate)
        for obj in objects:
            if obj["area"] == area_index and tuple(obj["position"]) not in reachable:
                fail(f"object {obj['id']} is unreachable from {area['id']}.start")
            if (
                obj["area"] == area_index
                and "movement" in obj.get("roles", [])
                and tuple(obj["move_position"]) not in reachable
            ):
                fail(
                    f"object {obj['id']} movement destination is "
                    f"unreachable from {area['id']}.start"
                )
        for field_enemy in field_enemies:
            if (
                field_enemy["area"] == area_index
                and tuple(field_enemy["position"]) not in reachable
            ):
                fail(
                    f"field enemy {field_enemy['id']} is unreachable "
                    f"from {area['id']}.start"
                )
        for y, row in enumerate(area["map"]):
            for x, tile in enumerate(row):
                if tile in HAZARD_TILE_CHARS and (x, y) not in reachable:
                    fail(
                        f"hazard tile {tile} is unreachable "
                        f"from {area['id']}.start"
                    )
        if tuple(area["destination"]) not in reachable:
            fail(
                f"destination for {area['id']} is unreachable "
                f"from {area['id']}.start"
            )
    validate_campaign(data)
    return data


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def curve_initializer(curve: dict) -> str:
    return (
        "{.base = "
        f"{integer(curve, 'base')}, .gain = {integer(curve, 'gain')}, "
        f".bend = {integer(curve, 'bend')}"
        "}"
    )


def emit(data: dict, source_bytes: bytes) -> str:
    lines = [
        "/* Generated by tools/compile_content.py; do not edit. */",
        "#ifndef PLEB_BOUND_GENERATED_CAMPAIGN_H",
        "#define PLEB_BOUND_GENERATED_CAMPAIGN_H",
        "",
    ]
    progression = data["progression"]
    lines.extend([
        "const pleb_progression_def PLEB_PROGRESSION = {",
        f"    .max_level = {progression['max_level']},",
        f"    .xp = {curve_initializer(progression['xp_curve'])},",
        "    .unconscious_xp_percent = "
        f"{progression['unconscious_xp_percent']},",
        f"    .catch_up_level_gap = {progression['catch_up_level_gap']},",
        "    .catch_up_xp_percent = "
        f"{progression['catch_up_xp_percent']}",
        "};",
        "",
        "const pleb_member_def PLEB_MEMBERS[] = {",
    ])
    for member in data["members"]:
        stats = ", ".join(
            curve_initializer(member["stats"][stat])
            for stat in STATS
        )
        lines.extend([
            "    {",
            f"        .id = {c_string(member['id'])}, "
            f".name = {c_string(member['name'])},",
            f"        .role = {c_string(member['role'])}, "
            f".command = {c_string(member['command'])},",
            f"        .field_trait = {c_string(member['field_trait'])},",
            f"        .stats = {{{stats}}},",
            f"        .hp_base = {member['hp_base']}, "
            f".hp_per_vitality = {member['hp_per_vitality']},",
            f"        .pp_base = {member['pp_base']}, "
            f".pp_per_intellect = {member['pp_per_intellect']},",
            f"        .evasion_bias = {member['evasion_bias']}",
            "    },",
        ])
    lines.extend([
        "};",
        f"const size_t PLEB_MEMBER_COUNT = {len(data['members'])}u;",
        "",
    ])
    item_ids = {
        item["id"]: index
        for index, item in enumerate(data["items"])
    }
    lines.append(
        "const pleb_role_technique_def PLEB_ROLE_TECHNIQUES[] = {"
    )
    for technique in data["role_techniques"]:
        required_item = technique["required_item"]
        lines.extend([
            "    {",
            f"        .id = {c_string(technique['id'])}, "
            f".name = {c_string(technique['name'])},",
            f"        .description = "
            f"{c_string(technique['description'])},",
            f"        .owner = {technique['owner']}, "
            f".family = {c_string(technique['family'])}, "
            f".tier = {technique['tier']},",
            f"        .unlock_level = {technique['unlock_level']}, "
            f".unlock_bond = {technique['unlock_bond']}, "
            f".unlock_stage = {technique['unlock_stage']},",
            f"        .effect = {ROLE_EFFECTS[technique['effect']]}, "
            f".target = {TARGET_MODES[technique['target']]},",
            f"        .power = {technique['power']}, "
            f".accuracy = {technique['accuracy']}, "
            f".required_item = "
            f"{item_ids[required_item] if required_item else -1}",
            "    },",
        ])
    lines.extend([
        "};",
        f"const size_t PLEB_ROLE_TECHNIQUE_DATA_COUNT = "
        f"{len(data['role_techniques'])}u;",
        "",
    ])
    lines.append("const pleb_condition_def PLEB_CONDITIONS[] = {")
    for condition in data["conditions"]:
        context_mask = " | ".join(
            CONDITION_CONTEXTS[value] for value in condition["contexts"]
        ) or "UINT32_C(0)"
        tick_mask = " | ".join(
            CONDITION_TICKS[value] for value in condition["ticks"]
        ) or "UINT32_C(0)"
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(condition['id'])}, "
            f".name = {c_string(condition['name'])},"
        )
        lines.append(
            f"        .description = {c_string(condition['description'])},"
        )
        lines.append(
            f"        .contexts = {context_mask}, .ticks = {tick_mask},"
        )
        lines.append(
            f"        .effect = {CONDITION_EFFECTS[condition['effect']]}, "
            f".cure = {CONDITION_CURES[condition['cure']]},"
        )
        lines.append(
            f"        .resistible = "
            f"{'true' if condition['resistible'] else 'false'}, "
            f".magnitude = {condition['magnitude']}, "
            f".period = {condition['period']}"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_CONDITION_DATA_COUNT = "
        f"{len(data['conditions'])}u;",
        "",
    ])
    areas = data["areas"]
    lines.append("const pleb_area_def PLEB_AREAS[] = {")
    for area in areas:
        groups = list(area["encounter_groups"]) + [-1] * (MAX_AREA_GROUPS - len(area["encounter_groups"]))
        rows = ", ".join(c_string(row) for row in area["map"])
        lines.append("    {")
        lines.append(f"        .id = {c_string(area['id'])}, .name = {c_string(area['name'])},")
        lines.append(f"        .location = {c_string(area['location'])},")
        lines.append(
            f"        .kind = {AREA_KINDS[area['kind']]}, "
            f".environment = "
            f"{ENVIRONMENT_PROFILES[area['environment']]},"
        )
        lines.append(
            f"        .ambience = "
            f"{AREA_AMBIENCE_BEDS[area['ambience']]}, "
            f".music = {AREA_MUSIC_TRACKS[area['music']]},"
        )
        lines.append(
            f"        .region = {area['region']}, "
            f".major_region = "
            f"{'true' if area['major_region'] else 'false'}, "
            f".public_interior = "
            f"{'true' if area['public_interior'] else 'false'}, "
            f".fast_travel = "
            f"{'true' if area['fast_travel'] else 'false'},"
        )
        lines.append(
            f"        .width = {area_width(area)}, "
            f".height = {area_height(area)},"
        )
        lines.append(f"        .tiles = {{{rows}}},")
        lines.append(f"        .start_x = {area['start'][0]}, .start_y = {area['start'][1]},")
        lines.append(
            f"        .destination_x = {area['destination'][0]}, "
            f".destination_y = {area['destination'][1]},"
        )
        lines.append(
            f"        .destination_unlock_stage = "
            f"{area['destination_unlock_stage']},"
        )
        lines.append(f"        .encounter_stride = {area['encounter_stride']},")
        lines.append(f"        .encounter_groups = {{{', '.join(map(str, groups))}}},")
        lines.append(f"        .encounter_group_count = {len(area['encounter_groups'])}")
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_AREA_COUNT = {len(areas)}u;", ""])

    lines.append("const pleb_item_def PLEB_ITEMS[] = {")
    for item_index, item in enumerate(data["items"]):
        default_icon = item_index % 32
        immunity_terms = [
            f"(UINT32_C(1) << {CONDITIONS[condition]})"
            for condition in item.get("condition_immunities", [])
        ]
        immunity_mask = " | ".join(immunity_terms) or "UINT32_C(0)"
        eligible_mask = sum(
            1 << member for member in item.get("eligible_members", [])
        )
        policy_terms = [
            ITEM_POLICIES[policy]
            for policy in item["policies"]
        ]
        policy_mask = " | ".join(policy_terms) or "UINT32_C(0)"
        modifier_percent = item.get("modifier_percent", [0, 0, 0, 0])
        transform_result = item.get("transform_result")
        repair_result = item.get("repair_result")
        lines.append("    {")
        lines.append(f"        .id = {c_string(item['id'])}, .name = {c_string(item['name'])},")
        lines.append(f"        .description = {c_string(item['description'])},")
        lines.append(
            f"        .kind = {ITEM_KINDS[item['kind']]}, "
            f".family = {ITEM_FAMILIES[item['family']]},"
        )
        lines.append(
            f"        .policies = {policy_mask}, "
            f".price = {integer(item, 'price')},"
        )
        lines.append(f"        .power = {integer(item, 'power')}, .defense = {integer(item, 'defense')},")
        lines.append(f"        .accuracy = {integer(item, 'accuracy')}, .evasion = {integer(item, 'evasion')},")
        lines.append(f"        .resistance = {integer(item, 'resistance')}, .condition_immunities = {immunity_mask},")
        lines.append(
            f"        .eligible_members = UINT32_C(0x{eligible_mask:08x}), "
            f".icon_row = "
            f"{integer(item, 'icon_row', default_icon // 8)}, "
            f".icon_column = "
            f"{integer(item, 'icon_column', default_icon % 8)},"
        )
        lines.append(f"        .heal_hp = {integer(item, 'heal_hp')}, .heal_pp = {integer(item, 'heal_pp')},")
        lines.append(
            f"        .accepted_modifier = "
            f"{MODIFIER_KINDS[item.get('accepted_modifier', 'none')]}, "
            f".modifier_kind = "
            f"{MODIFIER_KINDS[item.get('modifier_kind', 'none')]},"
        )
        lines.append(
            f"        .modifier_percent = "
            f"{{{', '.join(map(str, modifier_percent))}}},"
        )
        lines.append(
            f"        .transform_result = "
            f"{item_ids[transform_result] if transform_result else -1}, "
            f".transform_steps = {integer(item, 'transform_steps')},"
        )
        lines.append(
            f"        .repair_result = "
            f"{item_ids[repair_result] if repair_result else -1}, "
            f".repair_threshold = {integer(item, 'repair_threshold')},"
        )
        lines.append(f"        .cures_condition = {'true' if item.get('cures_condition', False) else 'false'}")
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_ITEM_COUNT = {len(data['items'])}u;", ""])

    lines.append("const pleb_psi_def PLEB_PSI[] = {")
    for power in data["psi"]:
        context_mask = " | ".join(
            PSI_CONTEXTS[value] for value in power["contexts"]
        )
        lines.append("    {")
        lines.append(f"        .id = {c_string(power['id'])}, .name = {c_string(power['name'])},")
        lines.append(f"        .description = {c_string(power['description'])},")
        lines.append(f"        .owner = {power['owner']}, .unlock_level = {power['unlock_level']},")
        lines.append(
            f"        .unlock_bond = {power['unlock_bond']}, "
            f".unlock_stage = {power['unlock_stage']},"
        )
        lines.append(
            f"        .resource = {PSI_RESOURCES[power['resource']]}, "
            f".cost = {power['cost']}, "
            f".consume = {PSI_CONSUME_POLICIES[power['consume']]},"
        )
        lines.append(
            f"        .category = {PSI_CATEGORIES[power['category']]}, "
            f".family = {c_string(power['family'])}, "
            f".tier = {power['tier']}, .contexts = {context_mask},"
        )
        lines.append(f"        .power = {integer(power, 'power')}, .accuracy = {integer(power, 'accuracy')},")
        lines.append(f"        .hits = {integer(power, 'hits', 1)}, .charges = {integer(power, 'charges')},")
        lines.append(f"        .duration = {integer(power, 'duration')}, .effect = {PSI_EFFECTS[power['effect']]},")
        lines.append(f"        .target = {TARGET_MODES[power['target']]}")
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_PSI_COUNT = {len(data['psi'])}u;", ""])

    enemy_ai_ids = {
        profile["id"]: index
        for index, profile in enumerate(data["enemy_ai_profiles"])
    }
    lines.append(
        "const pleb_enemy_ai_def PLEB_ENEMY_AI_PROFILES[] = {"
    )
    for profile in data["enemy_ai_profiles"]:
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(profile['id'])}, "
            f".target = "
            f"{ENEMY_TARGET_POLICIES[profile['target']]},"
        )
        lines.append(
            f"        .strike_weight = {profile['strike_weight']}, "
            f".mend_weight = {profile['mend_weight']}, "
            f".rally_weight = {profile['rally_weight']}"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_ENEMY_AI_PROFILE_COUNT = "
        f"{len(data['enemy_ai_profiles'])}u;",
        "",
    ])

    lines.append("const pleb_enemy_def PLEB_ENEMIES[] = {")
    for enemy in data["enemies"]:
        immunity_terms = [
            f"(UINT32_C(1) << {PSI_EFFECTS[effect]})"
            for effect in enemy.get("psi_immunities", [])
        ]
        immunity_mask = " | ".join(immunity_terms) or "UINT32_C(0)"
        lines.append("    {")
        lines.append(f"        .id = {c_string(enemy['id'])}, .name = {c_string(enemy['name'])},")
        lines.append(f"        .max_hp = {enemy['max_hp']}, .mood = {enemy['mood']},")
        lines.append(f"        .attack = {enemy['attack']}, .defense = {enemy['defense']}, .speed = {enemy['speed']},")
        lines.append(f"        .accuracy = {enemy['accuracy']}, .evasion = {enemy['evasion']},")
        lines.append(f"        .damage_variance = {enemy['damage_variance']}, .hits = {enemy['hits']},")
        lines.append(f"        .psi_immunities = {immunity_mask},")
        lines.append(f"        .attack_kind = {ATTACK_KINDS[enemy.get('attack_kind', 'physical')]},")
        lines.append(f"        .dispel = {DISPEL_KINDS[enemy.get('dispel', 'none')]},")
        lines.append(f"        .timing = {TIMING[enemy['timing']]}, .inflicts = {CONDITIONS[enemy.get('inflicts', 'none')]},")
        lines.append(f"        .status_chance = {enemy['status_chance']}, .status_resistance = {enemy['status_resistance']},")
        lines.append(
            f"        .surrender_threshold = "
            f"{enemy['surrender_threshold']},"
        )
        lines.append(
            f"        .ai_profile = "
            f"{enemy_ai_ids[enemy['ai_profile']]}, "
            f".phase_profile = "
            f"{enemy_ai_ids[enemy['phase_profile']]},"
        )
        lines.append(
            f"        .phase_hp_percent = "
            f"{enemy['phase_hp_percent']}, "
            f".support_power = {enemy['support_power']},"
        )
        lines.append(
            f"        .defeat_effect = "
            f"{ENEMY_DEFEAT_EFFECTS[enemy['defeat_effect']]}, "
            f".defeat_power = {enemy['defeat_power']}"
        )
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_ENEMY_COUNT = {len(data['enemies'])}u;", ""])

    battle_visual_ids = {
        profile["id"]: index
        for index, profile in enumerate(data["battle_visual_profiles"])
    }
    lines.append(
        "const pleb_battle_visual_def PLEB_BATTLE_VISUALS[] = {"
    )
    for profile in data["battle_visual_profiles"]:
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(profile['id'])}, "
            f".name = {c_string(profile['name'])},"
        )
        lines.append(
            f"        .environment = "
            f"{ENVIRONMENT_PROFILES[profile['environment']]}, "
            f".motif = {BATTLE_MOTIFS[profile['motif']]}"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_BATTLE_VISUAL_COUNT = "
        f"{len(data['battle_visual_profiles'])}u;",
        "",
    ])

    enemy_ids = {
        enemy["id"]: index
        for index, enemy in enumerate(data["enemies"])
    }
    lines.append("const pleb_group_def PLEB_GROUPS[] = {")
    for group in data["groups"]:
        members = [
            enemy_ids[enemy_id] for enemy_id in group["enemies"]
        ] + [-1] * (MAX_ENEMIES - len(group["enemies"]))
        reinforcement = group.get("reinforcement")
        reinforcement_enemy = (
            enemy_ids[reinforcement["enemy"]]
            if reinforcement is not None else -1
        )
        reinforcement_round = (
            reinforcement["round"]
            if reinforcement is not None else 0
        )
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(group['id'])}, "
            f".join_family = {c_string(group['join_family'])},"
        )
        lines.append(f"        .enemies = {{{', '.join(map(str, members))}}},")
        lines.append(f"        .enemy_count = {len(group['enemies'])}, .cash = {group['cash']},")
        lines.append(
            f"        .xp = {group['xp']}, "
            f".boss = {'true' if group.get('boss', False) else 'false'},"
        )
        lines.append(
            f"        .dangerous = "
            f"{'true' if group.get('dangerous', False) else 'false'}, "
            f".status_critical = "
            f"{'true' if group.get('status_critical', False) else 'false'},"
        )
        lines.append(
            f"        .visual_profile = "
            f"{battle_visual_ids[group['visual_profile']]},"
        )
        lines.append(
            f"        .reinforcement_enemy = {reinforcement_enemy}, "
            f".reinforcement_round = {reinforcement_round}"
        )
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_GROUP_COUNT = {len(data['groups'])}u;", ""])

    lines.append("const pleb_field_enemy_def PLEB_FIELD_ENEMIES[] = {")
    for field_enemy in data["field_enemies"]:
        groups = list(field_enemy["groups"]) + [-1] * (
            MAX_FIELD_GROUPS - len(field_enemy["groups"])
        )
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(field_enemy['id'])}, "
            f".area = {field_enemy['area']},"
        )
        lines.append(
            f"        .x = {field_enemy['position'][0]}, "
            f".y = {field_enemy['position'][1]},"
        )
        lines.append(
            f"        .groups = {{{', '.join(map(str, groups))}}}, "
            f".group_count = {len(field_enemy['groups'])},"
        )
        lines.append(
            f"        .patrol_radius = {field_enemy['patrol_radius']}, "
            f".notice_radius = {field_enemy['notice_radius']}, "
            f".leash_radius = {field_enemy['leash_radius']},"
        )
        lines.append(
            f"        .pace = {field_enemy['pace']}, "
            f".flee_level = {field_enemy['flee_level']}, "
            f".respawn_steps = {field_enemy['respawn_steps']}"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_FIELD_ENEMY_COUNT = "
        f"{len(data['field_enemies'])}u;",
        "",
    ])

    lines.append("const pleb_movement_mode_def PLEB_MOVEMENT_MODES[] = {")
    for mode in data["movement_modes"]:
        required_item = mode.get("required_item")
        required_index = (
            item_ids[required_item]
            if required_item is not None
            else -1
        )
        area_mask = sum(
            1 << area_index for area_index in mode["areas"]
        )
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(mode['id'])}, "
            f".name = {c_string(mode['name'])},"
        )
        lines.append(
            f"        .kind = {MOVEMENT_KINDS[mode['kind']]}, "
            f".steps_per_input = {mode['steps_per_input']},"
        )
        lines.append(
            f"        .required_stage = {mode['required_stage']}, "
            f".required_item = {required_index}, "
            f".area_mask = UINT64_C(0x{area_mask:016x})"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_MOVEMENT_MODE_DATA_COUNT = "
        f"{len(data['movement_modes'])}u;",
        "",
    ])

    lines.append("const pleb_hazard_def PLEB_HAZARDS[] = {")
    for hazard in data["hazards"]:
        protection_item = hazard.get("protection_item")
        protection_index = (
            item_ids[protection_item]
            if protection_item is not None
            else -1
        )
        lines.append("    {")
        lines.append(
            f"        .id = {c_string(hazard['id'])}, "
            f".name = {c_string(hazard['name'])}, "
            f".tile = '{hazard['tile']}',"
        )
        lines.append(
            f"        .effect = {HAZARD_EFFECTS[hazard['effect']]}, "
            f".power = {integer(hazard, 'power')},"
        )
        lines.append(
            f"        .condition = "
            f"{CONDITIONS[hazard.get('condition', 'none')]}, "
            f".protection_item = {protection_index}"
        )
        lines.append("    },")
    lines.extend([
        "};",
        f"const size_t PLEB_HAZARD_COUNT = {len(data['hazards'])}u;",
        "",
    ])

    lines.append("const pleb_object_def PLEB_OBJECTS[] = {")
    for obj in data["objects"]:
        target = obj.get("target", [-1, 0, 0])
        move_position = obj.get("move_position", [-1, -1])
        roles = obj.get("roles", [])
        roles_c = " | ".join(
            OBJECT_ROLES[role] for role in roles
        ) if roles else "UINT32_C(0)"
        use_item = obj.get("use_item")
        use_item_index = (
            item_ids[use_item] if use_item is not None else -1
        )
        dialogue = list(obj["dialogue"]) + [None] * (MAX_DIALOGUE - len(obj["dialogue"]))
        dialogue_c = ", ".join("NULL" if line is None else c_string(line) for line in dialogue)
        stock = list(obj.get("stock", []))
        stock_c = [
            (
                f"{{.item = {item_ids[entry['item']]}, "
                f".buy_price = {entry['buy_price']}, "
                f".sell_price = {entry['sell_price']}}}"
            )
            for entry in stock
        ]
        stock_c.extend(
            "{.item = -1, .buy_price = 0, .sell_price = 0}"
            for _ in range(MAX_STORE_STOCK - len(stock_c))
        )
        hints = list(obj.get("hints", []))
        hints_c = [
            c_string(hint) for hint in hints
        ] + ["NULL"] * (MAX_SERVICE_HINTS - len(hints))
        callbacks = obj.get("callbacks")
        callbacks_c = (
            [c_string(callbacks[key]) for key in ARC_CALLBACK_KEYS]
            if isinstance(callbacks, dict)
            else ["NULL"] * len(ARC_CALLBACK_KEYS)
        )
        lines.append("    {")
        lines.append(f"        .id = {c_string(obj['id'])}, .area = {obj['area']},")
        lines.append(f"        .x = {obj['position'][0]}, .y = {obj['position'][1]},")
        lines.append(f"        .kind = {OBJECT_KINDS[obj['kind']]}, .script = {SCRIPTS[obj['script']]},")
        lines.append(
            f"        .roles = {roles_c}, "
            f".check_text = "
            f"{c_string(obj['check_text']) if obj.get('check_text') else 'NULL'},"
        )
        lines.append(
            f"        .use_item = {use_item_index}, "
            f".consume_item = "
            f"{'true' if obj.get('consume_item', False) else 'false'},"
        )
        lines.append(
            f"        .condition_flag = "
            f"{integer(obj, 'condition_flag', -1)}, "
            f".condition_set = "
            f"{'true' if obj.get('condition_set', True) else 'false'},"
        )
        lines.append(
            f"        .blocked_text = "
            f"{c_string(obj['blocked_text']) if obj.get('blocked_text') else 'NULL'}, "
            f".move_x = {move_position[0]}, "
            f".move_y = {move_position[1]},"
        )
        lines.append(f"        .required_stage = {integer(obj, 'required_stage')}, .set_stage = {integer(obj, 'set_stage')},")
        lines.append(f"        .flag = {integer(obj, 'flag', -1)}, .once = {'true' if obj.get('once', False) else 'false'},")
        lines.append(f"        .target_area = {target[0]}, .target_x = {target[1]}, .target_y = {target[2]},")
        lines.append(f"        .reward_item = {integer(obj, 'reward_item', -1)}, .reward_cash = {integer(obj, 'reward_cash')},")
        lines.append(f"        .actor = {integer(obj, 'actor', -1)},")
        lines.append(f"        .join_actor = {integer(obj, 'join_actor', -1)}, .leave_actor = {integer(obj, 'leave_actor', -1)},")
        lines.append(f"        .encounter_group = {integer(obj, 'encounter_group', -1)},")
        lines.append(
            f"        .service_id = "
            f"{c_string(obj['service_id']) if obj.get('service_id') else 'NULL'}, "
            f".service = "
            f"{SERVICES.get(obj.get('service_id'), 'PLEB_SERVICE_NONE')}, "
            f".service_price = {integer(obj, 'service_price')},"
        )
        lines.append(
            f"        .stock = {{{', '.join(stock_c)}}}, "
            f".stock_count = {len(stock)},"
        )
        lines.append(
            f"        .hints = {{{', '.join(hints_c)}}}, "
            f".hint_count = {len(hints)},"
        )
        lines.append(
            f"        .dialogue = {{{dialogue_c}}}, "
            f".dialogue_count = {len(obj['dialogue'])},"
        )
        lines.append(
            f"        .callbacks = {{{', '.join(callbacks_c)}}}, "
            f".callback_count = "
            f"{len(ARC_CALLBACK_KEYS) if callbacks is not None else 0}"
        )
        lines.append("    },")
    lines.extend(["};", f"const size_t PLEB_OBJECT_COUNT = {len(data['objects'])}u;", ""])

    campaign = data["campaign"]
    campaign_flag_ids = {
        value: index for index, value in enumerate(campaign["flags"])
    }
    campaign_variable_ids = {
        value: index for index, value in enumerate(campaign["variables"])
    }
    campaign_milestone_ids = {
        record["id"]: index
        for index, record in enumerate(campaign["milestones"])
    }
    campaign_program_ids = {
        record["id"]: index
        for index, record in enumerate(campaign["programs"])
    }
    area_ids = {
        record["id"]: index for index, record in enumerate(data["areas"])
    }
    group_ids = {
        record["id"]: index for index, record in enumerate(data["groups"])
    }
    condition_ids = {
        record["id"]: index
        for index, record in enumerate(data["conditions"])
    }
    cinematic_ids = {
        value: index
        for index, value in enumerate(CAMPAIGN_CINEMATIC_IDS)
    }

    lines.extend([
        "const char *const PLEB_CAMPAIGN_FLAGS[] = {",
        "    " + ", ".join(
            c_string(value) for value in campaign["flags"]
        ),
        "};",
        f"const size_t PLEB_CAMPAIGN_FLAG_COUNT = "
        f"{len(campaign['flags'])}u;",
        "",
        "const char *const PLEB_CAMPAIGN_VARIABLES[] = {",
        "    " + ", ".join(
            c_string(value) for value in campaign["variables"]
        ),
        "};",
        f"const size_t PLEB_CAMPAIGN_VARIABLE_COUNT = "
        f"{len(campaign['variables'])}u;",
        "",
        "const pleb_campaign_milestone_def PLEB_CAMPAIGN_MILESTONES[] = {",
    ])
    for milestone in campaign["milestones"]:
        prerequisite_mask = sum(
            1 << campaign_milestone_ids[value]
            for value in milestone["prerequisites"]
        )
        lines.extend([
            "    {",
            f"        .id = {c_string(milestone['id'])}, "
            f".name = {c_string(milestone['name'])},",
            f"        .objective = {c_string(milestone['objective'])},",
            f"        .prerequisites = "
            f"UINT32_C(0x{prerequisite_mask:08x}), "
            f".program = {campaign_program_ids[milestone['program']]}",
            "    },",
        ])
    lines.extend([
        "};",
        f"const size_t PLEB_CAMPAIGN_MILESTONE_COUNT = "
        f"{len(campaign['milestones'])}u;",
        "",
        "const pleb_campaign_program_def PLEB_CAMPAIGN_PROGRAMS[] = {",
    ])
    for program in campaign["programs"]:
        lines.extend([
            "    {",
            f"        .id = {c_string(program['id'])}, "
            f".skippable = {'true' if program['skippable'] else 'false'},",
            "        .instructions = {",
        ])
        for instruction in program["instructions"]:
            op = instruction["op"]
            fields = [f".opcode = {CAMPAIGN_OPCODES[op]}"]
            if op == "dialogue":
                fields.append(f".text = {c_string(instruction['text'])}")
            elif op == "camera":
                fields.extend([
                    f".a = {instruction['offset'][0]}",
                    f".b = {instruction['offset'][1]}",
                    f".c = {instruction['ticks']}",
                ])
            elif op == "wait":
                fields.append(f".a = {instruction['ticks']}")
            elif op == "audio":
                fields.append(f".a = {CAMPAIGN_AUDIO[instruction['cue']]}")
            elif op == "effect":
                fields.extend([
                    f".a = {CAMPAIGN_EFFECTS[instruction['effect']]}",
                    f".b = {instruction['ticks']}",
                ])
            elif op == "cinematic":
                fields.append(f".a = {cinematic_ids[instruction['id']]}")
            elif op in {"join_party", "leave_party"}:
                fields.append(f".a = {instruction['actor']}")
            elif op in {"set_flag", "clear_flag"}:
                fields.append(
                    f".a = {campaign_flag_ids[instruction['flag']]}"
                )
            elif op in {"set_variable", "add_variable"}:
                fields.extend([
                    f".a = "
                    f"{campaign_variable_ids[instruction['variable']]}",
                    f".b = {instruction['value']}",
                ])
            elif op == "set_stage":
                fields.append(f".a = {instruction['stage']}")
            elif op == "milestone":
                fields.append(
                    f".a = {campaign_milestone_ids[instruction['id']]}"
                )
            elif op == "discover_destination":
                fields.append(f".a = {area_ids[instruction['area']]}")
            elif op == "choice":
                fields.extend([
                    f".a = "
                    f"{campaign_variable_ids[instruction['variable']]}",
                    f".b = {instruction['values'][0]}",
                    f".c = {instruction['values'][1]}",
                    f".text = {c_string(instruction['labels'][0])}",
                    f".alternate = {c_string(instruction['labels'][1])}",
                ])
            elif op == "give_item":
                fields.extend([
                    f".a = {item_ids[instruction['item']]}",
                    f".b = {instruction['actor']}",
                ])
            elif op == "set_condition":
                fields.extend([
                    f".a = {instruction['actor']}",
                    f".b = {condition_ids[instruction['condition']]}",
                ])
            elif op == "move":
                fields.extend([
                    f".a = {instruction['position'][0]}",
                    f".b = {instruction['position'][1]}",
                ])
            elif op == "transition":
                fields.extend([
                    f".a = {area_ids[instruction['area']]}",
                    f".b = {instruction['position'][0]}",
                    f".c = {instruction['position'][1]}",
                ])
            elif op == "battle":
                fields.append(f".a = {group_ids[instruction['group']]}")
            elif op == "give_cash":
                fields.append(f".a = {instruction['amount']}")
            lines.append("            {" + ", ".join(fields) + "},")
        lines.extend([
            "        },",
            f"        .instruction_count = {len(program['instructions'])}",
            "    },",
        ])
    lines.extend([
        "};",
        f"const size_t PLEB_CAMPAIGN_PROGRAM_COUNT = "
        f"{len(campaign['programs'])}u;",
        "",
        "const pleb_campaign_overlay_def PLEB_CAMPAIGN_OVERLAYS[] = {",
    ])
    for overlay in campaign["overlays"]:
        require_mask = sum(
            1 << campaign_milestone_ids[value]
            for value in overlay["requires"]
        )
        forbid_mask = sum(
            1 << campaign_milestone_ids[value]
            for value in overlay["forbids"]
        )
        lines.extend([
            "    {",
            f"        .id = {c_string(overlay['id'])}, "
            f".area = {area_ids[overlay['area']]}, "
            f".x = {overlay['position'][0]}, "
            f".y = {overlay['position'][1]},",
            f"        .base_tile = '{overlay['base_tile']}', "
            f".tile = '{overlay['tile']}', "
            f".requires = UINT32_C(0x{require_mask:08x}), "
            f".forbids = UINT32_C(0x{forbid_mask:08x})",
            "    },",
        ])
    lines.extend([
        "};",
        f"const size_t PLEB_CAMPAIGN_OVERLAY_COUNT = "
        f"{len(campaign['overlays'])}u;",
        "",
    ])
    lines.append(f"const uint32_t PLEB_CONTENT_CRC = UINT32_C(0x{zlib.crc32(source_bytes) & 0xffffffff:08x});")
    lines.extend(["", "#endif", ""])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check and args.output is not None:
        parser.error("--check does not accept an output path")
    if not args.check and args.output is None:
        parser.error("an output path is required unless --check is used")
    try:
        source_bytes = args.source.read_bytes()
        data = validate(json.loads(source_bytes))
        generated = emit(data, source_bytes)
    except (OSError, json.JSONDecodeError, ValueError) as exc:
        print(f"content error: {exc}", file=sys.stderr)
        return 1
    if args.check:
        print(
            "PASS campaign "
            f"members={len(data['members'])} "
            f"roles={len(data['role_techniques'])} "
            f"areas={len(data['areas'])} objects={len(data['objects'])} "
            f"items={len(data['items'])} psi={len(data['psi'])} "
            f"enemies={len(data['enemies'])} groups={len(data['groups'])} "
            f"field={len(data['field_enemies'])} "
            f"movement={len(data['movement_modes'])} "
            f"hazards={len(data['hazards'])} "
            f"crc={zlib.crc32(source_bytes) & 0xffffffff:08x}"
        )
        return 0
    assert args.output is not None
    args.output.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{args.output.name}.", dir=args.output.parent
    )
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8") as output:
            output.write(generated)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary_name, args.output)
    except BaseException:
        try:
            os.unlink(temporary_name)
        except FileNotFoundError:
            pass
        raise
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
