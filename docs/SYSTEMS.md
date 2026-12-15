# Pleb-Bound systems reference

Pleb-Bound is an original offbeat suburban party RPG with a compact,
start-to-finish campaign. Pip, Mo, Dot, and inventor Beryl investigate
democratic mailboxes, an impossible corner mart, a nearly vacant civic mall,
the Moon Basement, and eight connected later regions ending at the Dead Letter
Sea. The campaign supports both forceful and peaceful encounter resolutions
and is implemented on the shared Kilix top-down stack.

## Authored campaign

`content/campaign.json` is the single source of truth for 39 maps organized
under twelve stable regions, including 30 linked public interiors, collision
layers, encounter tables, visible field-enemy actors and behavior metadata,
walkable environmental hazards, safe destinations, movement modes, items, PSI
abilities, persistent-condition lifecycles, member identities and growth
curves, XP policy, six enemy-behavior profiles, 60 enemy records, 100 encounter
groups, 24 battle-visual profiles,
300 dialogue/NPC/object interactions, doors, phone/checkpoints, stores,
banking, storage, clinics,
hints, companion scenes, surreal props, bosses, and the ending.
Nine explicit object roles cover talk, authored check text, item-gated use,
conditional state, state-derived movement, one-shot containers, doors,
switches, and campaign sequences. Role fixtures live entirely in campaign
data; the generic runtime derives moved positions from the existing bounded
object flags, so they persist without another save field.
Its campaign section also authors nine stable flags, four named variables,
eight prerequisite-linked milestones, eight bounded event programs, and eight
world-overlay records. The programs currently execute 80 instructions across
the complete 24-opcode VM: dialogue, camera, wait, audio, effect, cinematic,
party, flag, variable, stage, milestone, travel discovery, choice, goods,
conditions, movement, transition, battle, cash, and finale operations.
`tools/compile_content.py` strictly validates cross-references, dimensions, and
safe actor placement, plus the milestone graph, event operands, finale gate,
skip policy, and mutually exclusive overlays, then deterministically generates
a C header under `build/`. Generated content is never checked in.
Area dimensions are explicit and independently bounded from 20×12 through
40×24 cells. Expanded Maple Loop uses the full 40×24 bound, giving its
768×672 world camera a 16×14-tile view matching the proportions of a
256×224 SNES frame; older campaign-save positions are migrated into the expanded layout.

The title screen opens first; its Campaigns entry leads to a controller-driven three-slot selector. Each slot is
isolated, can be continued, renamed, or deleted, and carries player-selected
names for all four principal party roles plus optional Comfort Dish and Lucky
Sound answers. All six prompts use the same keyboard/controller on-screen
keyboard, retain safe authored defaults, and can be edited later. Names appear
in party UI, slot summaries, and authored dialogue; both personal answers each
return in two later story callbacks without changing combat balance. Existing
single-file campaigns are offered in Slot 1 without modifying the earlier
file.

The game-local compiler owns game rules and campaign data. `kilix-content`
retains its narrower security boundary: it validates immutable installation and
launch metadata in `packaging/kilix-content.json`; it is not a game-content
schema or scripting runtime.

## Presentation and movement

The game uses an 8:7 frame: a 512×448 UI and a 768×672 world view, fitted
inside the actual terminal window. Resizing preserves the visible map area.
Characters stay opaque; dialogue wraps to the available pixels. The bus and
car are original transparent PNG assets, parked beside the curb at vehicle scale.

Walking uses held keyboard/controller directions and a six-tick stride on
an explicitly configured 30 Hz simulation clock. OS repeat cannot restart a step. Short taps are retained,
the most recently pressed direction wins, and menus, focus loss and controller
disconnection release held movement. Party members and enemies have separate
Kilix motion tracks; the camera and actors sample the same render alpha. The
runtime aims for 60 presentations per second, subject to rendering and terminal
throughput. Painted maps are drawn once: collision cells are not foreground art.

Every step moves exactly one cell. When the next cell is blocked but one side
and the cell diagonally ahead on that side are open, the step slides one cell
sideways around the corner instead of stopping dead. Painted vehicles (the
Maple Loop bus and parked car) carry a ground-footprint box in
`game_collision.c`; cells whose feet box touches it are solid, and the bus roof
above its footprint is depth only, so the party passes behind it. Doors open
from Enter, or by walking into the doorway: stepping onto a door toward its
wall, or pushing into the wall while standing on it, enters with the same
chapter and condition gates.

`make test-movement-quality test-presentation` checks continuous motion,
followers, turns, input releases, view fitting, text bounds and the bus silhouette.
The movement-quality test also requires the vehicles to block exactly their
eleven footprint cells, walks into and enters every door in the campaign with
both methods, checks grid alignment over random walks in every area, and
exercises the corner slide.
The SDK supplies allocation-free motion and destination-sampled nearest-neighbor
sprites, including opaque rendering at fractional window scales.

## RPG systems

- Pip, Mo, Dot, and Beryl retain rolling HP, PP, level, experience, equipment,
  bonds, learned PSI, and authored conditions including Blue, Strange,
  Homesick, Dizzy, Inspired, Nauseous, one-turn Stunned, Drowsy sleep,
  hostile-control Rerouted, and field/battle Chilled. Beryl joins through
  the authored introduction; join, leave, rejoin, and temporary support-guest
  state survive battle and save/load without resetting absent members.
- Each core member has a distinct authored 20-level curve for Offense, Defense,
  Speed, Nerve, Vitality, Intellect, Luck, and Resistance. Those stats directly
  drive Bash and role power, incoming defense, initiative, critical chance and
  a visible lethal-damage hold chance, maximum HP, maximum PP and technical
  effects, accuracy/evasion, and condition resistance. The formation screen
  doubles as party status: it exposes displayed/target/maximum HP, PP,
  condition, XP remaining, all eight base stats, the eight battle totals,
  all four equipped goods, role/command, field trait, row, and level-cap
  state.
- XP thresholds and reward sharing are authored with the same campaign data.
  Joined conscious members receive the full displayed base reward,
  unconscious members receive 50 percent, and members at least two levels
  behind the current leader receive a 150-percent catch-up multiplier. These
  policies compose deterministically, absent members receive no XP, and
  level-20 members retain the canonical `XP MAX` state.
- Eighty goods cover healing, PP, condition cures, plot keys, food modifiers,
  timed food, repairable gadgets, and 48 pieces of weapon/body/head/charm
  equipment. The ordered catalog retains stable IDs while its 32-cell icon
  atlas is reused deterministically.
  Every good explicitly declares field use, battle use, consumption, reuse,
  selling, dropping, and delivery restriction policy. Each member owns at most
  four distinct carried
  stacks of up to 99; cash and the two protected plot keys remain group-owned.
  The inventory menu exposes Use, Give, Drop, and Help through one shared
  control path, five filters, four stable sort orders, capacity-checked
  transfers, protected-key feedback, and transactional equipment changes.
  Check cycles the filter, Status cycles the sort, and Role atomically shares
  one selected stack across every joined member who still needs it; any full
  recipient rolls the entire share back. Equipment eligibility is authored
  per member, and the selected gear shows compact Power, Defense, Accuracy,
  Evasion, Resistance, and immunity deltas before commitment. Equipped gear
  sits outside carried capacity.
- Pocket Mustard can be armed separately and combines with compatible food at
  each member's authored preference multiplier. Pocket Dough counts accepted
  field steps, battle completions, and rests before becoming Pocket Bread;
  its exact deadline survives save/load and waits safely if the result needs
  an unavailable stack. Beryl advances bounded repair progress on a Busted
  Beeper during paid rests. The Receipt Motel restores joined HP, rolling HP,
  PP, and conditions while advancing item and event state in one transaction.
- Eleven regional stores expose 80 authored stock entries, covering all 78
  sellable goods, with purchase prices and posted refunds. Together with rest
  and specialist desks, 25 authored service points cover all twelve regions.
  Purchases, sales, and buy-and-equip operations are
  transactional across cash, personal capacity, equipment eligibility, and
  replacement space. The service screen keeps equipment comparisons visible
  before commitment.
- Cash on hand and the neighborhood bank are separate capped balances. The
  bank transfers fixed amounts or all available funds and can route future
  battle income into the account. An eight-stack parcel locker preserves
  transformation and repair progress while goods are stored; protected or
  delivery-restricted goods never enter it. Checkpoint phones can remotely
  deposit cash, deliver an eligible stored good for the posted fee, or call for
  objective help. Three successful remote calls are available between paid
  rests, while failed calls consume neither money nor allowance.
- Ordinary clinic care revives joined members, restores HP/PP, and clears
  ordinary conditions. A separate specialist clears Strange, Dizzy, Rerouted,
  and Chilled states.
  Both support one-patient and whole-party transactions with prices checked
  before any state changes. Four authored objective hints follow campaign
  progress without exposing later stages.
- Phones, clinic visits, and lodging update the safe recovery checkpoint. A
  defeated party returns there at half HP and PP with ordinary conditions
  cleared and half its carried cash lost; bank funds, stored goods, campaign
  progress, party membership, and already-consumed goods remain unchanged.
- Thirty-two PSI abilities—eight per core member—unlock by level, companion
  bond, and story stage. Every record declares its owner, PP cost,
  consume-on-cast or consume-on-effect policy, battle/field context, one of
  eight checked target modes, category, family, and tier. The eight categories
  are offense, recovery, status, defense, assist, field, teleport, and special.
  The four-tier Curb Pulse family grows in effect, target breadth, reliability,
  and cost entirely through campaign data. The catalog also provides
  rolling-HP stabilization, revival, PP recovery, one- and whole-party
  condition care, physical/ability shielding, counters, reflection, checkpoint
  recall, and visited-route travel.
- Encounters contain up to three independently targetable opponents. Three
  timing patterns, interleaved seeded initiative, defense, equipment,
  sleep/confusion, condition combinations, named MORTAL rolling-HP rescue
  windows, surrender thresholds, and boss escape rules are active. Normal,
  party-opening, and enemy-ambush readiness states visibly control the first
  round. Initiative combines explicit priority, speed, and bounded variance;
  failed run attempts consume a turn and improve the next attempt. Bash and
  offensive PSI use checked Accuracy/Evasion, variance, critical, Resistance,
  and multi-hit formulas. Enemies may declare PSI-effect immunities in campaign
  data; immune effects are reported without consuming an invalid Auto choice.
  Each enemy also declares a physical or ability attack class, one to three
  hits, damage variance, condition reliability/Resistance, and a defense-dispel
  class. Six weighted behavior profiles select random, lowest-HP, highest-PP,
  Front, or Back targets and choose between Strike, self-Mend, and group-Mood
  Rally. Every enemy can switch profiles at an authored low-HP threshold.
  Groups can call one bounded reinforcement, while an enemy's one-time defeat
  effect can soften, heal, or harden its remaining allies. A three-line battle
  log explains misses, formula inputs, rolling
  damage, applied/resisted/immune status, shielding, counters, reflection, and
  dispel. Hostile turns visibly use each enemy's authored attack pose and
  trace the hit to the targeted party or guest card, which holds its authored
  hurt frame while rolling HP changes.
- Twenty-four authored field actors replace ordinary step-count encounters.
  Their append-only records each offer a bounded stage-selected group pool;
  92 pool slots expose all 89 ordinary encounter groups in the twelve-region
  catalog from the seven field-active regions without enlarging the
  saved field-actor array. They
  idle, patrol, visibly notice, chase, flee from an outmatched party, return
  home, despawn for battle, and safely respawn. Seeded pathing keeps actors off
  objects, area starts, door destinations, followers, and environmental
  hazards. Entering an enemy from behind grants a party opening; an enemy
  reaching the party from behind causes an ambush; front and side contact
  remain even. Each result has distinct text, animation, and sound. Compatible
  actors within five unobstructed cells show a `+` link and can contribute
  their visible representative up to the three-enemy battle cap. A fully ready
  party at least three levels beyond every participant's flee threshold
  instantly resolves safe ordinary groups for the same bounded rewards;
  ambushes and boss, dangerous, status-critical, or condition-compromised
  encounters always enter battle. A deterministic 256-seed field simulation
  adds 131,072 movement actions, blocked-home respawn loops, no-trap probes,
  mixed hard transitions, and exact save checks around this behavior.
- Joined members and the active support guest occupy a readable party train.
  Every successful step advances the ordered trail through cells the leader
  safely traversed. Followers are nonblocking, field actors avoid their cells,
  party join/leave operations compact the order, and every hard landing uses
  one checked operation that regroups everyone on the destination. The exact
  train survives save/load instead of being reconstructed mid-route.
- Three color-independent floor symbols expose authored environmental hazards.
  Freezer Runoff drains HP across the traveling party, applies Chilled to core
  members, and cannot reduce anyone below one HP; an equipped Raincoat protects
  its wearer. Chilled drains two rolling HP every fourth field step and each
  battle round. The Coupon
  Carousel applies DIZZY, rotates requested movement clockwise, and disables
  unsafe instant victories; carrying the Moon Laundry Token prevents it. A
  nearby Courtesy Reset Mat clears negative conditions on contact, so disrupted
  control never removes the route to recovery. Hazard consequences use the
  existing HP, condition, inventory, equipment, and position state.
- Three authored movement records cover walking, a temporary fast mode, and
  late-game travel. The borrowed Parcel Scooter requires its story milestone,
  key pass, a steady Pip, and an authored outdoor route; one input resolves two ordinary
  collision-checked cells and safely dismounts on architecture, hazards,
  encounters, or other interruptions. The Moon-Token Fold lists only safe
  destinations the party has actually visited, pages four readable landings
  at a time without naming undiscovered places, explains story, pass, area,
  and enemy interruptions, rechecks alert threats before departure, and lands
  every core member and guest together. Mode, discovery, and menu selection
  round-trip in saves.
- A dedicated status/formation screen places each joined member in the Front
  or Back row. Front members keep full Bash damage but draw three shares of
  enemy attention; Back members draw one share, deal 75 percent Bash damage,
  and take 75 percent incoming damage. At least one joined member must hold the
  Front.
  Battle Auto persists across party turns, visibly announces itself, preserves
  a PP reserve, recognizes emergency healing, surrender opportunities, and
  useful attack-class defenses, and stops without consuming a turn when X or a
  manual selection is pressed.
- HP and Mood are separate victory routes with the same base cash/XP policy.
  A peaceful resolution raises every joined member's Bond by one below the
  visible cap of 10; authored companion scenes raise the named member by two.
  Bosses use authored Mood/sleep immunities rather than a blanket social lock:
  the Moon principal rejects Mood PSI but can still be reached through Talk or
  a member's non-PSI role technique.
- Center, Bounce, and Double timing patterns are optional bonuses. Timing
  assist widens both scoring bands, and a persisted `-12` through `+12`
  fixed-update calibration shifts grading and the visible marker together.
  Missing a window still performs a positive-damage ordinary Bash and advances
  the turn. The newest three battle lines explain damage, resistance,
  immunity, defenses, rolling danger, status, Mood thresholds, surrender, and
  rewards; a ten-question runtime audit locks those causes at mask `000003ff`.
- Twenty optional character and neighborhood stories span all twelve regions.
  First completion sets one bounded object flag, raises the focal member's Bond,
  and does not advance chapter, milestone, or campaign-variable state. A revisit
  selects one of five authored callbacks for the default state, changed party
  or active guest, completed milestones, the focal member's condition, or a
  prior nondefault route choice. Compiler and runtime validation require the
  complete callback set and at least one optional story in every region.
- Every core member has an original three-technique role family. Pip develops
  Curveball into group and nonlethal Mood pressure; Mo develops Cover into
  party shielding and revival; Dot develops Forecast into group sleep and
  party inspiration; Beryl develops Diagnose into technical group damage and
  a reusable ability shield powered by her repaired Courtesy Beeper. Tiers
  unlock through level, Bond, and chapter progress. A no-cost battle menu makes
  target, lock, and item requirements explicit before committing a turn.
  Contextual prompts teach each family until its first successful manual use;
  Auto cannot clear a tutorial or select an unavailable gadget, and the
  formation screen shows each command as New or Practiced. Temporary guests
  assist automatically and remain outside core XP, equipment, and command
  ownership.
- The checked balance matrix keeps consumable, PP, and zero-PP choices
  distinct. At level one, the Hero Sandwich, Mo's Rolling Patch, Pocket Bread,
  and Cover occupy descending recovery bands; emergency healing may cross
  Auto's four-PP reserve, while ordinary offense and support preserve it.
  Three start-to-ending styles—direct, social, and de-escalating—reach Bond
  bands `0/0/0/0`, `3/5/5/3`, and `5/7/7/5` through authored scenes and boss
  outcomes, without repeated encounter farming. The last band reaches every
  tier-three role Bond gate.
- Four additional fixed-seed campaign profiles exercise ordinary, low-level,
  completionist, and condition-heavy routes from a new campaign through the
  ending and an exact final-save reload. Their local aggregate report covers
  encounter approach, rolling-HP rescues, PP and goods use, surrender and
  forceful outcomes, inventory pressure, defeat recovery, conditions, optional
  content, and level progression. The report schema admits only fixed profile
  IDs, hashes, and integer counters: it contains no player identifiers,
  timestamps, free text, or network collection.
- A bounded, save-resumable campaign VM drives dialogue, choices, movement,
  camera offsets, waits, audio/effects, packaged cinematics, party
  separation/reunion, goods, conditions, battles, travel, world overlays,
  milestone prerequisites, and the finale. Viewed non-battle events may be
  skipped transactionally to the same semantic result; authored battle events
  remain playable. A personal-item delivery tries every joined recipient and
  pauses at a saveable inventory boundary if the whole party is full.

## Presentation and accessibility

The renderer loads the bundled graphics pack at runtime and uses its area
tiles, animated party and enemy sprites, item/PSI/status icons, portraits,
scrapbook UI pieces, battle backdrops, and thirteen illustrated story plates
throughout world, dialogue, inventory, encounter, live VM cinematic, ending,
and postgame reminiscence states. Original code-native pixel shapes and a
neutral cinematic panel remain deterministic per-asset fallbacks if an
installed image is missing or invalid. The system menu's Accessibility page
provides text and battle speed, rolling-HP rate or command-phase pause, timing
assist, signed early/late timing calibration, three UI scales, detailed or
symbol-only encounter cues, reduced motion, three flash/shake levels, high
contrast, and separate master, music, and effects levels. F2 toggles reduced
motion, F3 toggles high contrast, and F4 widens timing windows without opening
the page. Changes apply immediately and are shared by all campaign slots
through a separate atomic settings store.

Maple Loop additionally uses an original continuous 1,920×1,152 packaged
world plate, cropped by the 768×672 camera and aligned to its 40×24
authored collision map. Ordinary battles occupy the complete canvas with the
environment and animated motif behind large enemy illustrations, then place
concise messages, targeting cues, commands, timing feedback, and four rolling
party panels along the lower edge. Enemy HP, Mood, formulas, and causal logs
are visible only in the explicit debug presentation.

`content/locales/en-US.json` is the checked localization contract. It assigns
stable IDs and bounded layout metadata to 3,560 strings—482 authored content
labels and descriptions, 689 dialogue lines, 26 accessibility strings, and
2,363 runtime strings—plus three typed format records for text,
integer variables, and one/other plurals. The build validates the catalog
against the campaign, cinematic index, and runtime text, then generates the C
table under `build/`; missing, stale, reordered, unsupported-glyph, malformed
format, and pseudolocale-overflow mutations are rejected.

Set `PLEB_BOUND_LOCALE=qps-ploc` to run the ASCII pseudolocale. It expands
vowels and marks every localized string while remaining inside the embedded
font's printable-ASCII range. Dialogue, inventory details, role and PSI
descriptions, status traits, cinematics, service counters, save summaries, and
system tables use localization-aware wrapping. A release-blocking replay
checks every catalog entry and renders all game modes, frontend states, and
system overlays at three framebuffer sizes and all three UI scales: 171
frames, 2,838 audited text draws, and zero canvas clips at hash `284285cb`.

Every encounter group selects one of 24 stable battle-visual profiles: the
four packaged environment backdrops crossed with Rings, Rails, Forms, Weather,
Signal, and Tide motif layers. The motif renderer uses color-independent
geometry, freezes its motion under reduced motion, and remains visible in high
contrast. The render suite captures every profile rather than sampling one
profile per backdrop.

World areas use those same four authored environment profiles for contextual
ambience plus distinct lighting, animated signs/glows, weather particles, and
a slowly cropped packaged-backdrop layer. Reduced motion freezes every
parallax and weather phase. A dedicated replay captures neighborhood,
mercantile, civic, and uncanny frames, proves moving and frozen variants, and
cross-checks all five ambience traces at hash `0030a77d`.

A blocking 184-frame hot-render matrix covers the minimum, reference, and
maximum terminal framebuffers; all three UI scales; all 39 authored areas; all
24 battle profiles in standard, reduced-motion, high-contrast, and combined
modes; gameplay and frontend windows; all thirteen cinematics; eight
motion/transition/effect paths; and packaged-asset plus code-native fallback
rendering. CPU timing surrounds rendering only, excluding asset startup and
golden hashing. The matrix enforces a 25 ms average and 33.333 ms p95 against
a 30 Hz minimum performance budget, permits no frame above 66.666 ms, and repeats under
allocator interception with zero allocation operations. Its deterministic
matrix hash is `ff80f753`.

The bundled audio system loads 47 semantic cues: 34 one-shot roles selected
from the 65-WAV `core/suburban` bank, four original looping themes, four
nonlooping stings, and five synthesized environment ambience loops. World,
battle, boss, Strange-condition, system-UI, recovery, milestone, and finale
states select the music layer automatically. Environment changes fade between
neighborhood, mercantile, civic, and uncanny ambience; important effects duck
music and ambience before a timed release. Master, music, SFX, UI, and
ambience remain separate mixer buses, with the player-facing Effects setting
controlling the final three together.

The core bank is synthesized by `tools/render_sfx.py` from code alone (no
recordings or samples): mallet, glockenspiel, FM-bell and plucked-string
models, swept-sine thumps, and band-passed noise whooshes and clicks, in F
major so overlapping cues stay consonant. Each cue belongs to a loudness
class (tick, UI, SFX, impact, event) and is normalized to that class's gated,
weighted level under a -3 dBFS soft-knee ceiling. `make audio-check`
re-renders the bank and requires byte-identical files. Runtime manifests record
pattern-only music synthesis, ambience recipes, exact WAV hashes, durations,
and measured loop seams. The four music loops receive a deterministic
equal-power head/tail overlap. Release packages include the complete 65-WAV
core bank plus all thirteen runtime music and ambience files.

The game also ships an original pixel-art pack under `assets/graphics/` with
party animation, all eight enemy families, four area tile rows, items/PSI/
status icons, portraits, scrapbook UI components, four battle backdrops, and
thirteen 16:9 cinematic plates. Cleaned sheets have exact manifest-defined
grids; backdrops are additionally available as 320x180 PNG and P6 PPM files,
and cinematics as 480x270 pairs downsampled once from their 1672x941 masters
to the runtime canvas. `kilix-assets` resolves source-tree and installed
roots, validates
the manifest, owns the bounded PNG cache, and provides atlas cells and bitmaps
to the renderer. Runtime rendering consumes those PNG assets with straight-
alpha, nearest-neighbor sampling, while `kilix-ui` supplies the common frame,
portrait, and meter primitives. Game-owned dialogue and inventory layouts
wrap the complete selected text before drawing. Pip's world sprite is rendered
at a square aspect ratio
and aligned to his lowest opaque foot pixel. His downward cycle preserves the
idle upper body byte-for-byte and alternately lifts the straight frontal legs,
so he no longer leans sideways or shifts his torso while walking.

## Title layer, difficulty, records and feedback

`src/frontend.c` owns the screens above the campaign slots: Title (Continue,
Campaigns, Settings, How to Play, Records, Quit), Settings, four How to Play
pages, Records, and an attract demo. After 20 seconds idle on the title the
demo runs its own `game_state` for up to 70 seconds, walking Maple Loop with
a scripted walker and fighting with scripted commands; any key, click or
button returns to the title. Leaving play saves the active slot and lands on
the title with Continue selected.

Difficulty is a runtime value (`game_state.difficulty`) applied every fixed
update from the profile, never saved in campaign slots. Standard is the
identity; Relaxed scales enemy HP by 0.8 and incoming damage by 0.75; Hard
scales enemy HP by 1.25 and incoming damage by 1.3. The profile store
`profile-records.save` (96-byte `PBPR` version 1 payload, beside the settings
files) also holds lifetime records: battles won, peaceful endings, bosses,
party defeats, completions, fastest completion, total and per-slot play
seconds, highest level and most steps. Records are observed from the live
campaign each update and written every ten seconds and on exit.

Pointer input uses SGR pixel mouse reports with motion tracking. On the title
layer, menu rows follow the pointer and a left click chooses; elsewhere a left
click is Confirm, a right click is Cancel and the wheel is Up/Down, routed
through the same action layer as keys.

`src/game_fx.c` derives presentation-only feedback from state changes each
update: damage, heal and miss numbers for enemies and party, hit sparks, an
enemy jolt, battle shake on heavy hits, victory confetti, a level-up banner
and footstep dust. It never touches rules or the random stream and is not
saved; Reduced motion keeps the numbers and drops the motion.

`--frontend-replay-test DIR` checks menu navigation, the settings values,
difficulty ordering, records persistence, mouse row hit-testing and a full
attract run against a golden hash. `--render-tour DIR` writes every area,
battle visual, the title screens and effect samples as PPM images.

## Controls

Keyboard and controller input share one context-aware action layer. The runtime
detects controllers without restarting, returns to keyboard prompts after a
disconnect, and changes every on-screen prompt to the most recently used
device. Esc opens the system menu in the field, in battle, during dialogue
and in story scenes. F1 and controller Start also open it from menus. Its Controls page can remap two keyboard
bindings and one controller binding for each gameplay action; a conflicting
binding is swapped safely and saved immediately. Only directional input
repeats: controller movement begins repeating after 12 fixed updates and then
every four updates, while commands remain one press per action.

- World: WASD/arrows move, Enter/Space converses with or activates an object in
  reach, C checks without activating it, `1` makes Pip complete a visible Bent
  Bat practice swing anywhere, I opens goods/equipment, F opens party
  status/formation, P opens field powers, M mounts or parks the available
  Parcel Scooter, T opens or closes the late-game destination fold, and B
  starts an available area encounter. Talk and Check both explain when nothing
  is in reach; goods, equipment, powers, and status remain available at either
  range.
- Battle: Left/Right selects an opponent; Up/Down or P selects learned PSI; I
  selects the next policy-approved carried battle good; 1 Bashes, 2 uses PSI,
  3 uses the selected good, 4 Talks, R opens the active member's role family,
  G Guards, X starts or stops persistent Auto, and Backspace attempts to run. Any
  manual command or target/PSI/item selection also interrupts Auto. For
  one-ally PSI, Left/Right selects a conscious party target instead.
- Menus: inventory Up/Down selects a good; Left/Right selects its owner or the
  Give recipient. Keys 1–4 select Use, Give, Drop, or Help, and Enter performs
  the selected verb. Status/formation uses Up/Down to select a member and
  Left/Right to assign Front or Back. Enter swaps the selected row. Its HP
  notation is displayed value `>` rolling target `/` maximum; `BASE` shows
  authored stats and `TOTAL` shows battle-ready values. In the field-power
  menu, Up/Down selects a learned field ability, Left/Right selects its legal
  ally or visited landing, P changes the conscious caster, and Enter uses it.
  Invalid, interrupted, and no-effect attempts explain the cause and spend no
  PP. In the role-family menu, Up/Down selects a tier, Left/Right selects a
  legal target where required, Enter commits it, and R or Escape cancels
  without spending a turn. In the destination fold, arrows select a visited
  landing and Enter travels; T or Escape closes it. At a service desk, arrows
  select a good, amount, or party member; keys 1–4 select the four labeled
  context actions and Enter confirms. Escape otherwise backs out, and Enter
  advances dialogue.
- Postgame: Enter opens and advances the illustrated Reminisces gallery;
  Escape returns to the completed-campaign screen.
- Campaign selector: Up/Down chooses one of three slots, Left/Right chooses its
  available action, and Enter confirms. New and renamed campaigns use the
  on-screen letter grid with arrows and Enter; ERASE removes a letter and DONE
  advances to the next role. Delete requires a separate Enter confirmation,
  while Escape cancels naming or deletion without changing the slot.
- Controller: the pad or left stick moves, A confirms or Bashes, B cancels or
  runs, X/Y/LB/RB take the labeled context actions, L3 changes movement mode,
  R3 opens travel or Talks in battle, Back toggles Auto, Guide starts an
  available encounter, and Start opens the system menu. Every gameplay action,
  including the extra button used for practice/Use, is shown and replaceable
  on the Controls page.
- System: F1 or Start opens Resume, save, load, Controls, Accessibility,
  restore-control-defaults, and quit actions. The Accessibility page exposes
  all thirteen settings plus its own restore-defaults action; arrows select and
  change values immediately. F2–F5 and F9 remain direct keyboard shortcuts.
  Esc goes back in a menu or resumes from the system menu. Backspace
  saves and returns to the title from the world, where Continue resumes.
  It can also dismiss dialogue or skip an eligible story scene. Ctrl+C has
  no effect. Q saves the active slot and quits. Authored phones also save
  the active slot.

## Build, test, and package

The default test gate requires Python 3 with Pillow in addition to the native
C compiler, Make, zlib development headers, and ripgrep. Pillow regenerates
all thirteen runtime cinematic plates from their source masters and verifies
their manifest and scene-index hashes without modifying the checked files.

```sh
git submodule update --init --recursive
make
make test
make test-campaign-profiles
make test-playthrough
make release-gate
make test-release-readiness
./pleb-bound
```

The ordinary launch is the player presentation. `./pleb-bound
--debug-overlay` (also accepted as `--debug-battle-overlay`) deliberately
restores field-enemy join/facing guides and raw battle targeting, formula,
order, escape, and causal-log diagnostics for development captures.

`make test` covers genre mechanics, the complete authored campaign path, a
12,000-tick deterministic simulation, a dedicated rolling-HP replay covering
all six fixed-update phases, phase precedence, the role-command submenu,
two-update cadence, heal-before-zero rescue, failure, multi-hit, healing cap,
and battle-end stabilization at golden hash `249742ad`, a checked four-member
battle replay,
99 mandatory render-state goldens, including every authored area
and a VM-triggered
illustrated scene, controller prompts, the system menu, and the remapping grid,
plus code-native fallback coverage, a 184-frame presentation-performance
matrix over every battle visual and cinematic at golden hash `ff80f753`, and a
zero-allocation replay of the same hot frames, version-22 save storage,
a dedicated 37-input field-action replay covering Converse, Check, field
ability, goods, equipment, and status both in and out of object range, with a
ten-part status-information audit,
a dedicated object-role replay discovering all nine fixtures from compiled
metadata, exercising two safe rejection paths, switch-to-condition flow,
item retention policy, nonduplicating container rewards, a moved-object save
round trip, a door landing, and a campaign-sequence launch at golden hash
`b0ae94da`,
a dedicated input replay covering all 30 semantic actions on keyboard and
controller, twelve frontend/gameplay/overlay contexts, delayed directional
repeat, nonrepeating commands, prompt switching, connect/disconnect/reconnect,
conflict-safe keyboard/controller remapping, and one exact settings round trip
plus malformed-settings recovery, with a twelve-vector keyboard/controller,
latency, assist, and missed-window matrix plus two 31-action full-party
loadout workflows at golden hash `31805a5b`,
a dedicated accessibility replay covering all thirteen settings, four text
speeds and confirm-to-reveal, three battle speeds, four rolling-HP policies,
seven signed timing offsets, three UI scales, three flash/shake levels, two
color-independent encounter-cue styles, three audio buses, campaign-flag
import, version-1 profile migration, exact persistence, malformed-store
recovery, and atomic rewrite at golden hash `3526d564`,
a dedicated audio replay covering all eight controller states, nine scenes,
five authored ambiences, five buses, state/music/ambience transitions,
authored region-music selection, defeat, rolling-HP danger and surrender
cues, loop continuity, one-shot ducking, fade-down and release behavior, and
all three persisted levels at golden hash `c89e5951`,
a seeded field replay covering all seven
actor modes, all three contact openings, bounded group joining, safe instant
victory, all 24 stable actors, all 92 stage-selected pool slots, all 89 ordinary
groups, eight interior set-piece battles, and exact in-battle v22 round trips
for all sixteen appended actor records, a 300-step follower stress route, 64 rapid follower transitions, and
six environmental-hazard activations with protection/cure/soft-lock checks,
all eight movement/travel acceptance cases, one whole-party destination
landing, 4,992 authored-area safety samples, and a 256-seed field fuzz matrix with
131,072 actions, 1,536 door/recovery/travel transitions, 2,304 atomic save
round-trips, blocked spawn deferrals, and 8,192 no-trap probes. The same field
replay audits all 30 public interiors, enters and exits all 27 append-only room
instances, resolves their 201 linked door/local interactions, opens destination
travel from inside each room, and reproduces an exact save for every room,
100,000 seeded initiative orders, formation target distribution, Bash formula
goldens, exhaustive 0–99 condition Resistance, multi-hit/defense/dispel
ordering, the four-role tutorial scenario, persistent-Auto policy and
interruption; a dedicated progression replay covering 100 level samples,
640 stat samples, 168 derived-resource/mechanic samples, 16 reward-policy
boundaries, 880 level/bond ability-unlock checks, the Nerve critical formula,
800 exhaustive Nerve lethal-survival samples, and an exact v22 round trip; a
dedicated power replay covering all 32 records, eight categories, 28 families,
four tier steps, 104 exact/below-bound unlock checks, 16 battle fixtures, 13
field-use fixtures, seven recovery boundaries, 15 cost-policy boundaries, and
an exact transient-menu v22 round trip; a dedicated condition replay covering
all 11 stable records plus unconsciousness, 12 application paths, ten
resistance/immunity paths, 13 tick paths, 12 UI boundaries, 12 exact save
boundaries, 11 battle fixtures, three field fixtures, and ten cures; a
dedicated role-family replay covering all 12 techniques, four owners and
families, 36 unlock boundaries, 13 target samples, 12 effect fixtures, 38
controller steps, three invalidation cases, three Auto choices, and exact
transient-menu save normalization; a dedicated balance replay covering 34
same-level identity/field-utility samples, 10 PP/resource choices, all four
recovery goods, five rolling-rescue boundaries, five HP/Mood and boss-policy
samples, six condition interactions, all 12 role techniques at their authored
unlock boundaries, 30 Bond samples, and three start-to-ending play styles; a
fixed-seed campaign-profile suite covering ordinary, low-level, completionist,
and condition-heavy start-to-ending routes, 26 encounter attempts across all
three approach states, two rolling rescues, PP and goods use, eight surrender
and 17 forceful outcomes, four rejected inventory transfers, one
defeat-and-retry boundary, all 20 optional stories and ten optional bosses on
the completionist route, four exact final-save round trips, and a
byte-reproducible privacy-safe aggregate report under `build/`; a
campaign replay covering every one of the 24 event opcodes, all eight
milestones, base/marked/open world overlays, nine exact blocking-state save
round trips, one separation/reunion, one normal-versus-skip equivalence,
one resumable scripted battle, order-flexible prerequisites, all twelve
regions, seven premature-gate rejections, 177 controller-driven traversal
steps, and a reloaded final save; a dedicated side-story replay covering all
20 arcs, all 12 region bits, five callback contexts, 100 controller-driven
repeat interactions, and an exact v22 round trip; a dedicated enemy-behavior
replay covering all six profiles, five target policies, Strike/Mend/Rally, all
60 enemy phase records, all four defeat effects, a one-time reinforcement, UI
metadata, and an exact reinforced-battle save round trip; and a 315-operation
inventory replay covering all four members, capacity pressure, every goods
verb, equipment rollback, protected keys,
join/leave/knockout retention, modifier preference and depletion, exact-once
step/battle/rest transformations, bounded repair and lodging transactions,
all explicit item-policy families, four sorts, five filters, twelve atomic
party transfers, four complete loadouts, 95 shared-control inputs, six
equipment-preview fixtures, two exact save round trips, and twelve
malformed-codec probes; an 818-operation service replay covering all 80 catalog
goods, 48 equipment records, 11 stores, 25 service points, all 78 sellable
goods, bank transfers and battle-income routing, storage and paid
delivery, ordinary and specialist care, four progressive hints, limited remote
calls, six campaign-phase defeats, three service-state codec boundaries, and
256 economy-friction cycles; a controller-only save-slot replay covering all
three slots, create, continue, rename, delete confirmation and cancellation,
corruption isolation, legacy import, six personal prompt entries, four later
callbacks, and exact v22 round-trips across 540 inputs; runtime
graphics and audio loading; a 36,000-update release-readiness replay covering
private writable paths, bounded structured logging, an interrupted atomic
write, orderly signal shutdown, mixed world/battle play, and exact
memory/disk save round-trips; campaign/parity-schema tests,
`kilix-content`, and shared-library linkage. `make release-gate` adds
version-1 through version-21 migration fixtures,
shared-library suites, strict Clang, ASan/UBSan, staged-install audio smoke
testing, a reproducible checked release archive, a read-only clean-install
package check, and the fixed 2,592,000-update release soak. `make authoring-gate`
re-renders the sound-effect bank with `tools/render_sfx.py --check` (numpy
required; without it the check is skipped and the manifest checksums still
apply).

`make package` creates `build/dist/pleb-bound-0.3.0.tar.gz` and its SHA-256
file. The archive installs the binary, authoritative campaign, stable-ID, and
English-locale JSON, parity profile, state policy, release-readiness contract,
all runtime WAV files, cleaned graphics atlases and bitmaps, their provenance
manifests, and the license notices for every statically linked Kilix component.
`make test-package`, and therefore `make release-gate`, also applies the exact
contracts in `packaging/release-artifacts.json` and
`packaging/release-readiness.json`. The checks verify all 145
tracked source-media files, all 124 installed media files, core audio recipes
and CC0 source records, runtime music and ambience recipes, loop seam limits,
original graphics provenance, all fourteen installed license mappings, and
the complete 157-file/38-directory archive path, type, ownership, mode,
timestamp, and byte allowlist. It rejects undeclared media, hash or
packaged-byte drift, incomplete provenance or licenses, broken loop metadata,
extra files, links, and unsafe archive paths. Two independent runs must
produce the same report under `build/`.

## Release readiness and diagnostics

Interactive runs keep `runtime.log` beside the save and settings stores under
`$XDG_DATA_HOME/pleb-bound`, falling back to
`$HOME/.local/share/pleb-bound`. The application directory is mode `0700`;
the log and state files are mode `0600` and use same-directory atomic
replacement. The ASCII log is capped at 16 KiB and rotates as complete
records. Its fixed fields record startup subsystem status, terminal or
renderer failures, handled signals, final saves, and shutdown results. It
contains no timestamps, filesystem paths, player names, dialogue, or other
free text.

SIGINT, SIGTERM, SIGHUP, and SIGQUIT request an orderly stop. If a campaign
slot is active, shutdown writes it before restoring the terminal and signal
handlers. The readiness replay leaves an incomplete same-directory temporary
write beside a valid save, proves that the canonical state still loads, then
checks the signal path and another exact save/reload.

The packaged-runtime check extracts the archive to a read-only installation,
runs from an unrelated read-only working directory with a minimal environment,
and proves that only the private XDG state directory changes. It runs version,
selftest, graphics, localization, structural performance, and quick-readiness
commands against the stripped executable. The supported package is
little-endian ELF64 for Linux x86-64 using the System V ABI and the glibc
x86-64 loader. It must be PIE with GNU_RELRO and a non-executable stack, have
no RPATH or RUNPATH, and depend only on `libc.so.6`, `libm.so.6`, and
`libz.so.1`.

`make test-release-readiness` simulates exactly 24 hours at 30 updates per
second. Its checked run covers 2,212,150 world updates, 379,850 battle updates,
13,650 encounters, 48 canonical codec round-trips, and four durable
save/reloads at golden hash `b4768077`. The shorter blocking replay uses
36,000 updates and hash `fc176c1a`.

## Save compatibility

The runtime manages `campaign-1.save`, `campaign-2.save`, and
`campaign-3.save` as independent validated stores. A missing slot is available
for a new campaign; an unreadable slot is isolated and can be deleted without
opening or replacing either neighbor. F5, F9, phone checkpoints, world-exit,
and quit all target the active slot. If Slot 1 is empty and a valid earlier
`campaign.save` exists, its state is copied into Slot 1 and the source is
left untouched. A failed active-slot write leaves the player in the current
campaign, reports the failure, and never opens a selector that could reload
stale progress. Shutdown likewise reports success only when the save API
returns its explicit successful-save event.

Control mappings use a separate validated `input-settings.save` store shared
by all campaign slots. Its version-1 payload is fixed at 372 bytes, is written
atomically, and falls back to defaults if its magic, version, action count,
reserved bytes, key ranges, required bindings, or context conflicts are
invalid. Changing controls never rewrites campaign progress.

Accessibility preferences use a separate validated
`accessibility-settings.save` store shared by all campaign slots. Its
version-2 payload is fixed at 44 bytes: a 12-byte header, thirteen one-byte
values, and 19 required-zero reserved bytes. The thirteenth value stores the
signed timing offset in biased form. Version-1 profiles migrate atomically
with a zero offset. Missing settings begin with safe defaults and import
reduced motion, high contrast, and timing assist from the first valid campaign
opened; an invalid store is replaced with defaults. Every adjustment is
written atomically, and changing access preferences never rewrites campaign
progress.

Campaign saves use a fixed 2048-byte version-22 payload. In addition to the
four-member Front/Back formation, persistent Auto state, battle-scoped shield,
counter, and reflection charges, persistent role-practice progress, temporary
guests, maps, scripts, inventory, equipment, PSI progression, bonds, grouped
battles, rolling HP, action queue, initiative scores, encounter advantage, run
attempts, terminal battle outcome, cinematic state, movement presentation, and
the three legacy access flags retained for profile migration, it atomically
stores every field actor's position, facing, behavior, timers, the complete
participating-actor mask, and the composite cash/XP reward budget. It also
stores the ordered cell and facing of all four core train slots and the
support-guest slot, the active movement mode, the visited-destination mask, and
the current destination selection. The loader stores canonical sorted
`(item ID, count)` pairs for up to 16 shared stacks and four distinct stacks
per member. It packs the current inventory owner, recipient, and verb into one
byte and records each member's head slot by stable head-kind ordinal. This
sparse layout can grow the authored goods catalog without a dense
catalog-sized payload. The payload also stores the player's signed pixel
offset from the current field-cell center and the signed displacement of an
active walk, so a step or corner slide in progress reloads at the exact
feet-box position. Steps are whole cells; an offset left by an older save is
snapped back to the cell centre on the next step.

Role-family tier selection is transient: saving from that menu stores the
underlying encounter and current action token, then a load starts each family
at tier one. Persistent New/Practiced progress remains part of v22, and a
decode/re-encode produces identical bytes.

Version 16 appends four armed-modifier IDs, a rest counter, and 16 canonical
four-byte lifecycle records. Each nonempty record stores owner, item, remaining
transform steps, and repair progress; records are owner/item sorted, unique,
attached to a real carried stack, and followed only by zero records. The
version-16 prefix uses 1,091 bytes.

Version 17 appends separate bank balance, safe checkpoint, defeat count,
limited remote-service use, battle-income routing, and resumable service-menu
state. Eight canonical four-byte storage records hold item, count,
transformation age, and repair progress in ascending item order. The complete
canonical state uses 1,167 bytes and requires the remaining 881 envelope bytes
to be zero. The decoder rejects gaps, duplicate or misordered IDs, ownership
mismatches, impossible modifier or lifecycle values, invalid checkpoint and
service state, excess remote use, reserved bits, invalid head ordinals, and
nonzero padding.

Version 18 appends the milestone mask, eight signed campaign-variable slots,
the viewed-program mask, viewed-cinematic mask, active program and instruction
cursor, wait and choice state, and bounded camera/effect presentation. The
complete canonical state uses 1,251 bytes and requires the remaining 797
envelope bytes to be zero. Dialogue, waits, choices, cinematics, and scripted
battles can therefore reload at their exact event boundary without replaying a
mutation. Version 1 through version 17 migration clears new campaign state,
except that an already-completed legacy save receives the complete milestone
mask so its ending remains concluded; the frozen v17 fixture proves the
boundary.

Version 19 preserves the complete 1,251-byte version-18 prefix and appends
sixteen field-actor records for the later regions. Each record stores position,
facing, behavior, wait steps, and respawn steps in the same six-field form as
the original eight actors. The canonical state uses 1,635 bytes and requires
the remaining 413 envelope bytes to be zero. Version 1 through version 18
initialize these appended actors at their authored homes; if a restored player
already occupies one of those homes, that actor receives a one-step deferred
respawn. The frozen v18 fixture proves the prefix boundary.

Version 20 preserves the complete 1,635-byte version-19 prefix and appends four
fixed 13-byte party-name records. Each name contains one to twelve ASCII
letters, apostrophes, or hyphens followed by a zero byte and zero-filled tail.
The canonical state uses 1,687 bytes and requires the remaining 361 envelope
bytes to be zero. Version 1 through version 19 initialize these records to the
four authored role names; the frozen v19 fixture proves the prefix boundary.

Version 21 preserves the complete 1,687-byte version-20 prefix and appends two
fixed 13-byte personal-answer records: Comfort Dish and Lucky Sound. Each uses
the same bounded ASCII and zero-tail rules as party names. The canonical state
uses 1,713 bytes and requires the remaining 335 envelope bytes to be zero.
Version 1 through version 20 initialize both answers to safe authored defaults;
the frozen v20 fixture proves the prefix boundary.

Version 22 preserves the complete 1,713-byte version-21 prefix and appends four
signed 32-bit fields: the player's X/Y pixel offset from the current field-cell
center and the X/Y displacement of an active walk. The canonical state uses
1,729 bytes and requires the remaining 319 envelope bytes to be zero. Version
1 through version 21 initialize the player at the cell center with no active
displacement; the frozen v21 fixture proves the prefix boundary.

Member growth curves, derived combat stats, reward percentages, and Nerve
probabilities are immutable authored rules. Existing level, XP, bond,
equipment, condition, HP, and PP fields reproduce them after load, so this
earlier progression milestone required no save-layout change.
The curves preserve or raise every prior v17 HP/PP ceiling, and loading a
prior level-20 surplus canonicalizes it to the documented `XP MAX` state.

The loader explicitly migrates the exact 2048-byte version-21 personal-answer
state, version-20 named campaign state, version-19 campaign state,
version-18 campaign state,
version-17 service state,
version-16 lifecycle state,
1024-byte version-15 sparse-equipment state, version-14 bounded-inventory state,
version-13 movement state,
version-12 follower-train state, version-11 encounter-link state, version-10
visible-enemy state, 768-byte version-9 role-practice state, version-8 defense
state, version-7 tactics state, version-6 initiative state, version-5 battle
state, and version-4 campaign, plus the 512-byte version-3 campaign, 160-byte
version-2 party slice, and original 40-byte version-1 prototype. The bounded
dispatcher selects each exact layout. Legacy shared goods become protected
group keys or are distributed losslessly into personal inventories in stable
member order. Legacy saves begin with an empty bank and locker, no used remote
calls, battle-income routing off, and their restored position as the recovery
checkpoint. They also begin with no milestone, variable, viewed-program, or
campaign-presentation state. A golden fixture for every legacy version lives in
`tests/fixtures/`.
The precise rolling-HP, release-storage, and migration policy is documented in
`docs/STATE_MODEL.md`.

## Parity evidence

`packaging/full-parity.json` tracks all 87 public parity requirements without
claiming unfinished rows. `content/stable_ids.json` freezes shipped gameplay and
cinematic identifiers, including campaign flags, variables, programs,
milestones, and world overlays. `make test-content` cross-checks both against
runtime content and writes a deterministic evidence summary under `build/`.
`packaging/production-scale.json` separately freezes the original production
minimums; its checked dashboard reports every current count and deficit and
supports a stricter completion mode without treating a foundation as finished
content. All sixteen production minima now pass: the catalog includes four core
members, twelve regions, 30 public interiors, eight milestones, 80 goods, 48
equipment records, 32 abilities, 25 service points, 300 interactions, 20
optional stories, callbacks in every region, 60 enemies across 15 role
families, 100 encounter groups, twelve boss/set pieces, and 24 battle-visual
profiles. This scale dashboard is a content-capacity gate; the separate
87-requirement parity profile now reports all 87 rows `DONE`, with no partial
or missing acceptance evidence.

## Runtime organization

`src/game.c` owns initialization, input dispatch, and the fixed update loop.
The runtime is split into focused `game_*.c` modules for collision, movement and
visual motion,
world and field encounters, party and inventory, battle and enemy AI, PSI and
role actions, services, story progression, save encoding/migration, and state
validation. Frontends use `game.h`; cross-module helpers live in the private
`game_internal.h`. `game_save_layout.h` freezes the versioned wire offsets.

Deterministic fixtures and scripted replays live in `tests/replay_*.c` with a
private `replay_internal.h`. They remain linked for the existing CLI diagnostic
commands. Localization treats the split runtime and replay sources as the same
logical `runtime.game` domain, preserving published text IDs and save fixtures.

`make test-playthrough` starts a new campaign and reaches the ending using normal
movement, interaction, and automatic battle commands. Collision-only planning
routes whole-cell steps around scenery; it never rewinds combat, teleports the party,
grants rewards, or edits progression. The route validates every update and
resumes from saves after each stop, including a field encounter after its
reinforcement arrives. Invalid reinforcement identities, rewards, and timing
remain rejected. The same route then runs on Relaxed and Hard: Relaxed must
finish with no defeats or knockouts and clearly less damage per round, and
Hard must deal clearly more damage per round (measured up to any defeat).
This supplements the isolated mechanic and campaign fixtures.

Static battle scenery is composed during graphics initialization. Sprite drawing
uses the shared SDK's destination-sampled nearest-neighbor path; rectangle
blending stays in `render_primitives.c`. `make test-render-primitives` checks
integer compatibility, fractional opacity, clipping, resized images and rectangle
edge coverage. The 99 render goldens, 184-frame performance budget, and
allocation-free hot-frame checks still apply.

## Shared stack

- `kilix-top-down-engine`: viewport fitting, camera shake, framebuffer,
  fixed-step visual motion, opaque nearest-neighbor sprites, fast
  integer-aligned fills, transformed software-rendering primitives, and
  visible-cell culling.
- `kilix-world`: projection-independent grid rules and the top-down cell
  layout adapter used by movement and rendering.
- `kilix-game-kit`: fixed-step clock plus pinned Kitty terminal/input,
  soft-raster, PCM mixer/bank, and kilix-state libraries.
- `kilix-assets`: installed/source asset resolution, graphics-manifest parsing,
  bounded PNG caching, and grid atlas slicing.
- `kilix-ui`: shared panels, dialogue/portrait layout, lists, meters, and
  prompts plus the live inventory composite.
- `kilix-story`: transactional one-shot object and chapter progression.
- `kilix-content`: validates immutable installation/catalog metadata only.
- `kilix-game-tools`: shared catalog, audio, and graphics release validation.
- `tools/render_sfx.py`: in-repo sound-effect synthesizer used by `make audio`
  and `make audio-check`.
