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
danger window. This state is named `MORTAL` in the runtime and battle UI. Damage
from additional hits clamps the target at zero without skipping or accelerating
the rolling clock. Healing is capped at maximum HP and can rescue a MORTAL
member before the counter reaches zero.

Once displayed HP reaches zero, that member is `UNCONSCIOUS` and is skipped by
turn and target selection. If no joined core member remains conscious, defeat
recovery runs. Victory or surrender stabilizes any still-MORTAL joined member
to a target of one HP before returning to the world. The headless battle replay
covers rescue, failure, multi-hit, healing-cap, and battle-end boundaries.

## Battle sequence policy

Each round creates one action token for every conscious joined member and every
active enemy. Party speed is the member's role base plus level and half bond;
enemy speed is authored speed plus half story stage. Dizzy subtracts six speed,
with a minimum of one.

Every token receives this seeded initiative score:

`(readiness priority + 3) × 2048 + speed × 16 + variance`

Variance is one deterministic RNG draw in the inclusive range `[-3, +3]`, so
it can resolve very close speeds without overwhelming a full speed point.
Higher scores act first; exact score ties use the stable party/enemy token
number. On round one, a party opening grants every party token `+2` priority;
an enemy ambush grants every enemy token `+2`. Inspired grants party actors
`+1`, Dizzy applies `-1`, Stunned applies `-2`, and sleeping enemies apply
`-1`. Opening priority is large enough that the advantaged side is guaranteed
to act first. Stunned consumes exactly one token and then clears.

Resolved enemies and members who become unconscious before their token are
skipped. Enemy tokens may therefore occur between party commands. The complete
queue, scores, cursor, and opening state are saved. The encounter transition
and battle header spell out `EVEN OPENING`, `PARTY OPENING`, or `ENEMY AMBUSH`
without relying on color.

PSI records declare one of eight target modes: self, one ally, all allies, one
enemy, an enemy group of the selected kind, all enemies, a seeded random
target, or no target. The compiler rejects ally/enemy effect mismatches.
Left/Right selects the relevant ally for one-ally PSI and otherwise preserves
enemy selection.

Each joined member has a saved `FRONT` or `BACK` row. Pip and Mo default to
Front; Dot and Beryl default to Back. The formation menu permits any mix but
rejects moving the last joined Front member to Back. A Front member has target
weight three and keeps full basic Bash damage. A Back member has target weight
one, deals `max(1, floor(Bash × 3 / 4))`, and receives
`max(1, ceil(incoming × 3 / 4))`. Enemy targeting selects deterministically
from the resulting weighted pool.

Incoming physical damage first applies attack, story scaling, equipment
defense, and Inspired reduction, then clamps to at least one. Guard halves that
amount rounded up; Back-row protection then multiplies it by three quarters
rounded up. PSI and role commands retain full effect from either row, making
Back useful for support at the cost of basic offense while Front actors protect
them by drawing three times as much enemy attention. Battle cards name and
visually indent each row.

Every enemy declares a compiler-checked `PHYSICAL` or `ABILITY` attack class.
Physical attacks receive the member's full equipment defense; ability attacks
receive half that defense rounded up. Inspired, the minimum-one clamp, Guard,
and Back-row reduction then apply in that order. The resulting value is the
incoming amount used by the defensive layer:

1. A one-use reflection consumes one charge before an ability hit, returns the
   full incoming amount to its source, and prevents damage, shield use, and the
   attached status.
2. Otherwise the matching shield absorbs up to its strength. A physical shield
   consumes one hit even when it absorbs only part of the attack and clears
   after its last hit. An ability shield does not consume per hit; every active
   member's duration decreases at round end, including the round it was cast,
   and clears at zero.
3. Unabsorbed damage reduces rolling target HP. An attached status is attempted
   only when at least one point remains, so a fully absorbed hit blocks it.
4. A physical counter triggers only after damaging physical contact, consumes
   one charge, and returns its stored power plus half the unabsorbed damage
   rounded down. Reflection and counters can resolve their source immediately.

Recasting a defense refreshes rather than stacks its strength and charge or
duration. All four effects are battle-scoped and clear on a new encounter,
victory, surrender, escape, or defeat. Party cards expose active charge counts
as `P`, `A`, `C`, and `R` badges. The newest three battle explanations remain
visible in newest-first order; they distinguish attack class, rolling damage,
the actual attached condition, immunity, absorption, counter damage, and
reflection. The log itself is presentation history rather than canonical game
state, so loading an in-progress battle reconstructs a single deterministic
resume entry.

Run chance for ordinary encounters is:

`clamp(30 + 4 × (average party speed - average enemy speed) + 15 × failed attempts + opening modifier, 5, 100)`

The opening modifier is `+20` for a party opening, `0` for an even opening, and
`-20` for an enemy ambush. Boss and scripted encounters return zero. A failed
attempt consumes the active member's token and reports both the roll and chance;
at 100 percent escape is guaranteed, and success clears the battle without a
cash penalty.

X starts persistent Auto and immediately resolves the current party token.
While active, Auto resolves another token every 12 fixed updates after
transition, flash, and standard-attack presentation have cleared. X stops it
without consuming a token; a manual command or target, PSI, or item selection
also stops it before applying the player's choice. The active state is visible
and saved.

The chooser spends a healing consumable only for a MORTAL ally or one below one
quarter target HP. It next considers useful healing PSI, a Talk that can reach
an authored surrender threshold, and useful PSI that leaves a four-PP reserve;
an emergency heal may cross that reserve. It does not select an effect against
an enemy with an authored immunity or repeat sleep on an already sleeping
target. Defensive PSI is considered only while a matching enemy attack class
is active and is skipped when every eligible recipient already has that
effect. A one-ally defense protects an unprotected Front member before a Back
member; an all-party cast may refresh protected members while covering someone
who still needs it. If none applies, Auto uses the member's role command. It
never selects run or a key item. Adversarial replay vectors cover emergency
items, healing PSI, protected keys, low PP, authored immunity, redundant
status, all four defensive choices, fully protected recipients, attack-class
mismatch, surrender, persistence, save/load, paced continuation, and both
explicit and selection-driven interruption.

## Role practice policy

Each core member owns one zero-PP role action with an explicit tactical
identity:

- Pip's Curveball damages HP through half of the target's Defense and gains
  damage from timing.
- Mo's Cover raises the weakest conscious ally's rolling target HP and makes Mo
  Guard for the remainder of the round.
- Dot's Forecast lowers Mood and makes the target Confused.
- Beryl's Diagnose lowers Mood and reports current HP, attack class, and
  authored damage, Mood, and sleep immunities.

Before an active member has practiced their action, the manual battle footer
shows its exact `R` prompt. A successful manual Role command sets that member's
bit in the persistent practice mask; an Auto-selected Role command deliberately
does not grant credit. The formation screen labels every joined member's
command as `NEW` or `PRACTICED`, so progress remains visible outside the
immediate turn. Repeating a practiced command is legal and idempotent.

The deterministic mixed-party replay places all four members in one encounter,
locks their turn sequence, and checks the distinct HP, rolling-recovery, Guard,
Mood, Confused, scan, and immunity-report vectors. A separate Auto vector proves
that unattended commands cannot dismiss the tutorials.

## Save policy

Version 9 is a canonical 768-byte little-endian payload. It stores the full
four-member membership and Front/Back formation, rolling and target HP, PP,
levels, XP, equipment, bonds, learned and selected abilities, temporary guest
state, grouped encounter state, campaign flags, object flags, RNG, player
presentation state, accessibility settings, transition state, an in-flight
standard-attack pose, cinematic selection, and the four-member role-practice
mask. In-progress battle state
additionally stores deterministic action tokens and scores, the current cursor,
opening advantage, repeated run attempts, persistent Auto state, physical and
ability shield strength/lifetime, counter strength/charges, reflection charges,
and the last terminal battle outcome. Unused envelope bytes must be zero, so
alternate or partially written encodings are rejected.

The decoder dispatches only exact known layouts:

- v1: 40-byte prototype
- v2: 160-byte three-member party slice
- v3: 512-byte compact campaign
- v4: 768-byte four-member campaign
- v5: 768-byte four-member campaign with atomic battle sequencing
- v6: 768-byte battle state with initiative scores and opening advantage
- v7: 768-byte battle state with formation rows and persistent Auto
- v8: 768-byte battle state with shield, counter, and reflection state
- v9: 768-byte campaign state with persistent role-practice progress

Migration never reads a legacy payload using current array sizes. V1 through v8
initialize new fields from current defaults. If the legacy story has passed
Beryl's introduction, Beryl joins at the deterministic average legacy party
level with bounded story-stage bond; otherwise the original three-member
membership is retained. Legacy saves begin with Pip and Mo in Front, Dot and
Beryl in Back, no active battle defenses, Auto disabled where it was not yet
stored, and no temporary guest. An
in-progress v1-v4 encounter resumes with the previously active member first,
then a deterministic compatibility order. A v5 encounter preserves its exact
action queue and cursor, assigns stable descending compatibility scores, and
uses an even opening. A v6 encounter additionally preserves its exact scores
and opening state. V7 additionally preserves its formation and Auto state while
receiving clear defense defaults. V8 additionally preserves battle defenses.
Every v1-v8 save begins with all four role tutorials unseen. Each legacy layout
has a checked golden fixture in `tests/fixtures/`.

Loads reject unknown versions, invalid enums or ranges, impossible formation
selections, unsafe cash or inventory values, inconsistent dialogue/battle/
cinematic states, nonzero padding, and malformed guest state. A failed load
does not replace the caller's live game state.

Standard-attack presentation uses a canonical inactive state of zero remaining
ticks and actor/target `-1`. An active pose lasts at most 12 fixed updates and
must identify a joined actor and an encounter target. Leaving or completing a
battle clears it; saving during the pose restores the same remaining duration.
Enemy attack presentation lasts at most 14 fixed updates and identifies its
enemy source plus a core-member or guest target. It is deliberately transient:
it clears at encounter exit and is not restored as canonical battle state.

## Evidence profile

`packaging/full-parity.json` records every public `PB-*` requirement exactly
once. `tools/validate_parity.py` checks the profile, verifies every claimed
repository evidence path, and cross-checks stable IDs against the campaign and
cinematic index. `make test-content` emits the deterministic summary at
`build/full-parity-report.json`.
