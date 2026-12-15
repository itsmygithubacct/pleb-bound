# Pleb-Bound

A very odd suburban quest. Pleb-Bound is an original, start-to-finish party
RPG that runs inside your terminal: four friends from the cul-de-sac of
Maple Loop chase democratic mailboxes, an impossible corner mart, a nearly
vacant civic mall and the Moon Basement all the way to the Dead Letter Sea.
Fights can be won by force or talked down, and the whole thing is drawn with
pixel graphics straight into a Kitty-graphics terminal.

![Title screen](docs/screenshots/title.png)

| | |
|---|---|
| ![Maple Loop](docs/screenshots/maple-loop.png) | ![Unpaid Parking Meter and Hostile Coupon battle](docs/screenshots/battle.png) |
| ![Inside the Route Permit Nook](docs/screenshots/interior.png) | ![Settings](docs/screenshots/settings.png) |

Captured in Kitty at 1024 × 896 during a new campaign.

## Features

- A complete campaign: 39 maps in twelve regions, 30 enterable interiors,
  60 enemies, 100 encounter groups, bosses, side stories and an ending.
- Turn-based battles with rolling HP (finish a fight fast and a fatal blow can
  be survived), timing bonuses, PSI powers, per-friend role techniques,
  formation rows, and a peaceful Talk route that still counts as a win.
- Every area is composed at load time from an original world kit, so each
  shop, office, library and greenhouse has its own floor, walls, furniture,
  doors and lighting.
- Title screen with an attract demo, Settings (difficulty, volume, text
  speed, reduced motion and the full accessibility page), a four-page How to
  Play, and lifetime Records.
- Three independent save slots with named parties; the game saves when you
  leave or quit, and phones save on the spot.
- Keyboard, mouse and game controller, with every action remappable.
- An original sound set synthesized from code (`tools/render_sfx.py`), with
  every effect levelled by class so clicks stay quiet and rewards stand out.
- Accessibility: four text speeds, reduced motion, flash and shake reduction,
  high contrast, three UI sizes, timing assist and offsets, symbol encounter
  cues, and separate master, music and effects volumes.
- Difficulty: Relaxed, Standard (the intended balance) or Hard, changeable at
  any time without touching your save.

## Requirements

- Linux or another POSIX system with a C11 compiler (GCC or Clang), Make and
  zlib development headers.
- A terminal that supports the Kitty graphics protocol, such as kitty,
  WezTerm or Ghostty. The game fits itself to the window and keeps working
  when you resize it; 960x540 pixels or larger is comfortable.
- Optional: a game controller (Linux joystick device), and Python 3 with
  Pillow plus ripgrep to run the full test suite.

## Build and play

```sh
git clone --recursive https://github.com/itsmygithubacct/pleb-bound.git
cd pleb-bound
make
./pleb-bound
```

If you cloned without `--recursive`, run
`git submodule update --init --recursive` first. Inside the [Kilix](https://github.com/itsmygithubacct/kilix) launcher the
game is also available as `kilix games play pleb-bound`.

Saves, settings and records live in your user data directory
(`$XDG_DATA_HOME/pleb-bound`, normally `~/.local/share/pleb-bound`).

## Controls

| Action | Keyboard | Mouse |
|---|---|---|
| Move / choose | Arrows or WASD | Wheel, hover |
| Confirm, talk, open doors | Enter or Space (or walk into a doorway) | Left click |
| Back in a menu | Esc or Backspace | Right click |
| Save and return to title from the world | Backspace | Right click |
| Pause menu (save, load, remap, accessibility, quit) | Esc or F1 | |
| Goods and equipment | I | |
| Party status and formation | F | |
| Field powers | P | |
| Check without using | C | |
| Battle: Bash, PSI, Goods, Talk | 1, 2, 3, 4 | Left click confirms |
| Battle: Role, Guard, Auto, Run | R, G, X, Backspace | |
| Save and quit | Q | |

Esc pauses in the field, in battle and during story scenes. Press Esc again
to resume. Backspace (BKSP in short prompts) skips eligible scenes. Ctrl+C
leaves the game running.

With a controller, the stick or D-pad moves, A confirms, B goes back and
Start pauses; every other button is shown in the on-screen prompts.

Remap gameplay keys in Settings > Remap controls or the pause menu. Esc
always pauses or goes back. Prompts follow whichever device you used last. The full
reference, including menus and the postgame gallery, is in
[docs/SYSTEMS.md](docs/SYSTEMS.md#controls).

## Testing

```sh
make test          # unit, replay, render-golden and campaign tests
make release-gate  # clean build, tests, sanitizers and clang build
./pleb-bound --render-tour /tmp/tour   # write every area, battle and menu as images
```

`make test` is deterministic: replays, renders and the 1,200-tick selftest
are checked against golden hashes. Render timing checks become advisory when
the host is overloaded; set `PLEB_BOUND_STRICT_TIMING=1` to enforce them.

## Project layout

- `src/` game runtime (`frontend.c` title layer, `area_art.c` area
  composition, `game_fx.c` feedback effects, `render.c` presentation)
- `content/campaign.json` the campaign, compiled at build time
- `assets/` graphics and audio, with provenance in
  [assets/PROVENANCE.md](assets/PROVENANCE.md)
- `third_party/` the shared Kilix stack (git submodules)
- `docs/SYSTEMS.md` detailed systems, save format and test reference

## License

MIT, see [LICENSE](LICENSE). All characters, places, art, music and sounds
are original to this project; see [assets/PROVENANCE.md](assets/PROVENANCE.md).
