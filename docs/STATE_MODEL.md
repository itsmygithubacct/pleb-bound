# Pleb-Bound state and compatibility policy

This document fixes the runtime rules that must remain stable while the compact
campaign grows. `content/stable_ids.json` is the canonical registry for party,
ability, goods, condition, milestone, service, destination, and cinematic IDs.
IDs may gain new records, but a shipped ID cannot be silently renamed or reused
for a different meaning.

## Rolling HP timing

Damage and recovery change `target_hp` immediately. Displayed `hp` moves one
point toward that target every two fixed simulation updates. The roll continues
during world updates, battle commands, messages, transitions, and enemy phases;
render frame rate does not control it.

A member remains conscious and selectable while displayed HP is above zero,
even when target HP has reached zero. Recovery can raise the target during this
danger window. Once displayed HP reaches zero, that member is unconscious and
is skipped by turn and target selection. If no joined core member remains
conscious, defeat recovery runs. A distinct named mortal condition and its
additional UI/formula cases are still future parity work; the profile keeps
`PB-BATTLE-004` marked `MISSING` until those cases exist.

## Save policy

Version 4 is a canonical 768-byte little-endian payload. It stores the full
four-member formation, rolling and target HP, PP, levels, XP, equipment, bonds,
learned and selected abilities, temporary guest state, grouped encounter state,
campaign flags, object flags, RNG, player presentation state, accessibility
settings, transition state, an in-flight standard-attack pose, and cinematic
selection. Unused envelope bytes must be zero, so alternate or partially
written encodings are rejected.

The decoder dispatches only exact known layouts:

- v1: 40-byte prototype
- v2: 160-byte three-member party slice
- v3: 512-byte compact campaign
- v4: 768-byte four-member campaign

Migration never reads a legacy payload using current array sizes. V1 through v3
initialize new fields from current defaults. If the legacy story has passed
Beryl's introduction, Beryl joins at the deterministic average legacy party
level with bounded story-stage bond; otherwise the original three-member
formation is retained. Legacy saves begin without a temporary guest. Each
legacy layout has a checked golden fixture in `tests/fixtures/`.

Loads reject unknown versions, invalid enums or ranges, impossible formation
selections, unsafe cash or inventory values, inconsistent dialogue/battle/
cinematic states, nonzero padding, and malformed guest state. A failed load
does not replace the caller's live game state.

Standard-attack presentation uses a canonical inactive state of zero remaining
ticks and actor/target `-1`. An active pose lasts at most 12 fixed updates and
must identify a joined actor and an encounter target. Leaving or completing a
battle clears it; saving during the pose restores the same remaining duration.

## Evidence profile

`packaging/full-parity.json` records every public `PB-*` requirement exactly
once. `tools/validate_parity.py` checks the profile, verifies every claimed
repository evidence path, and cross-checks stable IDs against the campaign and
cinematic index. `make test-content` emits the deterministic summary at
`build/full-parity-report.json`.
