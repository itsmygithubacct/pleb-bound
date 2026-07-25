#!/usr/bin/env python3
"""Validate the deterministic local campaign-profile telemetry report."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_REPORT = ROOT / "build" / "campaign-profile-report.json"
EXPECTED_CONTENT_CRC = "27556b27"
EXPECTED_REPORT_HASH = "ce1b6dfe"
PROFILE_IDS = [
    "ordinary",
    "low_level",
    "completionist",
    "condition_heavy",
]
PROFILE_SEEDS = [
    0x504C4201,
    0x504C4202,
    0x504C4203,
    0x504C4204,
]
CATEGORIES = [
    "encounter_approach",
    "rolling_rescue",
    "resources",
    "mood_outcome",
    "inventory_friction",
    "defeat",
    "progression",
]
HASH_PATTERN = re.compile(r"^[0-9a-f]{8}$")
TOP_LEVEL_KEYS = {
    "schema",
    "schema_version",
    "content_crc",
    "report_hash",
    "fixed_seed",
    "privacy",
    "categories",
    "profiles",
}
PROFILE_KEYS = {
    "id",
    "seed",
    "completed",
    "state_hash",
    "encounter_approach",
    "rolling_rescues",
    "resources",
    "mood_outcome",
    "inventory_friction",
    "defeats",
    "progression",
    "conditions",
    "save_roundtrips",
}


def fail(message: str) -> None:
    raise ValueError(message)


def exact_keys(value: object, expected: set[str], context: str) -> dict:
    if not isinstance(value, dict) or set(value) != expected:
        fail(f"{context} keys do not match the telemetry schema")
    return value


def nonnegative_int(value: object, context: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < 0:
        fail(f"{context} must be a nonnegative integer")
    return value


def hash_value(value: object, context: str) -> str:
    if not isinstance(value, str) or not HASH_PATTERN.fullmatch(value):
        fail(f"{context} must be an eight-digit lowercase hex value")
    return value


def validate_profile(record: object, index: int) -> dict[str, int]:
    profile = exact_keys(record, PROFILE_KEYS, f"profile {index}")
    expected_id = PROFILE_IDS[index]
    if profile["id"] != expected_id:
        fail(f"profile {index} must use fixed id {expected_id!r}")
    if profile["seed"] != PROFILE_SEEDS[index]:
        fail(f"{expected_id} does not use its fixed seed")
    if profile["completed"] is not True:
        fail(f"{expected_id} did not reach the ending")
    hash_value(profile["state_hash"], f"{expected_id} state_hash")

    approach = exact_keys(
        profile["encounter_approach"],
        {"total", "normal", "party_opening", "enemy_ambush"},
        f"{expected_id} encounter_approach",
    )
    approach_values = {
        key: nonnegative_int(
            approach[key], f"{expected_id} encounter_approach.{key}"
        )
        for key in approach
    }
    if approach_values["total"] != (
        approach_values["normal"]
        + approach_values["party_opening"]
        + approach_values["enemy_ambush"]
    ):
        fail(f"{expected_id} encounter approach counts do not sum")
    if approach_values["normal"] < 1:
        fail(f"{expected_id} must include a normal encounter approach")

    resources = exact_keys(
        profile["resources"],
        {"pp_spent", "goods_used"},
        f"{expected_id} resources",
    )
    mood = exact_keys(
        profile["mood_outcome"],
        {"surrenders", "forceful_victories"},
        f"{expected_id} mood_outcome",
    )
    inventory = exact_keys(
        profile["inventory_friction"],
        {"rejected_transfers"},
        f"{expected_id} inventory_friction",
    )
    progression = exact_keys(
        profile["progression"],
        {
            "milestone_mask",
            "level_gain",
            "final_level_sum",
            "optional_stories",
            "optional_bosses",
        },
        f"{expected_id} progression",
    )
    conditions = exact_keys(
        profile["conditions"],
        {"applied", "cured"},
        f"{expected_id} conditions",
    )
    if progression["milestone_mask"] != "000000ff":
        fail(f"{expected_id} did not complete every milestone")

    values = {
        "encounters": approach_values["total"],
        "normal": approach_values["normal"],
        "party_opening": approach_values["party_opening"],
        "enemy_ambush": approach_values["enemy_ambush"],
        "rolling_rescues": nonnegative_int(
            profile["rolling_rescues"],
            f"{expected_id} rolling_rescues",
        ),
        "pp_spent": nonnegative_int(
            resources["pp_spent"], f"{expected_id} resources.pp_spent"
        ),
        "goods_used": nonnegative_int(
            resources["goods_used"], f"{expected_id} resources.goods_used"
        ),
        "surrenders": nonnegative_int(
            mood["surrenders"], f"{expected_id} mood_outcome.surrenders"
        ),
        "forceful_victories": nonnegative_int(
            mood["forceful_victories"],
            f"{expected_id} mood_outcome.forceful_victories",
        ),
        "inventory_rejections": nonnegative_int(
            inventory["rejected_transfers"],
            f"{expected_id} inventory_friction.rejected_transfers",
        ),
        "defeats": nonnegative_int(
            profile["defeats"], f"{expected_id} defeats"
        ),
        "level_gain": nonnegative_int(
            progression["level_gain"], f"{expected_id} progression.level_gain"
        ),
        "final_level_sum": nonnegative_int(
            progression["final_level_sum"],
            f"{expected_id} progression.final_level_sum",
        ),
        "optional_stories": nonnegative_int(
            progression["optional_stories"],
            f"{expected_id} progression.optional_stories",
        ),
        "optional_bosses": nonnegative_int(
            progression["optional_bosses"],
            f"{expected_id} progression.optional_bosses",
        ),
        "conditions_applied": nonnegative_int(
            conditions["applied"], f"{expected_id} conditions.applied"
        ),
        "conditions_cured": nonnegative_int(
            conditions["cured"], f"{expected_id} conditions.cured"
        ),
        "save_roundtrips": nonnegative_int(
            profile["save_roundtrips"],
            f"{expected_id} save_roundtrips",
        ),
    }
    if values["save_roundtrips"] != 1:
        fail(f"{expected_id} must finish with one exact save round-trip")
    if values["inventory_rejections"] < 1:
        fail(f"{expected_id} must measure inventory friction")
    return values


def validate_report(document: object) -> dict[str, object]:
    report = exact_keys(document, TOP_LEVEL_KEYS, "report")
    if report["schema"] != "pleb-bound.balance-telemetry.v1":
        fail("telemetry schema id is invalid")
    if report["schema_version"] != 1:
        fail("telemetry schema_version must be 1")
    if report["fixed_seed"] is not True:
        fail("telemetry must declare fixed_seed true")
    if report["content_crc"] != EXPECTED_CONTENT_CRC:
        fail("telemetry content CRC does not match the checked campaign")
    if report["report_hash"] != EXPECTED_REPORT_HASH:
        fail("telemetry report hash does not match its golden")
    hash_value(report["content_crc"], "content_crc")
    hash_value(report["report_hash"], "report_hash")
    if report["privacy"] != {
        "local_only": True,
        "network": False,
        "player_identifiers": False,
        "timestamps": False,
        "free_text": False,
    }:
        fail("privacy boundary must remain local and aggregate-only")
    if report["categories"] != CATEGORIES:
        fail("telemetry categories do not match the fixed schema")
    if not isinstance(report["profiles"], list) or len(
        report["profiles"]
    ) != len(PROFILE_IDS):
        fail("telemetry must contain exactly four campaign profiles")

    profile_values = [
        validate_profile(record, index)
        for index, record in enumerate(report["profiles"])
    ]
    state_hashes = [record["state_hash"] for record in report["profiles"]]
    if len(state_hashes) != len(set(state_hashes)):
        fail("campaign profiles must produce distinct ending-state hashes")

    totals = {
        key: sum(profile[key] for profile in profile_values)
        for key in profile_values[0]
    }
    if totals["party_opening"] < 1 or totals["enemy_ambush"] < 1:
        fail("campaign profiles must cover both asymmetric approaches")
    if totals["rolling_rescues"] < 2:
        fail("campaign profiles must measure rolling-HP rescues")
    if totals["pp_spent"] < 1 or totals["goods_used"] < 1:
        fail("campaign profiles must measure both resource families")
    if totals["surrenders"] < 1 or totals["forceful_victories"] < 1:
        fail("campaign profiles must cover both Mood and HP outcomes")
    if totals["defeats"] != 1:
        fail("campaign profiles must include one deterministic defeat")

    ordinary, low_level, completionist, condition_heavy = profile_values
    if ordinary["optional_stories"] != 6:
        fail("ordinary profile must complete six optional stories")
    if low_level["optional_stories"] != 0:
        fail("low-level profile must avoid optional story rewards")
    if (
        completionist["optional_stories"] != 20
        or completionist["optional_bosses"] != 10
    ):
        fail("completionist profile must clear all optional content")
    if (
        condition_heavy["optional_stories"] != 2
        or condition_heavy["conditions_applied"] < 8
        or condition_heavy["conditions_cured"] < 4
        or condition_heavy["defeats"] != 1
    ):
        fail("condition-heavy profile does not cover its pressure route")
    if low_level["final_level_sum"] >= completionist["final_level_sum"]:
        fail("low-level profile must finish below the completionist level band")

    return {
        "schema_version": report["schema_version"],
        "content_crc": report["content_crc"],
        "report_hash": report["report_hash"],
        "category_count": len(report["categories"]),
        "profile_count": len(profile_values),
        "totals": totals,
    }


def load_report(path: Path) -> object:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"{path}: {exc}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--report", type=Path, default=DEFAULT_REPORT)
    arguments = parser.parse_args()
    try:
        summary = validate_report(load_report(arguments.report))
    except ValueError as exc:
        print(f"FAIL campaign-telemetry: {exc}", file=sys.stderr)
        return 1
    totals = summary["totals"]
    assert isinstance(totals, dict)
    print(
        "PASS campaign-telemetry "
        f"schema={summary['schema_version']} "
        f"categories={summary['category_count']} "
        f"profiles={summary['profile_count']} "
        f"encounters={totals['encounters']} "
        f"rescues={totals['rolling_rescues']} "
        f"defeats={totals['defeats']} "
        f"hash={summary['report_hash']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
