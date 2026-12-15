# Pleb-Bound state and compatibility policy

This document fixes the runtime rules that must remain stable while the compact
campaign grows. `content/stable_ids.json` is the canonical registry for party,
ability, goods, condition, milestone, service, destination, enemy-behavior,
enemy, encounter-group, field-enemy, hazard, movement-mode, cinematic,
campaign-flag, campaign-variable, campaign-program, and world-overlay IDs.
IDs may gain new records, but a shipped ID cannot be silently renamed or
reused for a different meaning.

## Campaign slot and party-name policy

Startup enters a controller-driven selector for three independent stores:
`campaign-1.save`, `campaign-2.save`, and `campaign-3.save`. Missing stores are
shown as empty. A store that fails authentication, decoding, or state
validation is shown as unreadable and is never substituted for another slot.
Continue, rename-party, and delete are available only for a valid occupied
slot; delete has a separate confirmation screen. Canceling naming or deletion
does not write the slot. F5, F9, checkpoint phones, leaving the world for the
selector, and quit all target the active slot.

If Slot 1 is empty, startup checks the earlier single-store name
`campaign.save`. A valid state is copied into Slot 1 through the current
encoder, leaving the source untouched; invalid or absent input has no effect.
The selector itself is runtime presentation state and is not serialized into a
campaign payload.

Every new campaign names all four stable party roles through a 7-by-4
controller keyboard containing A through Z, ERASE, and DONE, then offers two
optional personal prompts using the same input path: Comfort Dish and Lucky
Sound. Every value contains one to twelve ASCII letters, apostrophes, or
hyphens. Runtime validation requires a terminating zero and a zero-filled
fixed-record tail. Names are shown in slot summaries and party UI, and
whole-word authored role-name mentions are replaced when a player chooses a
different name. The two personal answers each appear in two later optional
callbacks and never enter a balance formula. Renaming loads the chosen slot,
edits the complete profile, and writes the validated state back atomically.
Canceling either optional prompt retains its safe authored default.

The deterministic slot replay drives 540 controller actions across all three
slots. Its coverage mask `000007ff` checks two creations, two loads, five
saves, one rename, two confirmed deletions, cancel paths, one corrupt store,
cross-slot isolation, one legacy import, one exact v22 round trip, six
personal-prompt entries, four later callback substitutions, and one injected
active-store failure. A failed save-and-open request retains the playing
screen and active slot, reports the write failure, and cannot expose a stale
slot for loading. Shutdown treats only `GAME_EVENT_SAVE` as success. The
replay's golden hash is `ab693661`.

## Device-neutral input policy

The interactive adapter translates keyboard and Linux joystick events into a
stable registry of 30 semantic actions before frontend or game logic sees
them. The first 23 are remappable gameplay actions: four directions, Confirm,
Cancel, Goods, Use, Give, Drop, Help, Role command, Check, Field power, Party
status, Battle PSI, Battle item, Battle talk, Guard, Auto, Movement mode,
Destination travel, and Start encounter. The remaining seven are fixed system
routes for the system menu, quick save, quick load, reduced motion, high
contrast, timing assist, and quit. Fixed routes are available in every
context; controller users reach save, load, accessibility, defaults, and quit
through the Start menu.

Default controller bindings are context-sensitive where actions cannot occur
together:

| Physical input | Semantic actions |
|---|---|
| Pad or left stick | Move and menu selection |
| A | Confirm / Bash |
| B | Cancel / Run |
| X | Goods, Give, or Battle PSI |
| Y | Movement mode, Drop, or Battle item |
| LB | Role command |
| RB | Field power, Help, or Guard |
| L3 / R3 | Party status / Destination travel or Battle talk |
| Back / Guide / Start | Check or Auto / Start encounter / System menu |
| Button 15 | Use or the visible practice/Bash action |

The action contexts are frontend, world, battle, inventory, service,
formation, travel, field power, role command, narrative, system menu, and
binding editor. Bindings may be shared only when their actions never overlap
in one of those contexts. The binding editor exposes two keyboard columns and
one controller column for every gameplay action. Capturing a collision swaps
the old value into the conflicting slot and validates the complete matrix
before committing it. Esc opens the system menu in active play and goes
back inside menus. The alternate Back binding handles withdrawal and story
skips when Esc opens the system menu. Ctrl+C is ignored before binding
capture or movement tracking. F1–F5, F9, Menu, Q, and controller Start remain reserved
so the system routes cannot become unreachable. Delete or controller Y restores
one selected default; the system menu can restore the whole matrix.

Only the four directions allow repeat. Keyboard direction-repeat events pass
through unchanged, while other keyboard repeats are rejected. A held
controller direction emits its first repeat after 12 fixed simulation updates
and subsequent repeats every four updates. Release, disconnect, and hot-plug
state changes clear all held directions. Menus and movement therefore work
without rapid presses, while Confirm and gameplay commands cannot fire more
than once from a held input. Opening either system overlay pauses game updates,
so no action requires a precision-timed response.

On Linux, the runtime nonblockingly probes `/dev/input/js0` through `js3`,
normalizes the first two stick/pad axis pairs and common directional buttons,
and notices removal without restarting. A disconnect clears pending repeats
and returns prompts to keyboard. Any accepted keyboard or controller event
becomes the active device, and all world, battle, menu, dialogue, cinematic,
and campaign-selector prompts use that device's current bindings.

Mappings live outside campaign state in the atomic
`input-settings.save` store. Version 1 is a fixed 372-byte little-endian
payload: a `PBIN` magic, version, action count, and one 12-byte record per
action containing two 32-bit keys, one 16-bit controller code, and two zero
reserved bytes. Decode validates every range, required binding, duplicate, and
context conflict. Missing or invalid settings restore defaults without
altering any campaign slot.

The release-blocking input replay walks all 30 actions on both devices and all
twelve contexts. It records action mask `3fffffff`, device mask `00000003`,
context mask `00000fff`, repeat and prompt masks `0000003f`, hot-plug mask
`0000001f`, remap/recovery mask `0000003f`, and timing mask `000000ff`.
Alongside 54 direct translations, 60 routed actions, two synthetic repeats,
five prompt samples, one exact settings round trip, and one malformed-settings
recovery, twelve timing samples cover keyboard/controller activation, early
and late calibration, assist widening, an ordinary missed-window action, all
three patterns, and signed wraparound. Two additional 31-action physical
workflows filter, sort, share, and equip a complete four-member loadout using
keyboard and controller. Its golden hash is `31805a5b`.

## Global accessibility policy

Accessibility preferences live outside campaign progress in the atomic
`accessibility-settings.save` store and apply to all three slots. Version 2 is
a fixed 44-byte little-endian payload. Bytes 0–3 are `PBAC`; bytes 4–7 are
version 2; bytes 8–11 declare thirteen options. Bytes 12–23 store, in order,
text speed, battle speed, rolling-HP policy, UI scale, flash reduction,
encounter-cue style, reduced motion, high contrast, timing assist, master
volume, music volume, and effects volume. Byte 24 stores the signed timing
offset `[-12, 12]` biased by 12; bytes 25–43 are reserved and must be zero.
The decoder accepts the former version-1/twelve-option layout, supplies a zero
offset, and atomically rewrites it as version 2.

Every enum, Boolean, volume range, header field, payload length, and reserved
byte is validated before a profile is accepted. Missing settings start with
Normal text, Normal battle timing, Normal rolling HP, Standard UI, full
flash/shake, detailed text-and-shape encounter cues, all three assist toggles
off, and all volume levels at 10. The first valid campaign subsequently opened
imports its version-20 reduced-motion, high-contrast, and timing-assist flags
once, then writes the global profile. A malformed store is replaced with
defaults. Adjustments and restore-defaults use atomic replacement and never
write campaign state.

The runtime applies the options at their distinct boundaries:

- Slow, Normal, Fast, and Instant narrative text reveal one pending UTF-8
  character every three updates, one per update, four per update, or the
  complete line. Confirm reveals an incomplete line before it can advance the
  event.
- Relaxed, Normal, and Fast battle timing advance presentation timers at
  half, normal, or double rate and schedule Auto decisions every 24, 12, or 6
  fixed updates.
- Timing offset cycles through `-12`, `-8`, `-4`, `0`, `+4`, `+8`, and `+12`
  fixed updates. Grading and the rendered marker both use
  `floor_mod(tick + offset, period)`, so calibration changes behavior and its
  feedback together. Timing assist widens perfect/good distances from `3/10`
  to `6/15` updates.
- Slow, Normal, and Fast rolling HP move one point every four, two, or one
  fixed updates. Command Pause uses the Normal rate outside command selection
  and freezes only the otherwise-uncovered command phase.
- Compact fits the logical frame inside 85 percent of the framebuffer,
  Standard uses the integer pixel-art fit, and Large uses the maximum
  fractional full-frame fit. When the framebuffer is already an exact integer
  multiple of the logical canvas, Standard and Large may share the same
  geometry; their policies diverge at fractional fits without permitting
  cropping.
- Full flash retains shake and the authored pulse, Reduced disables shake and
  renders the pulse at one-quarter alpha, and Off disables both. Reduced
  motion independently freezes motif movement and shortens presentation
  transitions.
- Every approach state includes a shape token (`>>`, `!!`, or `<>`) plus text.
  The detailed style names the opening; the symbol style shortens the text
  without making color carry meaning.
- Master, Music, and Effects range independently from 0 through 10. Effects
  controls the sound-effect, UI, and ambience buses together.

The release-blocking accessibility replay adjusts all thirteen options and
records settings mask `00001fff`, text mask `0000001f`, battle mask
`00000007`, rolling mask `0000001f`, visual mask `000000ff`, audio mask
`0000000f`, and persistence mask `0000001f`. It covers thirteen adjustments,
five reveal samples, eight timer samples, three scale samples, six audio
samples, three persistence round trips, campaign-flag import, version-1
profile migration, malformed recovery, and atomic rewrite at golden hash
`3526d564`.

## Audio state and asset policy

The runtime cue registry has 47 stable entries. The first 34 are one-shot
effects selected from the complete 65-WAV core bank: the original 25, the
physical enemy attack, and the field step, menu cursor, scenery check,
register, dialogue text-advance, rolling-HP mortal warning, enemy surrender,
and party defeat cues. Eight entries provide four looping music themes and
four nonlooping stings; the final five provide looping ambience for the
Neighborhood, Mercantile, Civic, Uncanny, and Maple beds. Runtime selection
never depends on an area ordinal: every area authors its own `ambience` bed
and `music` track, and the Maple bed is reserved for Maple Loop.

Persistent state is derived once per fixed update with the precedence `UI >
BOSS > STRANGE > BATTLE > WORLD`. UI means the campaign-slot frontend, a
system overlay, or an inventory, formation, travel, service, field-power, or
role-command selection menu is open. Dialogue and cinematics retain their
underlying world state. Boss requires encounter mode and an authored boss
group. Strange applies when any joined core member has the Strange condition,
including during an ordinary encounter. Battle covers remaining encounters.
World covers every other game mode.

Recovery and milestone presentation temporarily override that persistent
state. A heal event starts Recovery for 2.6 seconds. A newly observed milestone
starts the Milestone sting for 2.7 seconds, while newly observed campaign
completion selects the Finale sting for 7.0 seconds. Initial synchronization
records already-earned milestones without replaying them. When a transient
ends, the most recently derived persistent state and environment resume.

| State or scene | Music cue | Loop | Scene gain | Ambience policy |
|---|---|---:|---:|---|
| World | `thinking_loop` | yes | 0.65 | Authored environment at 0.35 |
| Battle | `battle_loop` | yes | 0.78 | Authored environment at 0.22 |
| Boss | `tension_loop` | yes | 0.85 | Authored environment at 0.16 |
| Strange | `tension_loop` | yes | 0.52 | Uncanny at 0.28 and 0.88 pitch |
| UI | `menu_theme` | yes | 0.42 | Authored environment at 0.10 |
| Recovery | `start_fanfare` | no | 0.62 | Authored environment at 0.14 |
| Milestone | `win_fanfare` | no | 0.72 | Authored environment at 0.08 |
| Finale | `victory_fanfare` | no | 0.76 | Authored environment at 0.08 |
| Defeat | `defeat_sting` | no | 0.70 | Authored environment at 0.06 |

An area whose authored `music` track is `strange` selects the Strange scene
while its persistent state is World, so unsettled regions carry the tension
bed in the field. Strange-condition and unsettled-region music therefore no
longer share the menu theme. A newly observed increase in `defeat_count`
plays the party-down effect and holds the Defeat scene for 6.1 seconds.

Changing music scenes uses the mixer's 0.5-second crossfade. Ambience gain
moves linearly by 1.0 per second. An environment change first fades the active
loop completely out, stops its voice, starts the replacement at zero, and
fades toward the selected state's target. This prevents overlapping
environment beds and preserves one continuously managed ambience voice.

Confirm, Cancel, Error, Dialogue, Cursor, and Text route to the UI bus. Music and stings
route to Music, environment beds route to Ambience, and every other one-shot
routes to SFX. Master, Music, SFX, UI, and Ambience are distinct mixer buses.
The global Master and Music settings drive their matching buses; Effects
drives SFX, UI, and Ambience together.

Important one-shots temporarily duck both music and the current ambience
target. UI feedback uses 0.80 gain for 0.12 seconds. Encounter, Critical,
Victory, Level, Party, and Strange events use 0.55 for 0.42 seconds. Recovery
uses 0.55 for 0.50 seconds, and a milestone or finale uses 0.50 for 0.55
seconds. Music fades down over 0.08 seconds and restores over 0.25 seconds
after the hold; ambience follows its ordinary fade rule. A new duck extends
the remaining hold when longer and retains the lowest active gain.

The packaged runtime bank contains eight music/sting WAVs and five ambience
WAVs in mono 44,100 Hz signed 16-bit PCM. Music is original pattern-authored
synthesis without sample banks. The four captured music loops receive a
deterministic 0.25-second equal-power head/tail overlap; their manifest records
source and runtime hashes, integer-cycle provenance, and measured step/level
seam ratios. Each synthesized ambience loop has an independent recipe and
seam record. Release validation hash-checks every WAV and accepts a loop only
when it is explicitly seamless, its normalized seam step is at most 1.0, and
its seam level ratio remains between 0.25 and 4.0.

The release-blocking audio replay covers all eight states, nine scenes, five
ambiences, five buses, eight transition boundaries, six loop checks, four
duck checks, six fade checks, and four settings boundaries, plus the authored
region-music swap and the defeat, rolling-danger, and surrender cues. It
records state, scene, ambience, bus, transition, loop, duck, fade, and
settings masks `000000ff`/`000001ff`/`0000001f`/`0000001f`/`000000ff`/
`0000003f`/`0000000f`/`0000003f`/`0000000f`, with 13 state changes, 15 scene
changes, seven ambience starts, four events, 21 updates, and golden hash
`c89e5951`.

## Environment presentation policy

Every authored area selects one of four stable environment profiles:
Neighborhood, Mercantile, Civic, or Uncanny. The world renderer draws the
ordinary tile layer first, then a slowly cropped packaged backdrop, profile
lighting, and ambient animated signs or glows; field actors follow, with
profile-specific weather particles above them. Neighborhood uses drifting
leaves and warm window light, Mercantile uses receipt/glint motion, Civic uses
cool rain and institutional highlights, and Uncanny reverses its rain with a
violet dead-air treatment. Motion derives only from the fixed simulation tick.
Reduced motion fixes every crop, ambient phase, and particle position while
retaining the layer and its non-color identity.

The environment replay discovers one major authored area per profile and
captures a packaged 320-by-240 golden for each. It requires profile, ambient,
parallax, weather, and lighting masks `0000000f`, a matching-audio mask
`0000001f`; twelve
motion frames must differ in normal mode and match exactly in reduced motion.
Neighborhood, Mercantile, Civic, and Uncanny capture hashes are respectively
`f940bf23`, `14db943e`, `748bc55b`, and `5699d703`. The replay cross-checks
the five ambience traces against audio hash `c89e5951` and closes at
`0030a77d`.

## Rolling HP timing

Damage and recovery change `target_hp` immediately. At the Normal setting,
displayed `hp` moves one point toward that target every two fixed simulation
updates. Each update is classified before its presentation timers count down.
Overlapping battle presentation uses the stable precedence `TRANSITION >
ENEMY > ANIMATION > MESSAGE > COMMAND`:

| Phase | Entry condition | Rolling policy |
|---|---|---|
| `OUTSIDE` | Any nonbattle mode | Advance |
| `TRANSITION` | A battle transition is active | Advance |
| `ENEMY` | An enemy attack presentation is active | Advance |
| `ANIMATION` | A party standard-attack presentation is active | Advance |
| `MESSAGE` | A battle message/flash hold is active | Advance |
| `COMMAND` | Encounter or role-command selection with no higher phase | Advance, except under Command Pause |

At the default Normal rate, the policy deliberately has no paused battle
phase: opening holds, command and role selection, messages, party animation,
and enemy presentation all keep the same two-update cadence. The global
accessibility profile may select Slow, Fast, or Command Pause without changing
phase precedence. Reduced motion may shorten or omit presentation phases, but
it does not change the rolling cadence. Rendering never advances the clock, so
render frame rate does not control HP.

A member remains conscious and selectable while displayed HP is above zero,
even when target HP has reached zero. Recovery can raise the target during this
danger window. This state is named `MORTAL` in the runtime and battle UI. Damage
from additional hits clamps the target at zero without skipping or accelerating
the rolling clock. Healing is capped at maximum HP and can rescue a MORTAL
member before the counter reaches zero.

Once displayed HP reaches zero, that member is `UNCONSCIOUS` and is skipped by
turn and target selection. If no joined core member remains conscious, defeat
recovery runs. Victory or surrender stabilizes any still-MORTAL joined member
to a target of one HP before returning to the world. The dedicated rolling-HP
replay checks all six policy phases, the role-command submenu, phase
precedence, the two-update cadence, heal-before-zero rescue, failure,
multi-hit, healing-cap, and battle-end boundaries. It records phase mask
`0000003f`, boundary mask `000000ff`, seven phase/roll samples, five mortal
samples, and golden hash `249742ad`.

## Persistent condition policy

`content/campaign.json` authors the append-only condition catalog in the same
order as the serialized runtime enum and `content/stable_ids.json`. Every
record supplies a UI name and description, battle/field context mask, turn,
round, step, or action tick mask, effect family, ordinary/specialist cure
class, resistance policy, magnitude, and period. The compiler rejects reordered
IDs, incomplete lifecycle columns, invalid tick/context combinations, and any
adverse condition without an enemy or hazard application source. None and
Inspired are the only nonadverse records.

The adverse effects are:

- Blue and Homesick may consume a battle turn at their authored one-in-four
  and one-in-three periods.
- Strange consumes a matching turn, removes four rolling HP, and clears.
- Dizzy subtracts six Speed, lowers timing by one grade, rotates field control
  clockwise, and remains an instant-victory and mount safety condition.
- Nauseous removes three rolling HP at every battle-round boundary.
- Stunned skips exactly one ordered turn token and then clears.
- Drowsy blocks turns until its one-in-three wake boundary succeeds.
- Rerouted consumes the actor's turn and redirects an Offense-based hit toward
  another conscious party member when one is available.
- Chilled subtracts two Speed and two rolling HP each battle round; in the
  field it removes two rolling HP every fourth successful step with a one-HP
  floor.

Enemy application uses
`clamp(authored chance - member Resistance, 0, 95)`. Exact equipment immunity
bypasses that roll. Freezer Runoff is the field source for Chilled; an equipped
Raincoat blocks both its six damage and Chilled application for that wearer.
Smelling Socks, Homeward Hug, Weather Break, the Courtesy Reset Mat, and paid
care use the same curable-state policy and do not remove Inspired. Ordinary
care handles Blue, Homesick, Nauseous, Stunned, and Drowsy. Specialist care
handles Strange, Dizzy, Rerouted, and Chilled.

Unconsciousness remains a rolling-HP vital state rather than a condition enum:
it has its own UI label, action and field-movement exclusions, save boundary,
and revival path. Appending Drowsy, Rerouted, and Chilled therefore preserves
all earlier condition ordinals and requires no save-version change.

The deterministic condition replay covers all 11 catalog records plus
unconsciousness: 12 application paths, ten resistance/immunity paths, 13 tick
paths, 12 UI boundaries, 12 exact save/load boundaries, 11 battle fixtures,
three field fixtures, and ten cures. Its golden hash is `3c0d4d00`.

## Follower train policy

The world party has five ordered trail slots: Pip is the leader, the other
joined core members follow in stable role order, and an active support guest is
the tail. On every successful world step, each active follower enters the
previous safe cell of the active slot ahead of it. A turn without movement only
changes Pip's facing. A blocked step does not advance the trail.

Followers do not block the player, so reversing through a long train cannot
trap the party in a one-cell corridor. Temporary co-location is valid while a
train turns around, forms, or regroups, but every consecutive active slot must
remain on the same cell or a Manhattan-adjacent walkable cell. Inactive slots
have one canonical representation at the leader. Joining, leaving, and
rejoining compact the prior safe trail in role order without discarding member
state.

Active field enemies treat every active train cell as occupied for patrol,
flee, return, chase pathfinding, and respawn. Only Pip's cell is a legal contact
goal. This keeps followers nonblocking for party control while preventing an
enemy sprite from crossing or appearing inside the train.

Doors, defeat recovery, and destination travel use one checked transition
operation. It validates the landing tile, clears temporary movement, regroups
every active and inactive slot on Pip, starts the configured transition, and
increments the event serial before movement resumes. Version 12 and later
saves preserve each slot's exact cell and facing; older versions initialize a
fully regrouped train at their restored player position. The field replay
checks a 300-step route through narrow spaces, join/leave/rejoin ordering, 64
rapid door transitions, occupied respawn deferral, exact save/load, and
rejection of a blocked saved trail cell. It also enters and exits all 27
append-only public-interior instances, exercises their 201 linked transitions
and local interactions, and reproduces a canonical save from every room.

## Environmental hazard policy

Walkable hazards are authored records with stable IDs, unique color-independent
tile symbols, an effect, bounded power or condition, and an optional protective
item. The content compiler requires every hazard record to be placed, rejects
undefined or duplicate symbols and invalid effect metadata, keeps hazards off
area starts and door landings, proves every placement reachable, and requires a
reachable cure tile in any area that applies a walking condition. Authored
objects and visible field enemies cannot occupy hazard cells.

Freezer Runoff subtracts six from each unprotected joined member's rolling
`target_hp`, applies Chilled to unprotected core members, and subtracts six
from the active guest's HP. The effect clamps its own damage at one HP and
therefore cannot cause an unavoidable walking defeat. Chilled continues at two
rolling HP every fourth successful field step and each battle round. A
Raincoat must be equipped by a core member to protect that wearer from both
runoff effects; equipment protection does not leak to companions or a guest.

The Coupon Carousel applies DIZZY to every unprotected joined core member.
While Pip is DIZZY, each requested cardinal movement vector rotates clockwise
before collision, facing, follower, contact-direction, and hazard resolution.
This mapping is one-to-one, blocked attempts do not move the train, and a
Courtesy Reset Mat on the same reachable route clears every joined member's
negative condition while preserving Inspired. Carrying the Moon Laundry Token
protects the whole party from the Carousel because key-item protection is a
party property. Condition immunity remains an additional per-member protection.

A negative hazard condition feeds the ordinary encounter policy, so it forbids
instant field victory without changing directional opening calculation. Hazard
effects need no additional mutable save fields: v12 already stores exact
position, rolling HP targets, guest HP, conditions, equipment, inventory, and
the follower train. The field replay checks six activations covering damage,
both protection modes, rotated control, walking cure, encounter behavior,
exact save/load, and the one-HP floor.

## Movement and destination policy

Movement modes are authored in stable order. Walking always resolves one field
cell and is the canonical fallback. The borrowed Parcel Scooter is a temporary
mount available only after its configured story stage, with its key pass, on
its configured area mask, and while Pip is conscious and free of disruptive
conditions. Each direction resolves two complete ordinary field steps rather
than skipping across cells. A blocked second cell leaves the party on the first
safe cell and dismounts. Hazards, enemy contact, notice, scripted interactions,
doors, and any other nonordinary result also dismount before control resumes.

Every area authors one literal open-floor safe landing and a discovery stage.
It also authors one of five world-space kinds (`town`, `road`, `interior`,
`dungeon`, or `special`), one of four packaged environment profiles, a parent
region, and explicit major-region/public-interior/fast-travel roles. The first
twelve records remain the stable major regions and fast-travel destinations.
Every area also authors its own width and height, each bounded by the compiler
from the 20×12 content floor through the runtime's 40×24 maximum. Collision,
reachability, transitions, actor placement, overlays, camera clamping,
rendering, and pathfinding use the active area's dimensions rather than one
global map shape. Maple Loop uses 40×24 cells, or 1,920×1,152 logical pixels
at the 48-pixel world-cell scale. Its clamped 768×672 camera therefore spans
2.5 viewport widths and about 1.71 viewport heights.
The following 27 records are append-only public rooms owned by those regions;
they never consume a bit in the serialized destination mask. Region identity
remains independent from the four visual atlas/backdrop rows, so all 39 areas
render through validated assets rather than indexing graphics by area number.
The compiler proves each cell reachable and treats it, along with starts and
door landings, as reserved from field-enemy homes and movement; an authored
landing may intentionally reuse an already safe start or door landing. It also
requires every append-only public room to have exactly one entrance from its
parent region, one return door, and at least five local interactions, while the
public-interior set collectively covers shop, save, recovery, storage, hint,
and story roles. A destination becomes known only when the party visits its
major region—or one of that region's rooms—at or after the authored stage. The
Moon-Token Fold requires its late-game stage and key token, lists only known
major destinations, and never exposes a room or unknown name. Walking and fold
eligibility use a 64-bit authored-area mask; the save-compatible discovery mask
remains limited to the twelve stable destinations.

An active `NOTICE` or `CHASE` field actor in the current area interrupts the
fold. Eligibility and interruption are checked both when the menu opens and
again when travel is confirmed, so a threat that appears while choosing cannot
move the party. Successful travel uses the same checked transition operation as
doors and defeat recovery: it validates the landing, clears the mount, regroups
all core and guest follower slots, starts a transition, and increments the
event serial.

Version 13 and later saves preserve the active walk/mount state,
known-destination mask, and selected known destination. Earlier layouts migrate
to walking, infer destinations unlocked by their story stage plus the parent
region of their current area, and select that stable region. The field replay
covers authored eligibility, two-cell
resolution, collision, manual and automatic dismount, visit-only discovery,
unknown-destination filtering, whole-party landing, setup and confirmation
interruptions, exact menu/mount save-load, and corrupt movement metadata.

Cardinal movement tests a symmetric 22-by-10 logical-pixel feet box at the
proposed position. Solid tiles, authored object footprints, NPCs, and visible
field enemies all use axis-aligned feet-level rectangles; sprite pixels never
participate in collision. Resolution tries the complete distance to the next
cell center, then half that distance, then a perpendicular corner nudge only
when exactly one quarter of the proposed leading edge is obstructed. Every
query precedes movement, so collision never depends on penetration correction.
The player's logical cell remains the last center actually reached while a
legal partial step hugs a wall. Version 22 stores the signed X/Y center offset
and active-walk displacement; versions 1 through 21 migrate those fields to
zero.

## Field encounter policy

Field enemies are authored records with stable area, home cell, a pool of one
to four encounter groups, patrol radius, notice radius, leash radius, movement
pace, flee level, and respawn delay. Story stage selects the pool entry with a
bounded modulo operation, so every actor remains deterministic without adding
saved selection state. The content compiler rejects unknown or boss groups,
duplicate or oversized pools, unreachable homes, overlapping actors, blocked
or object cells, area starts, door destinations, invalid radius ordering, and
boss groups in any pool. It also requires the union of every pool to represent
every ordinary group. The 24 shipped actors therefore expose all 89 ordinary
groups through 92 pool slots in the seven field-active regions. Ordinary area
encounter strides stay at zero, so non-scripted encounters originate from
visible actors. The shipped actor order is
append-only and mirrored by `content/stable_ids.json`: the original eight
occupy the fixed v10 prefix, and the sixteen later-region actors occupy the v19
extension. Existing saves retain the same 24 actor-state records and active
battle layout; active saves made before pooled selection accept their original
source and joined groups when those groups remain in the actor pools.

One successful player step advances the field simulation once. Blocked
movement, menus, dialogue, and render updates do not advance it. Actors outside
the current area do not move, although despawn cooldowns remain measured in
successful world steps. Actor decisions consume only the saved game RNG, and
pathfinding uses the fixed grid-neighbor order.

Every actor is in exactly one of seven states:

- `IDLE` waits for its authored pace, then exposes `PATROL`.
- `PATROL` takes one seeded legal step within its home radius and returns to
  `IDLE`.
- `NOTICE` is a one-step visible and audible tell before pursuit.
- `CHASE` follows a shortest legal path for at most two cells per player step
  and gives up at its leash.
- `FLEE` is selected instead of `NOTICE` when the strongest joined member meets
  the actor's flee level. It takes one seeded legal step that strictly
  increases player distance.
- `RETURN` follows a shortest legal path to the authored home and becomes
  `IDLE` there.
- `DESPAWN` hides the actor during an encounter and its following cooldown.
  Respawn waits at one step if either the player or another actor occupies the
  home cell.

Active actors cannot enter walls, water, authored object cells, environmental
hazards, area starts, door destinations, another actor, or an active follower
cell; Pip's cell is allowed only to begin a contact encounter. These invariants
are checked both after simulation and during save decode. The seeded field
replay visits every state, rejects reserved-cell and overlap corruption, and
performs 128 safety steps in each of the twelve areas. Its broader deterministic
matrix runs 256 independent seeds for 131,072 field actions across all areas,
party/guest compositions, low and outmatched levels, and normal or disrupted
control. It checks 8,192 sampled positions for at least one legal field action,
cycles every blocked actor home through repeated one-step spawn deferral, and
requires eventual respawn after the obstruction clears.

The same replay approaches each of the sixteen appended actors from a checked
walkable cell, enters its selected group, and performs an exact in-battle v22
encode/decode/re-encode. It separately selects every one of the 92 pool slots,
proves all 89 ordinary groups reachable, and resolves eight optional interior
set-piece battles. Its regional actor mask is `00ffff00`; together with the
original prefix, this proves runtime contact and persistence for all 24 stable
actors. Return pathfinding is bounded by the same authored leash as chase and
patrol movement, so routing around an obstacle cannot produce an invalid
off-leash step. The complete field replay hash is `88f091c5`.

The same matrix performs 1,536 hard transitions through every authored door,
defeat recovery, destination travel, area starts, and safe destinations with
normal and reduced-motion timing. It validates follower regrouping, mount
dismount, landing coordinates, one event-serial increment, and a settled
transition. A total of 2,304 exact encode/decode/re-encode checks sample pending
transitions and ordinary world simulation so a valid field state cannot acquire
an overlap, stale encounter link, spawn loop, or partial landing across save.

Contact uses the facing of the actor being approached. The one-step `NOTICE`
state draws a compact tag at that actor's projected screen position, clamped
to the canvas; the ordinary persistent interaction prompt retains its existing
HUD placement. When the player enters
an actor's cell while moving in the same direction the actor faces, the player
has approached from behind and receives a `PARTY OPENING`. Front or side player
contact is `EVEN`. A code-native pointer over every packaged enemy sprite makes
its facing readable before contact. When a chasing actor enters the player's
cell while moving in the same direction the player faces, it has reached the
party from behind and creates an `ENEMY AMBUSH`; other actor-initiated contact
is even. These three outcomes enter the existing initiative policy and emit
distinct color-independent text and audio cues.

Encounter start first marks the source actor `DESPAWN`, assigns its cooldown,
then considers compatible visible actors. A candidate must share the source
group's authored join family, be no farther than five Manhattan cells away,
have unobstructed tile sight, and not be fleeing. A source plus at most one
candidate may participate, and the three-enemy battle cap is absolute. The
source contributes its full authored group; the candidate contributes the
single representative visible on the map and its rounded proportional share
of group cash and XP. A code-native line and `+` markers expose a currently
valid link before contact, while the battle header and log identify the join.

All participating actors become `DESPAWN` together and are represented by a
checked source index plus participant mask. If encounter construction fails,
the complete game state rolls back. Victory, surrender, escape, and defeat all
clear the links while preserving each cooldown. In-progress saves additionally
store the exact composite cash/XP budget, and validation reconstructs the
participant order, enemy kinds, and reward shares before accepting a load.

Instant field victory is allowed only when every joined member is READY, no
joined member has a negative condition, the opening is not an enemy ambush,
and the strongest member is at least three levels above every participating
actor's flee threshold. Every participating group must also be explicitly
ordinary: boss, dangerous, and status-critical metadata each independently
forbid instant resolution. Eligible contact never enters the battle mode,
despawns the same actors, retains the successful player step, and applies the
normal capped cash, XP, level, recovery, and drop reward path. The field replay
checks the threshold, ambush exclusion, all three safety exclusions, exact
rewards, and the absence of a battle scene.

## Party stat and progression policy

`content/campaign.json` owns the stable Pip, Mo, Dot, and Beryl member order,
identity text, resource constants, evasion bias, and eight growth curves:
Offense, Defense, Speed, Nerve, Vitality, Intellect, Luck, and Resistance.
Every curve is an integer `(base, gain, bend)` record evaluated from level 1
through 20. For level `L`, let `S = 19` and `s = L - 1`; then:

`value = base + round_half_up(gain × (100 × s × S + bend × s × (S - s)) / (100 × S²))`

This makes `base` the exact level-1 value and `base + gain` the exact level-20
value. Bend is restricted to `[-50, 50]` and changes the middle of the curve
without moving either endpoint. The compiler and runtime independently require
valid, monotonic results, safe derived resources, unique member identity/role
text, stable party order, and a distinct same-level stat vector for every pair
of members. The shipped curves also preserve or raise every HP/PP ceiling from
the preceding v17 rules at every level, so a full-resource save never becomes
invalid when these authored curves replace the prior linear derivation.

The visible stats have these direct mechanical responsibilities:

| Stat | Runtime responsibility |
|---|---|
| Offense | Bash base damage and Pip's Curveball power |
| Defense | Incoming physical and ability damage |
| Speed | Initiative, escape comparison, and part of Evasion |
| Nerve | Bash critical chance and a lethal-damage hold at one target HP |
| Vitality | Maximum HP and Mo's Cover recovery |
| Intellect | Maximum PP, PSI amount/reliability/defense growth, Forecast/Diagnose, and Beryl's repair progress |
| Luck | Accuracy, Evasion, PSI reliability, and Forecast reliability |
| Resistance | Probability of resisting an attached hostile condition |

Maximum HP is `hp_base + hp_per_vitality × Vitality`; maximum PP is
`pp_base + pp_per_intellect × Intellect`. Defense is the Defense stat plus all
equipped Defense. Speed is the Speed stat plus half Bond rounded down, with
Dizzy subtracting six, Chilled subtracting two, and a minimum of one. Accuracy is
`clamp(75 + Luck + floor(Bond / 2) + equipment Accuracy, 25, 100)`.
Evasion is
`clamp(floor(Luck / 2) + floor(Speed / 8) + evasion bias +
floor(Bond / 2) + equipment Evasion, 0, 75)`. Inspired adds five to
Accuracy and Evasion. Resistance is
`clamp(Resistance stat + Bond + equipment Resistance, 0, 90)`, with Inspired
adding ten.

The authored XP curve uses `(18, 342, 0)`, so advancing from current level
`L` costs exactly `18 × L` XP for levels 1 through 19. XP is stored within the
current level: each level-up subtracts its threshold, recomputes maximum HP/PP,
and refreshes learned abilities from authored level and Bond requirements.
Multiple levels may resolve from one reward. Level 20 is the cap and has the
single canonical zero-XP representation.

Encounter XP is computed before victory recovery. A joined conscious member
receives 100 percent of the displayed base XP. A joined unconscious member
receives 50 percent. A member at least two levels below the strongest joined
member receives a 150-percent catch-up multiplier; it composes with the
unconscious policy, so that case receives 75 percent. Integer multiplication
and division are ordered exactly as stated and round down. Absent, guest, and
level-cap actors receive no core-member XP. Battle and instant-victory messages
display the base reward and both policy percentages.

The deterministic progression replay checks 20 XP-curve points (19 advancement
thresholds plus the cap endpoint), all 80 member/level pairs, 640 stat values,
168 derived-resource and mechanic samples, 16 reward-policy boundaries, 880
level/Bond ability-unlock combinations, the Nerve critical formula, 800
exhaustive Nerve lethal-survival samples, the displayed Nerve explanation, and
a byte-identical v22 save round trip. Its golden hash is `dcc2235c`. Curves and
policies are immutable content; the existing saved level, XP, Bond, equipment,
condition, HP, and PP
fields reproduce every derived value, so no save-layout change is required.
The decoder accepts and discards a prior v17 level-20 XP surplus, producing the
single current cap representation on the next save.

## Field action and status policy

Field actions share the same `pleb_control` boundary used by menu and replay
input. The runtime keyboard adapter does not bypass it for Check, Power,
Inventory, or Status. Interaction range is Manhattan distance one from an
authored object, including the object's own cell.

| Field verb | Shared control path | Object in reach | No object in reach |
|---|---|---|---|
| Converse/activate | Confirm | Opens authored dialogue, then resolves its object script | Reports that nobody nearby has useful gossip without changing mode |
| Check | Check | Describes the nearby object kind without opening dialogue or resolving a script | Describes the current area, ground, hazard, or visible out-of-range marker |
| Field ability | Power, directions, Confirm | Opens the field-power menu and applies the selected legal effect | Identical; object proximity cannot hide recovery or travel tools |
| Goods | Inventory, Use, directions, Confirm | Opens personal goods and resolves a field-use policy | Identical |
| Equipment | Inventory, directions, Use, Confirm | Performs the same eligible, capacity-atomic equipment transaction as any other field cell | Identical |
| Status | Status, directions | Opens status/formation and changes the selected joined member | Identical |

Check is observational: it never advances dialogue, runs a service, awards a
good, changes a flag, or spends a resource. A chapter-gated object may be seen
and checked before it can be activated, and the check message states the
required chapter. Power and Status act as their own close/cycle controls while
their menus are active; Cancel always returns to the field without spending PP
or changing goods.

The status/formation panel is the information audit for one selected member:

- `HP displayed>target/maximum` exposes the rolling value, pending destination,
  and ceiling together; PP shows current/maximum, and XP shows stored progress
  plus the exact amount remaining or `MAX`.
- `BASE O D S N V I L R` is Offense, Defense, Speed, Nerve, Vitality,
  Intellect, Luck, and Resistance from the authored level curve.
- `TOTAL O D S A E R C H` is equipment-adjusted Offense, total Defense,
  condition/Bond-adjusted Speed, Accuracy, Evasion, Resistance, neutral-timing
  critical chance, and lethal-damage hold chance. Their exact formulas are in
  “Party stat and progression policy” and “Ability catalog and field-use
  policy”; battle row multipliers are shown by the selected Front/Back label.
- `GEAR W B H C` names the weapon, body, head, and charm. Role, unique command,
  New/Practiced state, and the complete authored field trait are visible on the
  same panel.

The release-blocking field-action replay performs both an in-range and
out-of-range walk using only `game_apply_control`. It reaches all six verbs,
actually spends PP on a legal heal, consumes a healing good, equips a weapon,
navigates status, and closes every transient menu. It records action mask
`0000003f`, twelve range/action pairs `00000fff`, status-information mask
`000003ff`, 37 controller steps, two executions per verb, and golden hash
`b20fb16f`. The render suite separately captures nonmatching displayed and
target HP, partial PP/XP, a condition, four equipped goods, totals, role, and
the wrapped field trait. No new persisted field is required.

## Data-driven object-role policy

An object may carry any validated combination of nine role bits: Talk, Check,
Item Use, Conditional, Movement, Container, Door, Switch, and Sequence. The
compiler requires at least one production fixture for every role and rejects
unknown or duplicate roles. It also validates each role's operands:

- Talk uses an NPC and authored dialogue; Check adds localized observational
  text without running the action.
- Item Use names one catalog good and whether it is consumed. Resolution finds
  a group-owned key or a joined member's personal good, rejects a missing good
  before dialogue, and applies the declared consumption policy atomically.
- Conditional compares one authored object flag with a Boolean state and
  provides localized blocked text. A Switch is a one-shot, reward-free object
  that sets such a flag.
- Movement names a distinct open cell and a reusable state flag. Before the
  flag the object occupies its base marker; afterward lookup, interaction,
  tile presentation, and rendering use the moved cell. The base cell becomes
  ordinary floor. Because position is derived from the existing 64-bit object
  state, save compatibility does not change.
- A Container has one one-shot state flag and a bounded goods/cash reward.
  Reopening it cannot duplicate the reward. A Door uses its authored safe
  landing, while a Sequence hands control to the bounded campaign VM.

The deterministic object-role replay discovers fixtures by role bits rather
than stable object names. It compiles and executes all nine roles, covers the
missing-item and false-condition rejection paths, activates a switch before
its dependent object, preserves an unconsumed key, checks a one-shot container,
round-trips a moved object through v22, follows a door, and launches a campaign
program. Fixture and behavior masks are both `000001ff`; it records nine
fixtures, nine successful role interactions, two blocked interactions, one
exact round trip, and golden hash `b0ae94da`.

## Ability catalog and field-use policy

The campaign authors exactly 32 PSI records, eight for each core member. Every
record has a stable ID and explicit owner, effect, target mode, PP cost,
consume policy, level/Bond/story-stage requirements, category, family, tier,
and battle/field context mask. The categories are offense, recovery, status,
defense, assist, field, teleport, and special. The compiler and runtime
independently require two or more records in every category, reject
effect/target/context mismatches, require contiguous tiers within a family, and
require at least one four-tier family whose effect, reliability, cost, and
target breadth never regress. Curb Pulse is the checked four-tier family: its
targets grow from one enemy to one enemy kind to all enemies while authored
power, Accuracy, and PP cost increase.

Level, Bond, and story stage must all meet a record's unlock boundary. Learned
bits refresh after progression, story advancement, new-game setup, and every
save decode. The append-only stable ability order preserves the original first
16 bit positions while the catalog grows to 32 records. Battle selection and
Auto consider only learned battle-context records; the field menu considers
only learned field-context records.

P opens the transient field-power menu from the world. Up/Down selects a
learned field record, P cycles conscious casters, and Left/Right selects a
legal conscious ally, an unconscious revival target, or a known destination as
appropriate. The menu exposes caster PP, category, tier, exact cost, target,
and effect text. Sidewalk Patch raises rolling target HP, Weather Break clears
the joined party's adverse conditions, Revival Receipt restores a downed
member at one displayed HP with a positive rolling target, Curb Recall returns
the whole party to its checkpoint, and Visited Route Fold uses the same checked
known-destination landing operation as other travel.

`on_cast` records pay their PP once a legal battle cast begins, including an
authored miss, resistance, or immunity. `on_effect` records pay only after at
least one legal target changes. Field recovery and travel are `on_effect`;
full resources, a conscious revival target, insufficient PP, an unknown or
current landing, a battle-only record, an unsafe landing, and an alerted-enemy
interruption all preserve PP and report the reason. A successful relocation
checks the landing before paying, moves the complete party atomically, then
closes the menu.

The power menu is presentation state rather than a new save boundary. Encoding
while it is open canonicalizes mode and return mode to world while preserving
the selected stable ability and target/destination state; decoding and
re-encoding produces the same v22 bytes.
The deterministic power replay checks all 32 records, eight categories, 28
families, four tier steps, 104 exact and immediately-below unlock boundaries,
16 battle fixtures, 13 field fixtures, seven recovery boundaries, 15 PP-policy
boundaries, and one exact v22 round trip. Its golden hash is `a2c72d2e`.

## Battle sequence policy

Each round creates one action token for every conscious joined member and every
active enemy. Party speed follows the authored Speed formula above; enemy speed
is authored speed plus half story stage.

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

Equipment may also declare exact condition-immunity bits. An immunity bypasses
the probability roll and is logged as equipment immunity; a failed ordinary
roll is logged as resistance. The Raincoat demonstrates Blue immunity and the
Friendship Pin demonstrates Homesick immunity. Their numeric bonuses remain
visible in item descriptions. The status/formation screen shows all eight
authored stats; displayed, target, and maximum HP; current and maximum PP;
condition; level and XP remaining; equipment-adjusted Offense; total Defense,
Speed, Accuracy, Evasion, Resistance, critical chance, and lethal hold chance;
all four equipment slots; role command and practice state; field trait; and
Front/Back row for the selected member.

Timing input is an optional modifier rather than a progression gate. Center
uses a 60-update cycle with its target at 30, Bounce folds a 48-update cycle
onto a target at 12, and Double uses a 72-update cycle with targets at 18 and
54. Standard perfect/good distances are 3/10 updates; assist widens them to
6/15. The global signed calibration offset is applied before both grading and
marker rendering. Grade zero remains a legal ordinary Bash with positive base
damage and advances the actor token normally. The input replay's twelve-vector
device/latency matrix locks those rules at mask `000000ff`.

A basic Bash first calculates its base damage as Offense plus equipment
attack and four per timing grade, minus enemy Defense. Inspired adds four. It
clamps at one and then applies the Back-row three-quarter multiplier rounded
down. A perfect timing grade guarantees both contact and a critical. Otherwise
contact chance is
`clamp(Accuracy + 6 × grade - enemy Evasion, 35, 100)`. A seeded uniform
variance in `[-2, +2]` is applied to the base and clamps at one. Non-perfect
critical chance is
`clamp(5 + floor(Nerve / 2) + Bond +
floor(equipment Accuracy / 2) + 8 × grade, 5, 35)`.
A critical multiplies the varied result by three halves rounded down. The
battle log reports miss rolls, variance, final Accuracy chance, and critical
arithmetic.

Incoming physical damage first subtracts total Defense from authored attack
plus story scaling. Ability damage subtracts half total Defense rounded down.
Inspired then subtracts two and the result clamps to at least one. Guard halves
that amount rounded up; Back-row protection then multiplies it by three
quarters rounded up. Each landed hit then applies its authored uniform damage
variance and clamps at one. PSI and role commands retain full effect from
either row, making Back useful for support at the cost of basic offense while
Front actors protect them by drawing three times as much enemy attention.
Battle cards name and visually indent each row.

Every enemy declares a compiler-checked `PHYSICAL` or `ABILITY` attack class.
Every enemy also declares
Accuracy, Evasion, damage variance, one to three hits, condition chance and
Resistance, and a `NONE`, `PHYSICAL`, `ABILITY`, or `ALL` dispel class. Each hit
uses `clamp(enemy Accuracy - member Evasion, 25, 100)` and resolves
independently against the same selected target. A miss consumes no shield,
counter, or reflection and cannot attach a condition or dispel anything.
Landed hits use this exact defensive order:

1. A one-use reflection consumes one charge before an ability hit, returns the
   full incoming amount to its source, and prevents damage, shield use, and the
   attached status.
2. Otherwise the matching shield absorbs up to its strength. A physical shield
   consumes one hit even when it absorbs only part of the attack and clears
   after its last hit. An ability shield does not consume per hit; every active
   member's duration decreases at round end, including the round it was cast,
   and clears at zero.
3. Unabsorbed damage reduces rolling target HP. If positive prior target HP
   reaches zero, Nerve receives one independent roll against
   `clamp(floor(Nerve / 2), 0, 30)` percent. Success holds target HP at one;
   the log reports holds, attempts, the last roll, and the displayed chance.
   An attached status is attempted only when at least one damage point remains,
   so a fully absorbed hit blocks it. Equipment immunity wins before
   probability. Otherwise its chance is
   `clamp(authored condition chance - member Resistance, 0, 95)`.
4. A physical counter triggers only after damaging physical contact, consumes
   one charge, and returns its stored power plus half the unabsorbed damage
   rounded down. Reflection and counters can resolve their source immediately.
5. After counter resolution, a damaging hit applies its authored dispel class.
   Physical dispel clears physical shields and counters; ability dispel clears
   ability shields and reflection; all dispel clears both families. This
   ordering lets the current hit use and trigger a defense while exposing later
   hits in the same action.

Recasting a defense refreshes rather than stacks its strength and charge or
duration. All four effects are battle-scoped and clear on a new encounter,
victory, surrender, escape, or defeat. Party cards expose active charge counts
as `P`, `A`, `C`, and `R` badges. The newest three battle explanations remain
visible in newest-first order; they distinguish attack class, rolling damage,
the actual attached condition, immunity, absorption, counter damage, and
reflection. Multi-hit summaries state attempted and landed hits; formula lines
show Accuracy minus Evasion and authored variance; condition lines distinguish
applied, resisted, and equipment-immune outcomes; defense lines name
absorption, reflection, counters, and dispel. The log itself is presentation
history rather than canonical game state, so loading an in-progress battle
reconstructs a single deterministic resume entry.

The battle replay also treats the visible log as a ten-question usability
contract. Separate runtime vectors answer damage/accuracy, resistance,
authored immunity, shield/counter, pending rolling-HP danger, status
application, Mood before/after and threshold, surrender cause, XP/cash/Bond
rewards, and newest-first history. The questionnaire mask is `000003ff`, all
ten answers are required, and the complete battle replay hash is `bb412770`.

Offensive PSI also uses authored reliability. Its technique bonus is one third
Intellect, one quarter Luck, half Bond, equipped Accuracy, four per timing
grade, and five while Inspired, with each division rounded down. Damage chance is
`clamp(power Accuracy + technique - enemy Evasion, 5, 100)`. A multi-hit
damage power splits its total amount across its authored hits, with any
remainder assigned to earlier hits, and rolls each hit independently. Mood and
sleep chance substitute enemy condition Resistance for Evasion and clamp to
`[0, 95]`; a failed roll is a visible resist, while authored PSI immunity
bypasses the roll. Dot's Forecast uses the same visible principle with
`clamp(70 + floor(Intellect / 2) + floor(Luck / 2) + Bond +
5 × grade - enemy Resistance, 0, 95)`.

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
who still needs it. If none applies, Auto chooses the highest useful, unlocked,
and usable tier from the member's role family before falling back to tier one.
It never selects run, a key item, or an unavailable role gadget. Adversarial
replay vectors cover emergency items, healing PSI, protected keys, low PP,
authored immunity, redundant status, all four defensive choices, fully
protected recipients, attack-class mismatch, surrender, role-gadget
availability, persistence, save/load, paced continuation, and both explicit
and selection-driven interruption.

## Battle visual profile policy

Maple Loop's ordinary field presentation uses the packaged
`maple-loop-world-v1` 1,920×1,152 world plate. Its 40×24 logical-cell bounds
remain authoritative for collision, actors, objects, transitions, camera
clamping, and saves; the renderer crops the corresponding continuous image to
the 768×672 camera. The older environment-cell path remains the
deterministic fallback when that plate cannot be decoded during development.

Every encounter group names one append-only battle-visual profile. The catalog
contains the complete Cartesian product of four packaged environment backdrops
(`neighborhood`, `civic`, `mercantile`, and `uncanny`) and six original motif
layers (`rings`, `rails`, `forms`, `weather`, `signal`, and `tide`). Stable
profile IDs live in `content/stable_ids.json`; the compiler rejects an unknown,
duplicate, unused, or incomplete profile and runtime validation repeats the
index and coverage checks.

The packaged PNG backdrop is selected by the profile rather than by the
current area. A deterministic code-native layer then draws the profile's motif
with distinct geometry, so profile identity does not depend on color alone.
Reduced motion freezes animated offsets without removing the motif, and high
contrast keeps the same shape vocabulary with access-safe colors. Missing or
invalid packaged graphics continue through the existing deterministic
fallback.

Ordinary battle rendering consumes the full 512×448 canvas. It layers the
selected environment and animated motif behind large packaged enemy images,
then draws target brackets, a bounded message/timing panel, commands, and four
rolling party-status cards. Enemy HP, Mood, formulas, order scores, escape
percentages, target trajectories, and the causal log are restricted to the
transient debug presentation.

Field bodies share one stable ground-contact-Y queue across the player, party,
guest, NPCs, field enemies, authored objects, and procedural structures. Exact
ties resolve by explicit bias, kind, and stable key. Contact shadows render in
a prepass; tall painted-plate tiles and object fronts are recomposited from the
existing plate art at their authored baselines, so a character can pass behind
an awning, stair, bush, or fixture without a second asset pipeline.

The render suite captures all 24 profiles in addition to every authored area,
menus, VM cinematic, ending, postgame, controller-prompt, system-menu, and
binding-editor states, plus the complete Accessibility page and a large-UI,
flash-off, symbol-cue encounter, the optional-personal-answer frontend, and
paired default/debug field and battle views. Its 99-state suite hash is
`0763ed17`; the representative encounter frame hash is `d6dbfdfd`.

The debug presentation flag is transient input/runtime state and is never
serialized into a campaign or settings store. Ordinary startup, `game_render`,
and an input system with the flag clear use the player presentation: field
join lines, facing vectors, patrol/return codes, raw enemy formulas, action
scores, escape percentages, and the persistent causal log are hidden.
`--debug-overlay` and its `--debug-battle-overlay` alias opt into those
diagnostics and mark the frame `DEBUG`. The render suite requires both field
and battle debug captures to differ from their default counterparts.

## Localization and text-layout policy

`content/locales/en-US.json` owns the stable English text catalog. Its 3,563
records comprise three format templates and 3,560 strings across the content,
dialogue, accessibility, and runtime domains. The deterministic
compiler derives the expected records from `content/campaign.json`, the
cinematic index, and the runtime text-bearing modules. It rejects a missing,
stale, duplicate, reordered, or malformed ID; changed source text or layout
metadata; non-ASCII glyphs; undeclared or wrongly typed placeholders; malformed
one/other plural branches; and any pseudolocalized value that exceeds its
declared line budget. The checked JSON hash is `26e65994`; the compiled-table
CRC is `0da75f7c`.

Runtime format values have explicit integer or text types. Plural templates
choose `one` only for the integer value 1 and use `other` otherwise. Inventory
transformation deadlines, save step counts, and checkpoint remote-call counts
exercise these templates. The embedded font contract is printable ASCII
32–126. `PLEB_BOUND_LOCALE` accepts `en-US` or the marked, vowel-expanding
`qps-ploc` pseudolocale; any other value is rejected before startup.

The localization replay pseudolocalizes and wraps every catalog record, checks
source and expanded glyph coverage, and exercises successful text/integer,
singular/plural formatting plus missing-value, wrong-type, and bounded-output
failures. Its render matrix covers every game mode, all three campaign
frontend states, and all three system overlays at 640 × 400, 960 × 540, and
1280 × 800 under Standard, Compact, and Large UI fitting. Required masks are
domain `0000001f`, format `0000007f`, glyph `00000007`, layout `0000001f`,
screen `0007ffff`, scale `00000007`, and size `00000007`. All 171 frames and
2,838 text draws must complete with zero canvas clips; the replay hash is
`284285cb`.

## Presentation performance policy

`--render-performance-test` constructs 184 hot frames after the graphics
catalog and renderer are initialized. Its required coverage masks are:

- framebuffer sizes `00000007`: 640 × 400, 960 × 540, and 1280 × 800;
- UI scales `00000007`: standard, compact, and large;
- presentation classes `000000ff`: world, battle, text, windows, transitions,
  effects, cinematics, and the campaign frontend;
- battle visuals `00ffffff`: every one of the 24 environment/motif profiles;
- access combinations `0000000f`: standard, reduced motion, high contrast,
  and reduced motion plus high contrast;
- effect paths `000000ff`: world motion, enemy motion, attack animation,
  encounter transition, camera movement, fade, pulse, and shake/flash;
- asset paths `00000003`: complete packaged graphics and code-native
  fallback.

The individual frames include all 39 authored areas, all thirteen cinematic
plates, gameplay modes, all three system overlays, all three campaign
frontend screens, and representative animated and transition states. A
deterministic sample of each finished framebuffer produces matrix hash
`ff80f753`.

Timing uses process CPU time around `game_render_with_input` or
`game_render_save_system_with_input` only. Asset decoding, renderer resizing,
and matrix hashing remain outside each measurement. The release-blocking
limits are 25 ms average, 33.333 ms p95, and 66.666 ms worst frame, retaining
a 30 Hz minimum performance budget while allowing one isolated outlier.
Sanitizer builds run the identical structural matrix without enforcing
uninstrumented timing. A separately linked allocator-interception executable
runs all 184 frames and requires zero `malloc`, `calloc`, `realloc`, or `free`
operations during every steady-state render call.

The shared top-down renderer offers `ki_td_soft_rgba_nearest`: it samples
covered destination pixels once and honors authored alpha, including at
fractional view scales. The legacy coverage APIs keep their existing behavior.
Opaque sprites must remain opaque; preserving the old translucent grid is not
a compatibility requirement. Tests cover fractional opacity, clipping, padded
source stride, integer compatibility and allocation-free drawing.

Interactive field movement uses six simulation ticks (0.2 seconds) per
stride, independent of OS repeat. `ki_td_motion` tracks previous/current/target
positions for every party member, guest and field enemy. Camera and actor
samples share the clock alpha. The game configures a 30 Hz simulation clock instead of
inheriting the SDK default. Tracks are transient and reset on load or map
changes; the v22 codec and collision positions are unchanged. Field input keeps
one short tap, prioritizes the most recent held direction, and clears on menu
entry, focus loss or controller disconnection. Rendering targets 60 Hz while
the existing CPU budget remains the minimum performance gate for large frames.

The bus and car use complete RGBA assets parked along the street. They share
actor depth sorting. Collision tiles from the baked map are never copied back
as opaque foreground rectangles; the bus silhouette regression checks the
exact gate cells that previously erased its body.

## Release storage, diagnostics, and soak policy

All mutable runtime stores resolve beneath `$XDG_DATA_HOME/pleb-bound`, or
`$HOME/.local/share/pleb-bound` when XDG data storage is unset. Each directory
component is opened without following symbolic links. The application
directory is normalized to mode `0700`; every save, settings file, and runtime
log is mode `0600`. Writes use a unique same-directory temporary file followed
by `fsync`, rename, and directory `fsync`, so an interruption can leave at
most an ignored temporary entry beside the previous canonical state.

`runtime.log` is a raw, bounded ASCII diagnostic stream. Each record has the
fixed schema
`PLEB1 seq=N event=E result=R code=N content=XXXXXXXX save=N`.
Events and results come from closed enums. Records carry no timestamp, host or
filesystem path, player-authored name, dialogue, or arbitrary text. The stream
is capped at 16 KiB; a complete `rotate` record begins a new stream before the
next event. Every update is itself committed through the atomic state writer.
Malformed or oversized prior logs are replaced by a recovery record.

Interactive startup records graphics, save, input, audio, terminal, renderer,
and fixed-step clock status. SIGINT, SIGTERM, SIGHUP, and SIGQUIT only set an
orderly-stop request. The main loop then saves an active slot, restores the
terminal and signal scope, shuts down subsystems, and records the stop result.
Unexpected storage failure degrades diagnostics without exposing a path or
preventing an otherwise playable session.

The quick readiness replay performs 36,000 updates and is part of every GCC,
strict-Clang, and sanitizer test run. It checks the `0700`/`0600` modes,
structured-log grammar and bound, canonical loading in the presence of an
incomplete atomic-write temporary, a delivered SIGTERM followed by an exact
durable save, mixed world/battle coverage, and four codec round-trips. Its
golden hash is `fc176c1a`.

The full release soak performs exactly 2,592,000 fixed updates: 24 simulated
hours at 30 Hz. The pinned route contains 2,212,150 world and 379,850 battle
updates across 13,650 encounters. It completes 48 exact
encode/decode/re-encode boundaries and four atomic save/load boundaries, with
all game invariants checked after every update. Its golden hash is `b4768077`.

The package contract fixes Linux x86-64, little-endian ELF64, the System V ABI,
PIE, GNU_RELRO, a non-executable stack, the glibc x86-64 interpreter, no RPATH
or RUNPATH, and the exact three-library dependency allowlist. Package
validation extracts only regular files and directories, makes the installation
and working directory read-only, runs six commands under a minimal
environment, compares every installed byte and mode before and after, and
accepts writes only in the private XDG state directory.

## Enemy behavior policy

Six append-only behavior profiles own a target policy and Strike, Mend, and
Rally weights that total 100. The target policies are seeded random, lowest
rolling target HP, highest PP, Front row, and Back row; a row policy falls back
to a conscious seeded target when that row is empty. Strike runs the existing
multi-hit attack pipeline. Mend restores the acting enemy by its authored
support power, and Rally restores that amount of Mood to every active enemy
without exceeding each record's authored maximum. An unavailable support
action falls through to Strike rather than wasting a token.

Every enemy record names a primary profile, a phase profile, and a low-HP
threshold. At or below that percentage of maximum HP, the phase profile is
selected before the token's seeded action and target are resolved. The content
compiler requires all six profiles to be used, all five target policies and
three actions to be represented, every weight vector to total 100, and support
power whenever either profile can Mend or Rally.

A physical defeat is processed exactly once. Quiet has no group mutation;
Soften lowers the remaining enemies' Mood and may push them across their own
surrender thresholds; Fortify restores remaining HP; and Harden restores
remaining Mood. Surrender does not fire a physical-defeat effect. The
`DEFEATED` enemy state is appended after the earlier serialized enemy
conditions, and old zero-HP battle saves remain valid.

An encounter group may author one reinforcement enemy and a round from 2
through 20. The caller must begin with fewer than three enemies. At the
configured round boundary the enemy is appended once, receives normal story
scaling, joins the newly built action order, and cannot be called again.
Presence is inferred from the bounded enemy count, so the complete reinforced
battle reproduces in the unchanged battle-state prefix without a new
serialized flag. Field encounters retain their original field-actor mask and
cash/XP reward when this reinforcement arrives; validation accepts only the
authored enemy at or after its configured round. A fresh-save campaign
playthrough saves and resumes at that point and rejects altered enemy identity,
reward, or early-round metadata.

The deterministic enemy-behavior replay covers mask `000000ff`, all six
profile bits, five target-policy bits, all three action bits, all four defeat
bits, all 60 enemy phase records, one reinforcement, UI names, and one exact
reinforced-battle round trip. Its golden hash is `99122ff1`. The condition
replay separately executes every authored adverse application and resistance
source.

## Role practice policy

Each core member owns one zero-PP role family with three catalog-authored
techniques. Tier one is available at level 1; tier two requires level 5, Bond
2, and chapter 2; tier three requires level 9, Bond 4, and chapter 4. All 12
stable records declare owner, family, tier, unlock gates, effect, target,
power, accuracy, and an optional required item.

- Pip's Curveball pierces half Defense, Split Curve reaches every active
  complaint, and Mercy Curve combines nonlethal damage with sharp Mood
  pressure.
- Mo's Cover raises one selected ally's rolling target HP and makes Mo Guard,
  Brace Line shields every conscious ally from physical attacks while Mo
  Guards, and Last Stand revives or stabilizes one selected ally while Mo
  Guards.
- Dot's Forecast lowers Mood and tests Confused, Sleeping Front applies Mood
  and sleep pressure to a matching enemy group, and Bright Spell Inspires
  every eligible conscious ally.
- Beryl's Diagnose lowers Mood and reports current HP, attack class, hit count,
  Evasion, Resistance, and authored immunities. Debug Ping deals technical
  damage to a matching enemy group. Courtesy Beeper uses Beryl's repaired
  gadget as a reusable whole-party ability shield.

`R` opens a transient role-family selection mode over the encounter. Up/Down
selects a tier, Left/Right selects one-enemy, enemy-group, or one-ally targets,
Enter confirms, and `R` or Cancel returns to the encounter. The panel exposes
`READY`, `LOCKED`, and `NEED ITEM` states plus exact level/Bond/chapter gates.
A locked technique, missing gadget, canceled menu, or target invalidated while
the menu is open spends neither a turn nor an item. Auto chooses the highest
useful unlocked and usable family technique, falls back safely, and never
chooses a missing Courtesy Beeper.

Before an active member has practiced their family, the manual battle footer
shows its exact `R` prompt. A successful manual Role command sets that member's
bit in the persistent practice mask; an Auto-selected Role command deliberately
does not grant credit. The formation screen labels every joined member's
family as `NEW` or `PRACTICED`, so progress remains visible outside the
immediate turn. Repeating a practiced command is legal and idempotent.

The deterministic role replay checks all 12 techniques and effects, all four
owners and families, five target modes, 36 exact/below-bound unlock samples,
13 target samples, 38 controller operations, three invalidation cases, three
Auto choices, and one exact transient-menu save normalization. Its checked
coverage mask is `000003ff` and its hash is `6dbb6c78`. The earlier mixed-party
replay continues to lock the tier-one HP, rolling-recovery, Guard, Mood,
Confused, scan, and immunity-report vectors and proves Auto cannot dismiss the
tutorials.

The selected family tier is presentation state rather than persistent campaign
state. Encoding while the role menu is open canonicalizes it to encounter mode
with a world return, while preserving the current action token, targets,
battle state, and persistent practice mask. Decoding initializes every family
to tier one, and encoding the restored state reproduces the same v22 bytes.

## Cross-system balance and Bond policy

The balance gate compares all four members at levels 1, 5, 9, and 20. Every
pair has a distinct eight-stat vector at every sampled level. Mo owns the
largest HP pool plus the strongest Defense and Nerve anchors; Dot owns the
largest PP pool plus the strongest Speed and Intellect anchors; Beryl owns the
strongest Resistance anchor; Pip develops the strongest late-game Offense
while keeping balanced Speed and Nerve. The restricted Forecast Cap, eight
owner-specific abilities per member, and distinct field effects—recall,
revival, travel, and Beryl's recovery/cure pair—separately prove equipment,
ability, and field-role asymmetry.

PP and goods retain explicit opportunity costs. Auto uses a healing good for a
MORTAL target before paid recovery, permits emergency PSI to cross its four-PP
reserve, and otherwise falls back to a legal zero-PP role technique. At level
one the authored recovery bands are Hero Sandwich 40, Rolling Patch I 36,
Pocket Bread 28, and Cover 15. Pip's paid attack and Dot's paid Mood power
likewise exceed their tier-one free effects, while the free techniques retain
their distinct defense, scan, condition, group, and nonlethal utility. Fizzy
Juice restores 18 PP, Smelling Socks cures without restoring HP, and the
Courtesy Beeper remains present after its reusable role effect.

The rescue matrix enters MORTAL through direct damage and round-end Nauseous,
then checks healing goods, healing PSI, Cover, displayed-HP roll-up, unattended
unconsciousness, and Last Stand after the window closes. Condition interactions
also lock Inspired's Accuracy/Evasion/Resistance boost and one-action expiry,
Bright Spell's refusal to overwrite an adverse condition, affordable Auto
cure versus zero-PP fallback, and Raincoat protection against field damage plus
Chilled.

HP defeat and surrender award the same base cash and XP. A peaceful resolution
adds one Bond to every joined member below the visible cap of 10; its result
message names both the cause and cap. An authored companion scene adds two to
its named member and reports the resulting value out of 10. Bosses have no
blanket surrender lock: their authored PSI immunity is evaluated normally, so
the Moon principal rejects Mood and sleep PSI while Talk and non-PSI role
pressure remain legal. Either forceful or peaceful scripted victory advances
the same campaign object.

Three actual start-to-ending route fixtures bound Bond without repeated
encounter farming:

| Style | Optional companion scenes | Peaceful bosses | Final P/M/D/B Bond |
|---|---:|---:|---:|
| Direct | 0 | 0 | `0/0/0/0` |
| Social | 4 | 1 | `3/5/5/3` |
| De-escalating | 4 | 3 | `5/7/7/5` |

The direct route proves Bond is not a campaign gate. The de-escalating route
reaches all four tier-three role Bond requirements through finite authored
content. Bond 10 cannot increase further. Its documented mechanical effects
remain Speed, Accuracy, Evasion, Resistance, critical chance, PSI reliability,
Talk range, ability and role unlocks, and Beryl's repair progress.

The deterministic balance replay checks coverage mask `000003ff`, all 12 role
bits, all three route bits, 34 identity samples, 10 resource samples, four
goods, five rescue boundaries, five Mood samples, six condition interactions,
12 role-boundary effects, 30 Bond samples, and three complete route samples.
Its checked hash is `0114fdcb`. These rules derive from existing campaign
fields.

The combat-formula replay fixes Bash miss/hit, both variance extremes, ordinary
and perfect critical vectors, equipment Accuracy, enemy Evasion, and derived
party stats. Probability fixtures exhaust every roll from zero through 99 for
party and enemy condition resistance. The interaction replay fixes a reflected
first hit, shielded second hit, post-hit dispel, physical counter-before-dispel,
full-shield status prevention, miss preservation, and two-hit PSI splitting.

## Inventory and equipment policy

Each core member owns a personal inventory with four distinct stack slots.
Every stack count is bounded from zero through 99. A count increase may reuse
an existing stack even when all four slots are occupied, but a fifth distinct
good is rejected before money, story progress, or source ownership changes.
Leave, rejoin, and unconscious states never clear an absent member's goods.

Cash and goods authored as keys are group state. A key has exactly one shared
count visible from every member's menu; its personal counts must remain zero.
Conversely, a non-key good may exist only in a personal inventory. The
validator and save decoder reject either ownership class in the other storage
family.

The field menu keeps an explicit owner, Give recipient, selected good, verb,
sort, and filter. Up/Down walks the current deterministic view. Left/Right
changes the owner for Use, Drop, and Help, or the recipient for Give. Check
cycles Owned, Usable, Equipment, Key Goods, and All filters. Status cycles
Catalog, Name, Type, and descending Quantity sorts with stable item-ID
tie-breaking. These two organization preferences are presentation state:
current saves normalize them to Catalog/Owned on load while retaining owner,
recipient, selected good, and verb. Every authored good explicitly declares
field-use, battle-use, consumable, reusable, sellable, droppable, and
delivery-restricted policy bits. Consumable and reusable are mutually
exclusive, and either one requires an allowed use context. Use and Drop consult
those bits instead of inferring behavior from an item's name or structural
kind. The active battle member can use only their own policy-approved goods.
Give transfers one unit only after recipient capacity succeeds. Role performs
Party Share: one selected copy goes to every joined member who does not
already carry that good. It preflights source quantity and every destination
slot, then either commits all recipients or restores the entire prior state;
group keys report that they already belong to everyone. Help is non-mutating
and remains available through the All filter. Protected keys reject Give and
Drop without changing their count. Keyboard mappings and deterministic input
fixtures both enter these operations through the same mode-aware abstract
control path.

Weapon, body, head, and charm equipment is owned outside carried capacity.
Every equipment record declares a nonempty set of eligible members. The menu
disables an ineligible or capacity-blocked choice and previews the resulting
Power, Defense, Accuracy, Evasion, Resistance, and condition-immunity deltas.
Equipping removes one carried copy and returns the replaced piece to the same
member. The operation rolls back both counts and equipment if the returned
piece would need an unavailable stack. Character-arc gifts prefer their
authored actor when that member has room; other gifts, purchases, and encounter
drops choose a joined recipient with room. Mandatory one-shot rewards validate
capacity before applying their story transition.

Pocket Mustard is a separately carried modifier. Arming it does not consume a
unit. The next compatible recovery good reads the target member's authored
percentage from the modifier record, scales HP/PP recovery, and consumes one
food and one modifier atomically. A zero percentage is an explicit
incompatibility and preserves both stacks. The shipped preference row covers
preferred (150 percent), neutral (100 percent), reduced (75 percent), and
incompatible (zero) outcomes; consuming the last modifier clears its armed ID.

Pocket Dough owns a per-stack countdown initialized to six. Every accepted
field cell, completed battle, and paid rest advances it once. At zero, one unit
becomes Pocket Bread. If the source stack still occupies a slot and the result
would be a fifth distinct stack, the deadline remains zero and retries after a
later time boundary; no source is removed until the destination can be added.
After one unit transforms, a remaining source stack receives a fresh six-step
deadline. Help and the inventory row expose both the remaining deadline and
the capacity-blocked ready state.

A Busted Beeper owns bounded repair progress. On each paid rest with Beryl
joined, Beryl's repair intellect is
`min(20, max(1, 3 + floor((Intellect - base Intellect) / 3) + Bond))`.
An unconscious or absent Beryl contributes zero. Progress increases by that
amount up to the authored threshold. Before the threshold, success uses the
deterministic campaign RNG with chance
`min(75, 10 + 4 × intellect + 30 × progress / threshold)` percent; reaching
the threshold guarantees success. Replacement is staged as one source removal
plus one repaired-result addition, so full capacity leaves the source and
threshold progress intact for retry. A remaining broken stack restarts at zero
progress.

The Receipt Motel charges its authored price before restoring every joined
member's current and target HP, PP, and ordinary condition, then increments the
rest/event counters and advances transformations and repairs. The whole
operation is validated as one state transition; insufficient funds or invalid
state changes none of those values. The authored object reaches this same path
after its dialogue.

The stable catalog contains 80 goods: 48 equipment records and 32 consumable,
key, modifier, transforming, or gadget records. All four equipment kinds are
represented, every sellable item is regionally stocked, and the 32-cell icon
atlas is assigned by catalog index when an item omits an explicit icon. Stable
item indices are append-only. Sparse one-byte save IDs admit the expanded
catalog without changing the version-22 envelope, while the four-bit head
ordinal is checked against the highest authored head record.

The deterministic inventory replay performs 315 checked operations across 22
coverage families. It fills every member to the four-stack limit, tests
existing-stack and 99-count boundaries, successful and rejected transfers,
every verb, transactional equipment, protected keys, leave/rejoin/knockout
retention, legacy distribution, all modifier preference boundaries,
step/battle/rest transformations, progress/chance/capacity repair boundaries,
every explicit policy family, atomic lodging, four sort orders, five filter
classes, a twelve-recipient atomic share, and four complete loadouts.
Ninety-five abstract
controller inputs cover successful Use, Give, Drop, Help, Equip, modifier
arming and depletion, cancellation, a full recipient, and forbidden key
dropping. Six compare fixtures cover all four equipment slots, member
restrictions, immunity/Resistance effects, and full replacement rollback. Two
byte-exact v22 round trips plus twelve codec samples check canonical sparse and
lifecycle encoding and malformed-state rejection. The input replay separately
executes the full sort/filter/share/equip workflow in 31 physical keyboard
actions and 31 physical controller actions. The inventory replay hash is
`fd800115`.

## Economy and service policy

Cash on hand and bank balance are separate integers bounded by the same
`0..999999` range. A bank desk deposits or withdraws `$10`, `$50`, `$100`, or
the complete available side. Every transfer validates source funds and
destination capacity before changing either balance. A persistent routing
option sends battle income to the bank first; any portion that cannot fit
falls back to carried cash. No service transaction creates an overdraft or
silently discards a partial transfer.

Store stock is authored per service object as an ordered list of item,
purchase-price, and refund-price records. The compiler requires unique stock,
sellable goods, positive prices, and a refund no greater than purchase price.
Eleven stores provide 80 stock entries across the catalog's 78 sellable goods;
the compiler rejects any sellable good absent from regional stock. Shops,
lodging, and specialist desks total 25 service points and appear across all
twelve regions.
Buying selects a joined recipient and is rejected before payment if that
member cannot accept the stack. Selling succeeds only for configured,
policy-approved goods actually carried by the selected member. Buy-and-equip
stages the purchase, eligibility check, equip, and returned-equipment capacity
as one operation. Help displays the posted prices and the same equipment delta
used by the inventory screen.

Parcel storage holds at most eight distinct personal-good stacks, with each
count bounded at 99. Group keys and delivery-restricted goods are rejected.
Storing or retrieving one unit first validates both the source and destination
capacity. Transformation countdowns and repair progress pause while stored;
the conservative remaining countdown and furthest repair progress survive
stack merges in either direction. Removing the last stored unit clears its
storage lifecycle record. Joining, leaving, or becoming unconscious does not
alter storage.

Checkpoint phones provide three successful remote operations between paid
rests: deposit all carried cash that fits in the bank, deliver one eligible
stored good to a selected joined member for the authored fee, or request the
current objective contact. A failed deposit or delivery changes no cash,
goods, allowance, or event state. Every phone records its exact walkable cell
as the recovery checkpoint before opening the remote desk. Paid lodging resets
the allowance and records its location.

Ordinary clinic care restores current and target HP, restores PP, revives
joined members, and clears ordinary negative conditions while preserving
Inspired. Strange, Dizzy, Rerouted, and Chilled are explicitly refused there
and handled by a separate specialist, which clears the unusual condition and
guarantees at least one current and target HP. Either desk treats one selected
member or all joined members needing that care; the complete per-patient price
is checked before any treatment. A successful clinic transaction also records
its location as the checkpoint.

The objective service maps saved story progress into four authored hint bands:
stage zero, stages one through two, stage three, and stage four or later. It
does not mutate progress. The compiler requires every hint service to provide
three or four nonempty entries, and the deterministic replay restores a saved
stage before checking that its hint remains in the same band.

Defeat clears the active encounter and transient defenses, returns the whole
joined party and guest to the last valid checkpoint, restores each joined core
member to half maximum HP and PP with conditions cleared, and restores the
guest to half maximum HP. It removes `floor(carried cash / 2)` and increments
the defeat counter. Bank funds, storage, party membership, campaign and object
state, personal inventories, lifecycle state, and prior item consumption are
preserved. The transition uses the same checked regrouping operation as doors
and destination travel. A six-stage replay verifies this policy from story
stage zero through five.

The service replay covers all nine required groups in 818 operations. It
enumerates 80 goods, 48 equipment records, 11 stores, 25 service points, and
78 unique sellable goods, then buys and refunds all 80 authored stock entries.
It also checks three focused store scenarios, four bank scenarios, four
storage scenarios, four care scenarios, four hint stages, three successful
remote calls plus failure and refresh boundaries, six defeat stages, three
exact/corrupt save boundaries, and 256 buy/refund economy cycles with periodic
bank and storage transfers. Its checked hash is `e34f2114`.

## Campaign VM and milestone policy

The nested campaign catalog owns nine stable flags, four named variables,
eight milestones, eight matching programs, and eight Maple Loop overlay cells.
The runtime reserves eight signed variable slots and a 64-bit viewed-program
mask so those append-only catalogs can grow without changing the fixed
2048-byte save layout.
Milestones form a compiler-checked acyclic prerequisite graph. Every milestone
has exactly one matching program, and the finale operation is legal only after
all eight milestone bits are set. The objective service selects the first
reachable incomplete milestone and reports a concluded, still-explorable state
after the finale.

Each program contains at most 24 instructions and ends with exactly one final
`end`. The shipped fixture has 80 instructions and exercises all 24 opcodes:
dialogue, camera, wait, audio, effect, cinematic, party join/leave, flag
set/clear, variable set/add, stage, milestone, destination discovery, choice,
goods, condition, move, transition, battle, cash, campaign completion, and
end. The compiler checks every operand against its stable catalog, rejects
cycles and early completion, requires a program's milestone instruction to
match its owner, and forbids skippable programs from containing battles.
Runtime validation repeats the bounded program, graph, overlay, and state
invariants against generated C data.

Dialogue, waits, choices, cinematics, and battles are explicit blocking
boundaries. The active program and next instruction remain saved while those
substates run, so a load resumes the presentation or encounter without
reapplying prior mutations. Camera offsets and fade, pulse, or shake effects
are bounded presentation state; reduced motion canonicalizes them to neutral.
Campaign cinematics use the stable game-owned index and the packaged
illustrated plates during normal play, with the same deterministic fallback
used by the completion gallery.

A personal-item delivery prefers its authored member and then any other joined
member with capacity. If every joined personal inventory is full, the program
remains parked on the delivery instruction and opens a saveable inventory
boundary. Using or dropping a stack, closing the inventory, and confirming
retries the same delivery without duplicating earlier mutations. A group-owned
item already present at its stack cap counts as delivered, so a protected key
cannot deadlock the campaign.

Reaching an event's authored presentation marks its program as seen. Backspace
may then skip a program declared skippable. Skip runs the remaining semantic
mutations against a staged copy with the current/default choice and commits
only if the complete post-event state validates. Dialogue, waits, camera,
audio, effects, and cinematic presentation are omitted; goods, party,
conditions, flags, variables, stage, travel, milestones, and finale state
match normal completion. Programs containing a battle cannot be skipped.

World overlays are evaluated in authored order from the immutable base tile.
Maple Loop's four route cells therefore have three validated states: base
walls before Dusk Arrival, marked closed `X` cells after arrival, and walkable
`=` cells after Open Route. The same resolved tile feeds rendering, player and
follower collision, field-enemy pathing, scripted movement, safe transitions,
and save validation, preventing visual and physical state from diverging.

The deterministic campaign replay covers mask `00000fff`, every opcode bit
`00ffffff`, milestone mask `000000ff`, all three overlay-state bits, and all
seven boundary bits. It executes eight programs and 80 instructions, performs
nine byte-exact save/decode/re-encode checks, takes two prerequisite branches
in non-default order, separates and rejoins Dot without changing personal
state, compares one normal and skipped outcome, resumes one scripted battle,
rejects all seven premature chapter-gated doors, traverses all twelve stable
regions through 177 ordinary movement steps and authored interactions,
validates the finale gate, and reloads the concluded save. Its golden hash is
`a30fdd4f`.

## Optional arc and callback policy

The object catalog contains 20 optional arcs distributed across all twelve
regions. Every arc declares a focal core member, a unique one-shot object flag,
and five nonempty callback lines in the fixed order default, party, milestone,
condition, and choice. The compiler and runtime reject an incomplete callback
set, callback metadata on another object kind, fewer or extra arcs, or a region
without an arc. An arc that advances chapter state is also invalid.

First completion follows the ordinary object transaction: an item reward must
have personal capacity before any state changes, the one-shot flag is set, and
the focal member gains two Bond up to the visible cap of 10. The shipped arcs
change no chapter, milestone, campaign-variable, or completion state. The
critical traversal reaches every boss and region without completing one. Arc
flags use the existing object-flag field, so version 20 needs no new layout.

After completion, interacting again bypasses the first-visit dialogue and
reward. Exactly one authored line is selected with this priority:

1. A prior nondefault `finale_route` choice.
2. A condition on the joined focal member.
3. Any completed major milestone.
4. A changed core-party composition or active support guest.
5. The default callback.

The deterministic side-story replay completes all 20 arcs, covers region mask
`00000fff` and callback mask `0000001f`, routes all five contexts through 100
field-input repeat interactions, and performs one byte-exact v22
save/decode/re-encode check. Its coverage mask is `0000001f` and its golden hash
is `d954328e`.

## Save policy

Version 22 is a canonical 2048-byte little-endian payload. It stores the full
four-member membership and Front/Back formation, rolling and target HP, PP,
levels, XP, equipment, bonds, learned and selected abilities, temporary guest
state, grouped encounter state, campaign flags, object flags, RNG, player
presentation state, the three legacy access flags retained for global-profile
migration, transition state, an in-flight standard-attack pose, cinematic
selection, and the four-member role-practice mask. It also stores every field
actor's position, facing, behavior state,
wait/cooldown timers, active field-encounter source and participant mask, and
the exact composite cash/XP reward budget. The five ordered follower slots add
their current cells and facing. Movement state adds the active walk/mount mode,
known-destination mask, and selected known destination. In-progress battle
state additionally stores
deterministic action tokens and scores, the current cursor, opening advantage,
repeated run attempts, persistent Auto state, physical and ability shield
strength/lifetime, counter strength/charges, reflection charges, and the last
terminal battle outcome. Four fixed party-name records preserve the
player-selected names used by the selector, UI, and authored dialogue. Two
matching personal-answer records preserve Comfort Dish and Lucky Sound for
later optional callback substitution. Four signed 32-bit boundary fields
preserve the player's X/Y pixel offset from the current field-cell center and
the X/Y displacement of an active walk, so a step or corner slide in progress
reloads at the exact feet-box position.

The version-15-compatible prefix reuses the former 32-byte group-goods region
as 16 canonical sparse
`(item ID + 1, count)` pairs. Four later per-member regions each store exactly
four such pairs, preserving the four-distinct-stack rule while removing the
version-14 catalog-size ceiling. Pairs are sorted by item ID, followed only by
zero pairs, and must match the item's personal/group ownership class. One byte
packs the two-bit inventory owner, two-bit recipient, and two-bit verb. Two
more bytes store one four-bit head-kind ordinal per member; the unchanged base
member records continue to store weapon, body, and charm.

Version 16 appends one byte per member for an armed modifier ID, a 32-bit rest
counter, and 16 fixed lifecycle slots. A nonempty lifecycle slot is four bytes:
`(owner + 1, item + 1, remaining transform steps, repair progress)`. Records
are owner/item sorted and unique, must refer to an existing personal stack,
and must carry at least one nonzero counter. Empty records are all-zero and may
only trail nonempty records. Transform and repair values are checked against
the referenced item's authored family and bounds. The version-16 layout uses
1,091 bytes and requires its final 957 envelope bytes to be zero.

Version 17 appends 11 little-endian fields: bank balance; checkpoint area, X,
and Y; defeat count; remote-service use count; battle-income routing; and
service object, cursor, owner, and action. A saved service menu names a real
service object, has a kind-appropriate cursor and joined owner, and returns to
world mode; no transaction is pending or repeated when it loads. Eight final
four-byte storage slots contain `(item + 1, count, transform age, repair
progress)`. Nonempty records are ascending and unique, observe the authored
storage policy and lifecycle bounds, and precede all-zero records. The
version-17 state uses 1,167 bytes and requires its final 881 bytes to be zero.

Version 18 appends the 32-bit milestone mask, eight signed 32-bit campaign
variables, the 64-bit viewed-program mask, the 32-bit viewed-cinematic mask,
and nine signed fields for active program, instruction cursor, wait, choice,
camera X/Y/duration, and effect kind/duration. The active program is absent as
`-1`; otherwise its cursor and current dialogue, wait, choice, cinematic, or
battle mode must agree with the authored instruction boundary. The
version-18 state uses 1,251 bytes and requires its final 797 bytes to be zero.

Version 19 leaves that entire 1,251-byte prefix unchanged and appends sixteen
six-field actor records. Each record stores signed 32-bit X, Y, facing,
behavior mode, wait steps, and respawn steps. The extension is 384 bytes, so
the canonical version-19 state uses 1,635 bytes and requires its final 413
bytes to be zero. The fixed eight-actor prefix remains the only actor region
read by v10 through v18 decoders.

Version 20 leaves the entire 1,635-byte version-19 prefix unchanged and appends
four 13-byte party-name records in stable member order. Every record contains
one to twelve allowed ASCII characters, a terminating zero, and a zero-filled
tail. The 52-byte extension makes the canonical version-20 state use 1,687
bytes and requires its final 361 bytes to be zero. V1 through v19 initialize
the names to the four authored role defaults.

Version 21 leaves the entire 1,687-byte version-20 prefix unchanged and appends
two 13-byte personal-answer records in stable prompt order. They use the same
character, terminator, and zero-tail contract as party names. The 26-byte
extension makes the canonical version-21 state use 1,713 bytes and requires
its final 335 bytes to be zero. V1 through v20 initialize Comfort Dish to
`Potatoes` and Lucky Sound to `Rain`.

Version 22 leaves the entire 1,713-byte version-21 prefix unchanged and appends
four signed 32-bit fields: player X/Y offset from the current field-cell center
and active-walk X/Y displacement. The 16-byte extension makes the canonical
version-22 state use 1,729 bytes and requires its final 319 bytes to be zero.
V1 through v21 initialize all four fields to zero.

Member identity, growth curves, maximum-resource formulas, Accuracy, Evasion,
Defense, Speed, critical and Nerve-hold probabilities, Resistance, XP/reward
policy, ability requirements, condition immunities, attack hit count, variance,
and dispel are authored or derived values, not mutable campaign state. They
require no additional serialized metadata or legacy migration.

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
- v10: 1024-byte campaign state with visible field-enemy state
- v11: 1024-byte campaign state with joined-source masks and composite rewards
- v12: 1024-byte campaign state with an ordered follower train
- v13: 1024-byte campaign state with movement mode and destination discovery
- v14: 1024-byte campaign state with bounded personal and protected group goods
- v15: 1024-byte campaign state with sparse goods and head equipment
- v16: 2048-byte campaign state with item modifiers, lifecycle counters, and
  rest progression
- v17: 2048-byte campaign state with bank, storage, checkpoints, defeat count,
  remote allowance, income routing, and resumable service menus
- v18: 2048-byte campaign state with milestones, variables, viewed events,
  viewed cinematics, and resumable event presentation
- v19: 2048-byte campaign state with sixteen appended regional field actors
- v20: 2048-byte campaign state with four canonical party names
- v21: 2048-byte campaign state with two optional personal answers
- v22: 2048-byte campaign state with exact sub-tile player movement state

Migration never reads a legacy payload using current array sizes. V1 through v9
initialize field actors at their authored homes with no active encounter link.
V10 preserves its seven authored actor slots, initializes the appended eighth
actor at its authored home, converts its optional single source index into a
one-bit participant mask, and reconstructs the base group reward budget.
V1 through v18 initialize the sixteen v19 actors at their authored homes. V10
through v18 reject source indices or participant bits outside their historical
eight-actor prefix. If a restored player occupies a newly introduced home,
only that actor starts with a one-step deferred respawn.
V1 through v11 initialize the new follower slots in one safe group at the
restored player cell; v12 alone restores an in-progress train.
V1 through v12 initialize movement to walking, infer known destinations from
the restored story stage plus current area, and select that area.
V1 has no serialized goods and retains the initial personal loadout. V2 restores
its serialized sandwich count to Pip. V3 through v13 convert every legacy
shared key count to group goods and distribute each non-key stack losslessly in
stable member order, using no more than four distinct stacks per member. V14
preserves its exact eight-item group and per-member counts plus menu state. V1
through v14 initialize every head slot empty; v15 is the first layout to store
head equipment. V1 through v13 select a joined menu owner, the next joined
recipient, and Use. V1 through v15 initialize all armed modifiers, transform
deadlines, repair progress, and the rest counter to empty defaults. V1 through
v16 initialize the bank and storage empty, remote use and defeat counts at
zero, battle-income routing off, service mode inactive, and the restored player
cell as the recovery checkpoint.
V1 through v17 also clear the formerly unused campaign-flag field and
initialize variables, viewed programs/cinematics, and event presentation to
their canonical empty state. An incomplete legacy campaign receives no
milestones; an already-completed legacy campaign receives the full milestone
mask so it remains concluded.
If a legacy player already occupies a newly authored home, only that actor
starts with a one-step deferred respawn and remains deferred until its home is
clear. If the legacy story has passed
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
Every v1-v8 save begins with all four role tutorials unseen; v9 through v22
preserve their role-practice mask. V1 through v19 initialize missing party-name
records to the authored defaults. V1 through v20 initialize missing personal
answers to the authored defaults. V1 through v21 initialize the boundary
offsets and active-walk displacement to zero. Each v1-v21 legacy layout has a
checked
golden fixture in `tests/fixtures/`.

Loads reject unknown versions, invalid enums or ranges, impossible formation
selections, unsafe cash, personal/group ownership, stack counts, inventory
owner/recipient/verb state, inconsistent dialogue/battle/
cinematic states, nonzero padding, and malformed guest state. A failed load
does not replace the caller's live game state. It also rejects an ineligible
active mount, an empty or out-of-range discovery mask, an unknown selected
destination, and a travel menu whose token, threat, or return state is invalid.
Version 15 additionally rejects sparse gaps, duplicate or descending item IDs,
mismatched empty pairs, reserved packed-menu bits, invalid head ordinals, and
equipment that violates its slot or member eligibility. Version 16 additionally
rejects non-modifier selections, partial/gapped/duplicate lifecycle records,
counters attached to the wrong family, out-of-range deadlines or progress, and
nonzero expanded-envelope padding. Version 17 additionally rejects an invalid
checkpoint, excess remote use, impossible service menu state, over-cap bank or
storage counts, stored group or delivery-restricted goods, malformed storage
lifecycle values, duplicate or descending storage IDs, storage gaps, and
nonzero final padding.
Version 18 additionally rejects unknown milestone or viewed bits, out-of-range
variables, an impossible active program/cursor, inconsistent blocking modes,
invalid choice/camera/effect state, and a finale that lacks all required
milestones.
Version 19 additionally rejects invalid appended actor positions, facing,
behavior, timers, encounter links, participant bits, or nonzero tail padding.
Version 20 additionally rejects empty or unterminated party names, disallowed
characters, nonzero bytes after a terminator, and nonzero final padding.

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
