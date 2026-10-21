#!/usr/bin/env python3
"""Validate and compile Pleb-Bound's stable English text catalog."""

from __future__ import annotations

import argparse
import ast
import hashlib
import json
import re
import sys
import zlib
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN = ROOT / "content" / "campaign.json"
CINEMATICS = ROOT / "assets" / "graphics" / "cinematics" / "index.json"
LOCALE = ROOT / "content" / "locales" / "en-US.json"
RUNTIME_SOURCES = (
    ROOT / "src" / "render.c",
    ROOT / "src" / "input.c",
    ROOT / "src" / "accessibility.c",
    ROOT / "src" / "save_slots.c",
    ROOT / "src" / "cinematics.c",
    ROOT / "src" / "profile.c",
)
# Keep the published runtime.game string IDs stable across subsystem moves.
# Replay diagnostics were part of that catalog before their extraction too.
GAME_SOURCES = (
    ROOT / "src" / "game.c",
    *sorted((ROOT / "src").glob("game_*.c")),
    ROOT / "src" / "game_internal.h",
    ROOT / "src" / "game_save_layout.h",
    *sorted((ROOT / "tests").glob("replay_*.c")),
    ROOT / "tests" / "replay_internal.h",
)

ID_RE = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
C_STRING_RE = re.compile(r'"(?:\\.|[^"\\])*"')
VARIABLE_RE = re.compile(r"^[a-z][a-z0-9_]*$")

FORMAT_ENTRIES = (
    {
        "id": "format.inventory.transform-steps",
        "text": (
            "CHANGES IN {count} "
            "{count|one:STEP|other:STEPS} // {description}"
        ),
        "variables": {"count": "integer", "description": "text"},
        "columns": 44,
        "lines": 4,
    },
    {
        "id": "format.save.steps",
        "text": "{count} {count|one:STEP|other:STEPS}",
        "variables": {"count": "integer"},
        "columns": 48,
        "lines": 2,
    },
    {
        "id": "format.service.remote-calls",
        "text": (
            "{count}/{limit} "
            "{count|one:REMOTE CALL|other:REMOTE CALLS} // DELIVERY ${price}"
        ),
        "variables": {
            "count": "integer",
            "limit": "integer",
            "price": "integer",
        },
        "columns": 48,
        "lines": 3,
    },
)


class LocalizationError(ValueError):
    """A malformed or incomplete localization catalog."""


def fail(message: str) -> None:
    raise LocalizationError(message)


def load_json(path: Path, label: str) -> Any:
    def unique_object(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
        result: dict[str, Any] = {}
        for key, value in pairs:
            if key in result:
                fail(f"{label} contains duplicate key {key!r}")
            result[key] = value
        return result

    try:
        return json.loads(
            path.read_text(encoding="utf-8"),
            object_pairs_hook=unique_object,
        )
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        fail(f"cannot read {label}: {exc}")


def text_entry(
    text_id: str,
    text: str,
    domain: str,
    columns: int,
    lines: int,
) -> dict[str, Any]:
    return {
        "id": text_id,
        "text": text,
        "domain": domain,
        "columns": columns,
        "lines": lines,
    }


def record_text(
    entries: list[dict[str, Any]],
    prefix: str,
    record: dict[str, Any],
    fields: tuple[str, ...],
) -> None:
    record_id = record.get("id")
    if not isinstance(record_id, str) or not ID_RE.fullmatch(record_id):
        fail(f"{prefix} record has no safe stable id")
    for field in fields:
        value = record.get(field)
        if value is None:
            continue
        if not isinstance(value, str) or not value:
            fail(f"{prefix}.{record_id}.{field} is not text")
        prose = field in {
            "description",
            "field_trait",
            "location",
            "objective",
        }
        entries.append(
            text_entry(
                f"content.{prefix}.{record_id}.{field.replace('_', '-')}",
                value,
                "content",
                42 if prose else 48,
                4 if prose else 2,
            )
        )


def campaign_entries(campaign: dict[str, Any]) -> list[dict[str, Any]]:
    entries: list[dict[str, Any]] = []
    schemas = (
        ("member", "members", ("name", "role", "command", "field_trait")),
        ("condition", "conditions", ("name", "description")),
        ("role-technique", "role_techniques", ("name", "description")),
        ("area", "areas", ("name", "location")),
        ("movement-mode", "movement_modes", ("name",)),
        ("hazard", "hazards", ("name",)),
        ("item", "items", ("name", "description")),
        ("power", "psi", ("name", "description")),
        ("enemy", "enemies", ("name",)),
        ("battle-visual", "battle_visual_profiles", ("name",)),
    )
    for prefix, key, fields in schemas:
        records = campaign.get(key)
        if not isinstance(records, list):
            fail(f"campaign {key} must be an array")
        for record in records:
            if not isinstance(record, dict):
                fail(f"campaign {key} contains a non-object")
            record_text(entries, prefix, record, fields)

    objects = campaign.get("objects")
    if not isinstance(objects, list):
        fail("campaign objects must be an array")
    for record in objects:
        if not isinstance(record, dict):
            fail("campaign objects contains a non-object")
        record_id = record.get("id")
        if not isinstance(record_id, str) or not ID_RE.fullmatch(record_id):
            fail("campaign object has no safe stable id")
        dialogue = record.get("dialogue", [])
        if not isinstance(dialogue, list):
            fail(f"object {record_id} dialogue must be an array")
        for index, value in enumerate(dialogue):
            if not isinstance(value, str) or not value:
                fail(f"object {record_id} has invalid dialogue")
            entries.append(
                text_entry(
                    f"content.object.{record_id}.dialogue.{index + 1:02d}",
                    value,
                    "dialogue",
                    40,
                    5,
                )
            )
        for field in ("check_text", "blocked_text"):
            value = record.get(field)
            if value is None:
                continue
            if not isinstance(value, str) or not value:
                fail(f"object {record_id} has invalid {field}")
            entries.append(
                text_entry(
                    "content.object."
                    f"{record_id}.{field.replace('_', '-')}",
                    value,
                    "dialogue",
                    40,
                    5,
                )
            )
        callbacks = record.get("callbacks", {})
        if not isinstance(callbacks, dict):
            fail(f"object {record_id} callbacks must be an object")
        for callback, value in sorted(callbacks.items()):
            if (
                not isinstance(callback, str)
                or not ID_RE.fullmatch(callback)
                or not isinstance(value, str)
                or not value
            ):
                fail(f"object {record_id} has invalid callback text")
            entries.append(
                text_entry(
                    f"content.object.{record_id}.callback.{callback}",
                    value,
                    "dialogue",
                    40,
                    5,
                )
            )
        hints = record.get("hints", [])
        if not isinstance(hints, list):
            fail(f"object {record_id} hints must be an array")
        for index, value in enumerate(hints):
            if not isinstance(value, str) or not value:
                fail(f"object {record_id} has invalid hint text")
            entries.append(
                text_entry(
                    f"content.object.{record_id}.hint.{index + 1:02d}",
                    value,
                    "content",
                    42,
                    4,
                )
            )

    campaign_data = campaign.get("campaign")
    if not isinstance(campaign_data, dict):
        fail("campaign campaign section must be an object")
    milestones = campaign_data.get("milestones")
    if not isinstance(milestones, list):
        fail("campaign milestones must be an array")
    for record in milestones:
        if not isinstance(record, dict):
            fail("campaign milestones contains a non-object")
        record_text(entries, "milestone", record, ("name", "objective"))
    programs = campaign_data.get("programs")
    if not isinstance(programs, list):
        fail("campaign programs must be an array")
    for program in programs:
        if not isinstance(program, dict):
            fail("campaign programs contains a non-object")
        program_id = program.get("id")
        instructions = program.get("instructions")
        if (
            not isinstance(program_id, str)
            or not ID_RE.fullmatch(program_id)
            or not isinstance(instructions, list)
        ):
            fail("campaign program localization identity is invalid")
        for index, instruction in enumerate(instructions):
            if not isinstance(instruction, dict):
                fail(f"program {program_id} has a non-object instruction")
            for field in ("text", "alternate"):
                value = instruction.get(field)
                if value is None:
                    continue
                if not isinstance(value, str) or not value:
                    fail(
                        f"program {program_id} instruction text is invalid"
                    )
                entries.append(
                    text_entry(
                        "content.program."
                        f"{program_id}.instruction.{index + 1:02d}.{field}",
                        value,
                        "dialogue",
                        40,
                        5,
                    )
                )
            labels = instruction.get("labels", [])
            if not isinstance(labels, list):
                fail(f"program {program_id} choice labels must be an array")
            for label_index, value in enumerate(labels):
                if not isinstance(value, str) or not value:
                    fail(f"program {program_id} has invalid choice text")
                entries.append(
                    text_entry(
                        "content.program."
                        f"{program_id}.instruction.{index + 1:02d}."
                        f"choice.{label_index + 1:02d}",
                        value,
                        "content",
                        48,
                        2,
                    )
                )
    return entries


def cinematic_entries(index: dict[str, Any]) -> list[dict[str, Any]]:
    scenes = index.get("scenes")
    if not isinstance(scenes, list):
        fail("cinematic scenes must be an array")
    entries: list[dict[str, Any]] = []
    for scene in scenes:
        if not isinstance(scene, dict):
            fail("cinematic scenes contains a non-object")
        scene_id = scene.get("id")
        if not isinstance(scene_id, str) or not ID_RE.fullmatch(scene_id):
            fail("cinematic scene has no safe stable id")
        for field in ("story_beat", "alt_text"):
            value = scene.get(field)
            if not isinstance(value, str) or not value:
                fail(f"cinematic {scene_id} lacks {field}")
            entries.append(
                text_entry(
                    f"cinematic.{scene_id}.{field.replace('_', '-')}",
                    value,
                    "accessibility",
                    64,
                    5,
                )
            )
    return entries


def runtime_entries(
    paths: tuple[Path, ...], namespace: str | None = None,
) -> list[dict[str, Any]]:
    entries: list[dict[str, Any]] = []
    domains: dict[str, set[str]] = {}
    for path in paths:
        try:
            source = path.read_text(encoding="utf-8")
        except (OSError, UnicodeError) as exc:
            fail(f"cannot read runtime source {path}: {exc}")
        values = domains.setdefault(namespace or path.stem, set())
        for match in C_STRING_RE.finditer(source):
            line_start = source.rfind("\n", 0, match.start()) + 1
            prefix = source[line_start:match.start()].lstrip()
            if prefix.startswith("#include"):
                continue
            try:
                value = ast.literal_eval(match.group(0))
            except (SyntaxError, ValueError) as exc:
                fail(f"cannot decode C text in {path.name}: {exc}")
            if (
                isinstance(value, str)
                and value
                and re.search(r"[A-Za-z]", value)
            ):
                values.add(value)
    for domain, values in sorted(domains.items()):
        for value in sorted(values):
            digest = hashlib.sha256(value.encode("utf-8")).hexdigest()[:16]
            entries.append(
                text_entry(
                    f"runtime.{domain}.{digest}",
                    value,
                    "runtime",
                    48,
                    4,
                )
            )
    return entries


def expected_catalog() -> dict[str, Any]:
    campaign = load_json(CAMPAIGN, "campaign")
    cinematics = load_json(CINEMATICS, "cinematic index")
    if not isinstance(campaign, dict) or not isinstance(cinematics, dict):
        fail("localization inputs must be objects")
    entries = (
        campaign_entries(campaign)
        + cinematic_entries(cinematics)
        + runtime_entries(RUNTIME_SOURCES)
        + runtime_entries(GAME_SOURCES, namespace="game")
    )
    entries.sort(key=lambda entry: entry["id"])
    return {
        "schema_version": 1,
        "locale": "en-US",
        "glyph_range": [32, 126],
        "formats": list(FORMAT_ENTRIES),
        "strings": entries,
    }


def pseudo_text(value: str) -> str:
    result = ["[!! "]
    for char in value:
        result.append(char)
        if char in "aeiouAEIOU":
            result.append(char)
    result.append(" !!]")
    return "".join(result)


def wrap_count(value: str, columns: int) -> int:
    if columns <= 0:
        fail("layout columns must be positive")
    lines = 1
    used = 0
    for word in value.split():
        remaining = len(word)
        if used and used + 1 + remaining <= columns:
            used += 1 + remaining
            continue
        if used:
            lines += 1
            used = 0
        while remaining > columns:
            lines += 1
            remaining -= columns
        used = remaining
    return lines


def parse_format(entry: dict[str, Any]) -> set[str]:
    text = entry.get("text")
    variables = entry.get("variables")
    if not isinstance(text, str) or not isinstance(variables, dict):
        fail("format entry must provide text and variables")
    declared: set[str] = set()
    for name, kind in variables.items():
        if (
            not isinstance(name, str)
            or not VARIABLE_RE.fullmatch(name)
            or kind not in {"integer", "text"}
        ):
            fail(f"format {entry.get('id')} has invalid variable metadata")
        declared.add(name)
    used: set[str] = set()
    cursor = 0
    while cursor < len(text):
        if text[cursor] == "}":
            fail(f"format {entry.get('id')} has an unmatched closing brace")
        if text[cursor] != "{":
            cursor += 1
            continue
        end = text.find("}", cursor + 1)
        if end < 0:
            fail(f"format {entry.get('id')} has an open placeholder")
        token = text[cursor + 1:end]
        if "|" not in token:
            if not VARIABLE_RE.fullmatch(token):
                fail(f"format {entry.get('id')} has invalid placeholder")
            used.add(token)
        else:
            parts = token.split("|")
            if (
                len(parts) != 3
                or not VARIABLE_RE.fullmatch(parts[0])
                or not parts[1].startswith("one:")
                or not parts[2].startswith("other:")
                or not parts[1][4:]
                or not parts[2][6:]
            ):
                fail(f"format {entry.get('id')} has invalid plural syntax")
            if variables.get(parts[0]) != "integer":
                fail(f"format {entry.get('id')} plural is not an integer")
            used.add(parts[0])
        cursor = end + 1
    if used != declared:
        fail(
            f"format {entry.get('id')} variables differ: "
            f"used={sorted(used)} declared={sorted(declared)}"
        )
    return used


def validate_catalog(catalog: Any, expected: dict[str, Any]) -> None:
    if not isinstance(catalog, dict):
        fail("locale root must be an object")
    if set(catalog) != {
        "schema_version",
        "locale",
        "glyph_range",
        "formats",
        "strings",
    }:
        fail("locale keys do not match schema")
    if (
        catalog.get("schema_version") != 1
        or catalog.get("locale") != "en-US"
        or catalog.get("glyph_range") != [32, 126]
    ):
        fail("locale identity or glyph range is invalid")
    if catalog.get("formats") != expected["formats"]:
        fail("locale format catalog is incomplete or reordered")
    if catalog.get("strings") != expected["strings"]:
        actual = catalog.get("strings")
        if not isinstance(actual, list):
            fail("locale strings must be an array")
        expected_ids = {entry["id"] for entry in expected["strings"]}
        actual_ids = {
            entry.get("id")
            for entry in actual
            if isinstance(entry, dict)
        }
        missing = sorted(expected_ids - actual_ids)
        extra = sorted(actual_ids - expected_ids)
        if missing:
            fail(f"locale is missing stable strings: {missing[:3]}")
        if extra:
            fail(f"locale contains stale stable strings: {extra[:3]}")
        fail("locale string text or layout metadata drifted")

    ids: set[str] = set()
    all_entries = list(catalog["formats"]) + list(catalog["strings"])
    for entry in all_entries:
        if not isinstance(entry, dict):
            fail("locale contains a non-object entry")
        text_id = entry.get("id")
        text = entry.get("text")
        columns = entry.get("columns")
        lines = entry.get("lines")
        if not isinstance(text_id, str) or not ID_RE.fullmatch(text_id):
            fail("locale contains an invalid stable text id")
        if text_id in ids:
            fail(f"locale contains duplicate stable text id {text_id}")
        ids.add(text_id)
        if not isinstance(text, str) or not text:
            fail(f"locale {text_id} has no text")
        if any(ord(char) < 32 or ord(char) > 126 for char in text):
            fail(f"locale {text_id} uses an unsupported glyph")
        if (
            not isinstance(columns, int)
            or isinstance(columns, bool)
            or not isinstance(lines, int)
            or isinstance(lines, bool)
            or columns <= 0
            or lines <= 0
        ):
            fail(f"locale {text_id} has invalid layout metadata")
        pseudo = pseudo_text(text)
        if any(ord(char) < 32 or ord(char) > 126 for char in pseudo):
            fail(f"pseudolocale {text_id} uses an unsupported glyph")
        if wrap_count(pseudo, columns) > lines:
            fail(f"pseudolocale {text_id} exceeds its layout contract")
    for entry in catalog["formats"]:
        parse_format(entry)


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def emit_header(catalog: dict[str, Any]) -> str:
    entries = sorted(
        list(catalog["formats"]) + list(catalog["strings"]),
        key=lambda entry: entry["id"],
    )
    lines = [
        "/* Generated by tools/compile_localization.py; do not edit. */",
        "#ifndef PLEB_BOUND_GENERATED_LOCALIZATION_H",
        "#define PLEB_BOUND_GENERATED_LOCALIZATION_H",
        "",
        "static const pleb_localization_entry PLEB_LOCALIZATION_ENTRIES[] = {",
    ]
    for entry in entries:
        domain = entry.get("domain", "format")
        lines.append(
            "    {"
            f"{c_string(entry['id'])}, {c_string(entry['text'])}, "
            f"{c_string(domain)}, {entry['columns']}, {entry['lines']}"
            "},"
        )
    lines.extend(
        [
            "};",
            "",
            "#define PLEB_LOCALIZATION_ENTRY_COUNT \\",
            "    (sizeof PLEB_LOCALIZATION_ENTRIES / \\",
            "     sizeof PLEB_LOCALIZATION_ENTRIES[0])",
            "",
            "#endif",
            "",
        ]
    )
    return "\n".join(lines)


def catalog_crc(catalog: dict[str, Any]) -> int:
    payload = json.dumps(
        catalog, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")
    return zlib.crc32(payload) & 0xFFFFFFFF


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bootstrap", action="store_true")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        expected = expected_catalog()
        if args.bootstrap:
            LOCALE.parent.mkdir(parents=True, exist_ok=True)
            LOCALE.write_text(
                json.dumps(expected, indent=2, ensure_ascii=True) + "\n",
                encoding="utf-8",
            )
        catalog = load_json(LOCALE, "English locale")
        validate_catalog(catalog, expected)
        if args.output:
            generated = emit_header(catalog)
            if args.check:
                try:
                    current = args.output.read_text(encoding="utf-8")
                except (OSError, UnicodeError) as exc:
                    fail(f"cannot read generated localization header: {exc}")
                if current != generated:
                    fail("generated localization header is stale")
            else:
                args.output.parent.mkdir(parents=True, exist_ok=True)
                args.output.write_text(generated, encoding="utf-8")
        domains: dict[str, int] = {}
        for entry in catalog["strings"]:
            domain = entry["domain"]
            domains[domain] = domains.get(domain, 0) + 1
        print(
            "PASS localization-catalog "
            f"strings={len(catalog['strings'])} "
            f"formats={len(catalog['formats'])} "
            f"content={domains.get('content', 0)} "
            f"dialogue={domains.get('dialogue', 0)} "
            f"accessibility={domains.get('accessibility', 0)} "
            f"runtime={domains.get('runtime', 0)} "
            f"hash={catalog_crc(catalog):08x}"
        )
        return 0
    except LocalizationError as exc:
        print(f"FAIL localization-catalog: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
