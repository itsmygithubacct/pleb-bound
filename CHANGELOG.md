# Changelog

All notable changes to Pleb-Bound are recorded here.

## Unreleased

### Fixed

- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.

### Added
- Title screen over new key art with a drawn, animated logo, and a menu:
  Continue, Campaigns, Settings, How to Play, Records and Quit.
- Attract demo: after twenty idle seconds on the title, the party walks
  Maple Loop and fights a few battles until any key, click or button.
- Settings page with a Relaxed / Standard / Hard difficulty, master, music
  and effects volume, text speed, reduced motion, and links to the full
  accessibility and control-remapping pages.
- Four-page How to Play that shows your current key bindings.
- Lifetime Records (battles won, peaceful endings, bosses, party wipes,
  campaigns finished, fastest finish, highest level, most steps, total and
  per-slot play time) saved in the user data directory.
- Mouse support: hover and click menu rows on the title layer; elsewhere left
  click confirms, right click goes back and the wheel moves cursors.
- Battle and field feedback: floating damage, heal and miss numbers, hit
  sparks, enemy jolt, screen shake on heavy hits, victory confetti, a
  level-up banner and footstep dust. Reduced motion turns the motion off and
  keeps the numbers.
- World kit: original ground, wall, prop, decal and door art. Every area
  except the painted Maple Loop is now composed when you enter it, so each
  shop, office, library, greenhouse and basement has its own floor, walls,
  furniture, lighting and themed entrances, and small rooms are centred in
  the view instead of leaving an empty band.
- `--render-tour DIR` writes every area, battle visual and front-end screen
  as images, and `--frontend-replay-test DIR` covers the new menus, records,
  difficulty, mouse rows and attract demo in `make test`.

### Changed
- Escape from the field saves and returns to the title (Continue resumes);
  the campaign slot selector is still one step away under Campaigns.
- Long enemy names wrap onto two lines instead of being cut off.
- Text and image drawing are faster, and render timing checks become
  advisory when the test host is overloaded (`PLEB_BOUND_STRICT_TIMING=1`
  enforces them).
- README rewritten for players; the detailed systems reference moved to
  `docs/SYSTEMS.md`.

### Compatibility
- Campaign saves are unchanged (version 22). Difficulty and records live in
  a separate profile file, so older saves load as before and Standard
  difficulty plays exactly as the authored balance.

## 0.3.0

- Complete campaign across 39 maps with peaceful and forceful encounter
  resolutions, three save slots, controller support, remappable controls,
  thirteen accessibility settings, rolling HP, and deterministic replay and
  render-golden tests. See `docs/SYSTEMS.md` for the full reference.
