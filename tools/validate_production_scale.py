#!/usr/bin/env python3
"""Report Pleb-Bound's authored production scale without hiding deficits."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN = ROOT / "content" / "campaign.json"
TARGETS = ROOT / "packaging" / "production-scale.json"

TARGET_IDS = (
    "core_party_members",
    "major_regions",
    "reusable_public_interiors",
    "major_milestones",
    "enemy_role_families",
    "enemy_records",
    "bosses_setpieces",
    "encounter_groups",
    "goods",
    "equipment",
    "ability_records",
    "stores_service_inventories",
    "npc_object_interactions",
    "optional_side_stories",
    "regional_callbacks",
    "battle_visual_profiles",
)
AREA_KINDS = {"town", "road", "interior", "dungeon", "special"}
ENVIRONMENTS = {"neighborhood", "mercantile", "civic", "uncanny"}
BATTLE_MOTIFS = {"rings", "rails", "forms", "weather", "signal", "tide"}
EQUIPMENT_KINDS = {"weapon", "body", "head", "charm"}
SERVICE_SCRIPTS = {"shop", "rest", "service"}
ENEMY_TARGET_POLICIES = {
    "random", "lowest_hp", "highest_pp", "front", "back",
}
ENEMY_DEFEAT_EFFECTS = {"none", "soften", "fortify", "harden"}
ENEMY_ACTION_WEIGHTS = {
    "strike": "strike_weight",
    "mend": "mend_weight",
    "rally": "rally_weight",
}


def fail(message: str) -> None:
    raise ValueError(message)


def load_json(path: Path) -> object:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"{path.relative_to(ROOT)}: {exc}")


def validate_targets(value: object) -> dict[str, int]:
    if not isinstance(value, dict) or set(value) != {
        "schema_version", "contract", "targets"
    }:
        fail("production-scale target keys do not match schema")
    if value["schema_version"] != 1:
        fail("production-scale schema_version must be 1")
    if value["contract"] != "pleb-bound-production-scale-v1":
        fail("production-scale contract id is invalid")
    records = value["targets"]
    if not isinstance(records, list):
        fail("production-scale targets must be an array")
    ids: list[str] = []
    result: dict[str, int] = {}
    for record in records:
        if not isinstance(record, dict) or set(record) != {
            "id", "minimum", "coverage"
        }:
            fail("production-scale target records do not match schema")
        target_id = record["id"]
        minimum = record["minimum"]
        coverage = record["coverage"]
        if target_id not in TARGET_IDS:
            fail(f"unknown production-scale target {target_id!r}")
        if (
            not isinstance(minimum, int)
            or isinstance(minimum, bool)
            or minimum < 1
            or not isinstance(coverage, str)
            or not coverage
        ):
            fail(f"production-scale target {target_id} is invalid")
        ids.append(target_id)
        result[target_id] = minimum
    if tuple(ids) != TARGET_IDS:
        fail("production-scale targets must preserve the contract order")
    return result


def count_campaign(value: object) -> tuple[dict[str, int], dict[str, object]]:
    if not isinstance(value, dict):
        fail("campaign root must be an object")
    required = {
        "members", "areas", "enemies", "groups", "items", "psi",
        "objects", "field_enemies", "enemy_ai_profiles",
        "battle_visual_profiles", "campaign",
    }
    if not required.issubset(value):
        fail("campaign omits a production-scale catalog")
    for key in required - {"campaign"}:
        if not isinstance(value[key], list):
            fail(f"campaign.{key} must be an array")
    runtime = value["campaign"]
    if not isinstance(runtime, dict) or not isinstance(
        runtime.get("milestones"), list
    ):
        fail("campaign milestone catalog is invalid")

    areas = value["areas"]
    objects = value["objects"]
    groups = value["groups"]
    items = value["items"]
    enemy_ai_profiles = value["enemy_ai_profiles"]
    battle_visual_profiles = value["battle_visual_profiles"]
    field_enemies = value["field_enemies"]
    kinds = {
        area.get("kind") for area in areas
        if isinstance(area, dict)
    }
    environments = {
        area.get("environment") for area in areas
        if isinstance(area, dict)
    }
    if not kinds.issubset(AREA_KINDS) or not environments.issubset(
        ENVIRONMENTS
    ):
        fail("campaign contains an unknown area production profile")
    battle_visual_environments = {
        profile.get("environment")
        for profile in battle_visual_profiles
        if isinstance(profile, dict)
    }
    battle_motifs = {
        profile.get("motif")
        for profile in battle_visual_profiles
        if isinstance(profile, dict)
    }
    if (
        not battle_visual_environments.issubset(ENVIRONMENTS)
        or not battle_motifs.issubset(BATTLE_MOTIFS)
    ):
        fail("campaign contains an unknown battle visual profile")
    enemy_targets = {
        profile.get("target") for profile in enemy_ai_profiles
        if isinstance(profile, dict)
    }
    defeat_effects = {
        enemy.get("defeat_effect") for enemy in value["enemies"]
        if isinstance(enemy, dict)
    }
    if not enemy_targets.issubset(ENEMY_TARGET_POLICIES):
        fail("campaign contains an unknown enemy target policy")
    if not defeat_effects.issubset(ENEMY_DEFEAT_EFFECTS):
        fail("campaign contains an unknown enemy defeat effect")
    enemy_actions = {
        action
        for profile in enemy_ai_profiles
        if isinstance(profile, dict)
        for action, field in ENEMY_ACTION_WEIGHTS.items()
        if isinstance(profile.get(field), int) and profile[field] > 0
    }

    role_families = {
        group.get("join_family") for group in groups
        if isinstance(group, dict)
        and isinstance(group.get("join_family"), str)
        and group["join_family"]
    }
    boss_groups = {
        index for index, group in enumerate(groups)
        if isinstance(group, dict) and group.get("boss") is True
    }
    boss_groups.update(
        obj.get("encounter_group")
        for obj in objects
        if isinstance(obj, dict)
        and obj.get("script") == "boss"
        and isinstance(obj.get("encounter_group"), int)
    )
    arc_regions = {
        areas[obj["area"]].get("region")
        for obj in objects
        if isinstance(obj, dict)
        and obj.get("script") == "arc"
        and isinstance(obj.get("area"), int)
        and 0 <= obj["area"] < len(areas)
        and isinstance(areas[obj["area"]], dict)
    }
    service_objects = [
        obj for obj in objects
        if isinstance(obj, dict)
        and obj.get("script") in SERVICE_SCRIPTS
    ]
    store_objects = [
        obj for obj in service_objects
        if obj.get("script") == "shop"
    ]
    stocked_goods = {
        entry.get("item")
        for obj in store_objects
        for entry in obj.get("stock", [])
        if isinstance(entry, dict)
        and isinstance(entry.get("item"), str)
    }
    sellable_goods = {
        item.get("id")
        for item in items
        if isinstance(item, dict)
        and isinstance(item.get("id"), str)
        and isinstance(item.get("policies"), list)
        and "sellable" in item["policies"]
    }
    public_interior_indices = {
        index for index, area in enumerate(areas)
        if isinstance(area, dict)
        and area.get("public_interior") is True
    }
    public_interior_roles: set[str] = set()
    for obj in objects:
        if (
            not isinstance(obj, dict)
            or obj.get("area") not in public_interior_indices
        ):
            continue
        script = obj.get("script")
        service_id = obj.get("service_id")
        if script == "shop":
            public_interior_roles.add("shop")
        if script == "phone":
            public_interior_roles.add("save")
        if (
            script == "rest"
            or service_id in {"condition_clinic", "specialist_care"}
        ):
            public_interior_roles.add("recovery")
        if service_id == "parcel_storage":
            public_interior_roles.add("storage")
        if service_id == "objective_hint":
            public_interior_roles.add("hint")
        if script == "arc":
            public_interior_roles.add("story")
    counts = {
        "core_party_members": len(value["members"]),
        "major_regions": sum(
            isinstance(area, dict)
            and area.get("major_region") is True
            for area in areas
        ),
        "reusable_public_interiors": sum(
            isinstance(area, dict)
            and area.get("public_interior") is True
            for area in areas
        ),
        "major_milestones": len(runtime["milestones"]),
        "enemy_role_families": len(role_families),
        "enemy_records": len(value["enemies"]),
        "bosses_setpieces": len(boss_groups),
        "encounter_groups": len(groups),
        "goods": len(items),
        "equipment": sum(
            isinstance(item, dict)
            and item.get("kind") in EQUIPMENT_KINDS
            for item in items
        ),
        "ability_records": len(value["psi"]),
        "stores_service_inventories": len(service_objects),
        "npc_object_interactions": len(objects),
        "optional_side_stories": sum(
            isinstance(obj, dict) and obj.get("script") == "arc"
            for obj in objects
        ),
        "regional_callbacks": len(arc_regions),
        "battle_visual_profiles": len(battle_visual_profiles),
    }
    coverage = {
        "area_kinds": sorted(kinds),
        "environment_profiles": sorted(environments),
        "battle_visual_environments": sorted(
            battle_visual_environments
        ),
        "battle_visual_motifs": sorted(battle_motifs),
        "battle_visual_profiles": sorted(
            profile["id"] for profile in battle_visual_profiles
            if isinstance(profile, dict)
            and isinstance(profile.get("id"), str)
        ),
        "enemy_ai_actions": sorted(enemy_actions),
        "enemy_ai_profiles": sorted(
            profile["id"] for profile in enemy_ai_profiles
            if isinstance(profile, dict)
            and isinstance(profile.get("id"), str)
        ),
        "enemy_defeat_effects": sorted(defeat_effects),
        "enemy_role_families": sorted(role_families),
        "enemy_target_policies": sorted(enemy_targets),
        "reinforcement_groups": sorted(
            group["id"] for group in groups
            if isinstance(group, dict)
            and isinstance(group.get("id"), str)
            and isinstance(group.get("reinforcement"), dict)
        ),
        "field_actor_count": len(field_enemies),
        "visible_encounter_groups": sorted({
            groups[group_index]["id"]
            for field in field_enemies
            if isinstance(field, dict)
            and isinstance(field.get("groups"), list)
            for group_index in field["groups"]
            if isinstance(group_index, int)
            and 0 <= group_index < len(groups)
            and isinstance(groups[group_index], dict)
            and isinstance(groups[group_index].get("id"), str)
        }),
        "callback_regions": sorted(arc_regions),
        "service_regions": sorted({
            areas[obj["area"]].get("region")
            for obj in service_objects
            if isinstance(obj.get("area"), int)
            and 0 <= obj["area"] < len(areas)
            and isinstance(areas[obj["area"]], dict)
        }),
        "store_count": len(store_objects),
        "sellable_good_count": len(sellable_goods),
        "stocked_good_count": len(stocked_goods),
        "public_interior_roles": sorted(public_interior_roles),
    }
    return counts, coverage


def validate_all(
    campaign_path: Path = CAMPAIGN,
    target_path: Path = TARGETS,
) -> dict[str, object]:
    minimums = validate_targets(load_json(target_path))
    counts, coverage = count_campaign(load_json(campaign_path))
    deficits = {
        target_id: max(0, minimums[target_id] - counts[target_id])
        for target_id in TARGET_IDS
    }
    return {
        "schema_version": 1,
        "contract": "pleb-bound-production-scale-v1",
        "complete": all(deficit == 0 for deficit in deficits.values()),
        "counts": counts,
        "minimums": minimums,
        "deficits": deficits,
        "coverage": coverage,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--require-complete", action="store_true")
    parser.add_argument("--report", type=Path)
    arguments = parser.parse_args()
    if not (
        arguments.check
        or arguments.require_complete
        or arguments.report is not None
    ):
        parser.error("specify --check, --require-complete, and/or --report")
    try:
        report = validate_all()
    except ValueError as exc:
        print(f"production-scale error: {exc}", file=sys.stderr)
        return 1
    encoded = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if arguments.report is not None:
        arguments.report.parent.mkdir(parents=True, exist_ok=True)
        arguments.report.write_text(encoded, encoding="utf-8")
    if arguments.require_complete and not report["complete"]:
        missing = sum(report["deficits"].values())
        print(
            f"FAIL production-scale outstanding={missing}",
            file=sys.stderr,
        )
        return 1
    if arguments.check:
        met = sum(
            deficit == 0 for deficit in report["deficits"].values()
        )
        print(
            f"PASS production-scale targets={len(TARGET_IDS)} "
            f"met={met} complete={'yes' if report['complete'] else 'no'}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
