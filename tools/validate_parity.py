#!/usr/bin/env python3
"""Validate Pleb-Bound's parity profile and stable public identifiers."""

from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
PROFILE = ROOT / "packaging" / "full-parity.json"
STABLE_IDS = ROOT / "content" / "stable_ids.json"
CAMPAIGN = ROOT / "content" / "campaign.json"
CINEMATICS = ROOT / "assets" / "graphics" / "cinematics" / "index.json"

DOMAIN_COUNTS = {
    "START": 5,
    "WORLD": 12,
    "PARTY": 8,
    "BATTLE": 17,
    "POWER": 8,
    "ITEM": 8,
    "SERVICE": 9,
    "CAMP": 7,
    "PROD": 13,
}
EXPECTED_REQUIREMENTS = {
    f"PB-{domain}-{number:03d}"
    for domain, count in DOMAIN_COUNTS.items()
    for number in range(1, count + 1)
}
ID_PATTERN = re.compile(r"^[a-z][a-z0-9_]*$")
PRIORITIES = {"P0", "P1", "P2"}
STATUSES = {"DONE", "PARTIAL", "MISSING"}
REGISTRY_KEYS = {
    "schema_version",
    "namespace",
    "party",
    "role_techniques",
    "abilities",
    "goods",
    "conditions",
    "milestones",
    "campaign_flags",
    "campaign_variables",
    "campaign_programs",
    "world_overlays",
    "services",
    "destinations",
    "movement_modes",
    "enemy_ai_profiles",
    "enemies",
    "battle_visual_profiles",
    "encounter_groups",
    "field_enemies",
    "hazards",
    "cinematics",
}


def fail(message: str) -> None:
    raise ValueError(message)


def load_json(path: Path) -> object:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"{path.relative_to(ROOT)}: {exc}")


def id_list(records: object, context: str) -> list[str]:
    if not isinstance(records, list):
        fail(f"{context} must be an array")
    values: list[str] = []
    for record in records:
        if not isinstance(record, dict) or not isinstance(record.get("id"), str):
            fail(f"{context} entries must have string ids")
        values.append(record["id"])
    if len(values) != len(set(values)):
        fail(f"{context} ids must be unique")
    return values


def validate_registry(registry: object, campaign: object,
                      cinematics: object) -> None:
    if not isinstance(registry, dict) or set(registry) != REGISTRY_KEYS:
        fail("stable-id registry keys do not match schema")
    if registry["schema_version"] != 1 or registry["namespace"] != "pleb-bound":
        fail("stable-id registry header is invalid")
    for category in REGISTRY_KEYS - {"schema_version", "namespace"}:
        values = registry[category]
        if not isinstance(values, list) or not values:
            fail(f"stable-id category {category} must be a non-empty array")
        if any(not isinstance(value, str) or not ID_PATTERN.fullmatch(value)
               for value in values):
            fail(f"stable-id category {category} contains an invalid id")
        if len(values) != len(set(values)):
            fail(f"stable-id category {category} contains a duplicate")
    if registry["party"] != ["pip", "mo", "dot", "beryl"]:
        fail("party stable ids must preserve the four core member order")
    if len(registry["milestones"]) != 8:
        fail("exactly eight milestone ids must be reserved")
    if not isinstance(campaign, dict):
        fail("campaign root must be an object")
    if registry["party"] != id_list(
        campaign.get("members"), "campaign members"
    ):
        fail("party stable ids do not match campaign member ids")
    if registry["abilities"] != id_list(campaign.get("psi"), "campaign psi"):
        fail("ability stable ids do not match campaign psi ids")
    if registry["role_techniques"] != id_list(
        campaign.get("role_techniques"), "campaign role techniques"
    ):
        fail(
            "role-technique stable ids do not match "
            "campaign role technique ids"
        )
    if registry["goods"] != id_list(campaign.get("items"), "campaign items"):
        fail("goods stable ids do not match campaign item ids")
    if registry["conditions"] != id_list(
        campaign.get("conditions"), "campaign conditions"
    ):
        fail("condition stable ids do not match campaign condition ids")
    runtime_campaign = campaign.get("campaign")
    if not isinstance(runtime_campaign, dict):
        fail("campaign runtime root must be an object")
    if registry["milestones"] != id_list(
        runtime_campaign.get("milestones"), "campaign milestones"
    ):
        fail("milestone stable ids do not match campaign milestone ids")
    if registry["campaign_programs"] != id_list(
        runtime_campaign.get("programs"), "campaign programs"
    ):
        fail("campaign-program stable ids do not match runtime programs")
    if registry["world_overlays"] != id_list(
        runtime_campaign.get("overlays"), "campaign overlays"
    ):
        fail("world-overlay stable ids do not match runtime overlays")
    for registry_key, campaign_key in (
        ("campaign_flags", "flags"),
        ("campaign_variables", "variables"),
    ):
        values = runtime_campaign.get(campaign_key)
        if not isinstance(values, list) or registry[registry_key] != values:
            fail(
                f"{registry_key.replace('_', '-')} stable ids "
                "do not match the runtime campaign"
            )
    areas = campaign.get("areas")
    if not isinstance(areas, list):
        fail("campaign areas must be an array")
    destinations = [
        area for area in areas
        if isinstance(area, dict) and area.get("fast_travel") is True
    ]
    if registry["destinations"] != id_list(
        destinations, "campaign destination areas"
    ):
        fail("destination stable ids do not match fast-travel area ids")
    if registry["movement_modes"] != id_list(
        campaign.get("movement_modes"), "campaign movement modes"
    ):
        fail("movement-mode stable ids do not match campaign mode ids")
    if registry["enemy_ai_profiles"] != id_list(
        campaign.get("enemy_ai_profiles"), "campaign enemy AI profiles"
    ):
        fail("enemy-AI stable ids do not match campaign profile ids")
    if registry["enemies"] != id_list(
        campaign.get("enemies"), "campaign enemies"
    ):
        fail("enemy stable ids do not match campaign enemy ids")
    if registry["battle_visual_profiles"] != id_list(
        campaign.get("battle_visual_profiles"),
        "campaign battle visual profiles",
    ):
        fail(
            "battle-visual stable ids do not match campaign profiles"
        )
    if registry["encounter_groups"] != id_list(
        campaign.get("groups"), "campaign encounter groups"
    ):
        fail(
            "encounter-group stable ids do not match campaign group ids"
        )
    if registry["field_enemies"] != id_list(
        campaign.get("field_enemies"), "campaign field enemies"
    ):
        fail("field-enemy stable ids do not match campaign actor ids")
    if registry["hazards"] != id_list(
        campaign.get("hazards"), "campaign hazards"
    ):
        fail("hazard stable ids do not match campaign hazard ids")
    if not isinstance(cinematics, dict):
        fail("cinematic index root must be an object")
    if registry["cinematics"] != id_list(
        cinematics.get("scenes"), "cinematic scenes"
    ):
        fail("cinematic stable ids do not match the runtime index")


def resolve_evidence_path(path: str,
                          dependency_roots: dict[str, Path]) -> Path:
    if not path.startswith("@"):
        candidate = (ROOT / path).resolve()
        if ROOT not in candidate.parents and candidate != ROOT:
            fail(f"evidence escapes the repository: {path}")
        return candidate

    token, separator, relative = path.partition("/")
    if not separator or not relative or token not in dependency_roots:
        fail(f"invalid dependency evidence path: {path}")
    root = dependency_roots[token].resolve()
    candidate = (root / relative).resolve()
    if root not in candidate.parents and candidate != root:
        fail(f"evidence escapes dependency {token}: {path}")
    return candidate


def validate_profile(
    profile: object,
    dependency_roots: dict[str, Path] | None = None,
) -> dict[str, object]:
    if dependency_roots is None:
        dependency_roots = {
            "@kilix-top-down": ROOT / "third_party" /
            "kilix-top-down-engine",
        }
    if not isinstance(profile, dict) or set(profile) != {
        "schema_version", "contract", "implementation_phase",
        "status_policy", "requirements"
    }:
        fail("parity profile keys do not match schema")
    if profile["schema_version"] != 1:
        fail("parity profile schema_version must be 1")
    if profile["contract"] != "pleb-bound-full-parity-v1":
        fail("parity profile contract id is invalid")
    if not isinstance(profile["implementation_phase"], int) or not (
        0 <= profile["implementation_phase"] <= 7
    ):
        fail("implementation_phase must be an integer from 0 through 7")
    policy = profile["status_policy"]
    if not isinstance(policy, dict) or set(policy) != STATUSES or any(
        not isinstance(value, str) or not value for value in policy.values()
    ):
        fail("status policy must define DONE, PARTIAL, and MISSING")
    requirements = profile["requirements"]
    if not isinstance(requirements, list):
        fail("requirements must be an array")
    seen: set[str] = set()
    for row in requirements:
        if not isinstance(row, dict) or set(row) != {
            "id", "priority", "status", "evidence"
        }:
            fail("every parity row must contain id, priority, status, evidence")
        requirement_id = row["id"]
        if requirement_id not in EXPECTED_REQUIREMENTS:
            fail(f"unknown parity requirement {requirement_id!r}")
        if requirement_id in seen:
            fail(f"duplicate parity requirement {requirement_id}")
        seen.add(requirement_id)
        if row["priority"] not in PRIORITIES:
            fail(f"{requirement_id} has an invalid priority")
        if row["status"] not in STATUSES:
            fail(f"{requirement_id} has an invalid status")
        evidence = row["evidence"]
        if not isinstance(evidence, list) or any(
            not isinstance(path, str) or not path or Path(path).is_absolute()
            for path in evidence
        ):
            fail(f"{requirement_id} has invalid evidence paths")
        if row["status"] == "MISSING" and evidence:
            fail(f"{requirement_id} is MISSING but claims evidence")
        if row["status"] != "MISSING" and not evidence:
            fail(f"{requirement_id} needs evidence")
        for path in evidence:
            try:
                candidate = resolve_evidence_path(path, dependency_roots)
            except ValueError as exc:
                fail(f"{requirement_id} {exc}")
            if not candidate.is_file():
                fail(f"{requirement_id} evidence does not exist: {path}")
    missing = EXPECTED_REQUIREMENTS - seen
    if missing:
        fail(f"parity profile omits {', '.join(sorted(missing))}")
    counts = Counter(row["status"] for row in requirements)
    priorities = Counter(row["priority"] for row in requirements)
    return {
        "schema_version": 1,
        "contract": profile["contract"],
        "implementation_phase": profile["implementation_phase"],
        "requirement_count": len(requirements),
        "status_counts": {key: counts[key] for key in sorted(STATUSES)},
        "priority_counts": {key: priorities[key] for key in sorted(PRIORITIES)},
        "evidence_links": sum(len(row["evidence"]) for row in requirements),
    }


def validate_all(profile_path: Path = PROFILE,
                 registry_path: Path = STABLE_IDS,
                 top_down_root: Path | None = None) -> dict[str, object]:
    profile = load_json(profile_path)
    registry = load_json(registry_path)
    campaign = load_json(CAMPAIGN)
    cinematics = load_json(CINEMATICS)
    if top_down_root is None:
        top_down_root = ROOT / "third_party" / "kilix-top-down-engine"
    report = validate_profile(
        profile, {"@kilix-top-down": top_down_root}
    )
    validate_registry(registry, campaign, cinematics)
    report["stable_id_counts"] = {
        key: len(registry[key])
        for key in sorted(REGISTRY_KEYS - {"schema_version", "namespace"})
    }
    return report


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--report", type=Path)
    parser.add_argument(
        "--top-down-root", type=Path,
        default=ROOT / "third_party" / "kilix-top-down-engine",
    )
    args = parser.parse_args()
    if not args.check and args.report is None:
        parser.error("specify --check and/or --report")
    try:
        report = validate_all(top_down_root=args.top_down_root)
    except ValueError as exc:
        print(f"parity error: {exc}", file=sys.stderr)
        return 1
    encoded = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.report is not None:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(encoded, encoding="utf-8")
    if args.check:
        print(
            "PASS parity "
            f"requirements={report['requirement_count']} "
            f"done={report['status_counts']['DONE']} "
            f"partial={report['status_counts']['PARTIAL']} "
            f"missing={report['status_counts']['MISSING']} "
            f"evidence={report['evidence_links']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
