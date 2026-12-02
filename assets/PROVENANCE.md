# Asset provenance

Every image and sound in this repository was made for Pleb-Bound. No asset
is taken from, traced from, or modelled on an existing game, and no prompt
named an existing game, studio, character or franchise. Characters, places,
creatures, music and sound effects are original; genre conventions are only
parodied.

## Graphics

All bitmaps and atlases were produced with OpenAI's built-in image
generation tool from original prompts written for this project, sometimes
guided by the project's own earlier images as style references, and then
post-processed with Pillow (chroma removal, grid normalization, palette
reduction, nearest-neighbor or high-quality resampling).
`graphics/manifest.json` lists every runtime file with its SHA-256, source
master and grid, and `make test-graphics` checks those hashes. Source masters
and prompt logs live under `graphics/source/`.

| Family | Runtime files | Sources and prompts |
| --- | --- | --- |
| Characters, NPCs, enemies, portraits, items and effects, interface, environment tiles, vehicles, battle backdrops | `graphics/atlases/*.png` (first ten atlases in the manifest) | `graphics/source/` per family |
| Battle and area backdrops | `graphics/bitmaps/backdrops/` | `graphics/source/backdrops.png` |
| Painted Maple Loop world map | `graphics/bitmaps/worlds/` | `graphics/source/` |
| Thirteen cinematic plates | `graphics/bitmaps/cinematics/` | `graphics/source/cinematics/` (`make test-cinematics` regenerates them from the masters) |
| World kit | `graphics/atlases/world-*.png` | `graphics/source/world-kit/` |
| Title key art | `graphics/bitmaps/title/` | `graphics/source/title/` |

The title logo, menus, floating numbers, confetti and other effects are drawn
by code at runtime; no text is baked into any image.

## Audio

Sound effects are rendered deterministically by the pinned
`python_sound_generator` authoring tool (`make audio`); any recorded layer
comes only from that tool's approved CC0/public-domain catalog. The music
themes and stings in `audio/runtime/showcase/` are original pattern-authored
synthesis with no sample banks, and the ambience beds in
`audio/runtime/ambience/` are deterministic synthesized loops. Seeds, checksums,
creators, licenses and source references are recorded in
`audio/source-provenance.json` and described in `audio/README.md`.

## World kit (2026-12-02)

The built-in image generation tool created original pixel art for Pleb-Bound. It used the project's `graphics/atlases/environment.png` and `graphics/bitmaps/worlds/maple-loop-world-v1.png` as style references. The new materials and sprites were designed for this kit without third-party game assets.

| Runtime atlas in `graphics/atlases/` | Format and layout |
| --- | --- |
| `world-grounds.png` | 1536 × 1152 RGB, 4 × 3 grid of twelve 384 × 384 seamless grounds |
| `world-walls.png` | 384 × 960 RGB, ten 384 × 96 wall faces that repeat horizontally |
| `world-props.png` | 768 × 864 RGBA, 48 bottom-aligned props in 96 × 144 cells |
| `world-decals.png` | 1024 × 512 RGBA, 32 centered 128 × 128 floor decals |

The game composes each area's floor plate from these atlases at runtime
(`src/area_art.c`); nothing is pre-baked per area.

The two optional decal details, a dropped button and a short length of loose thread, share the bottom-right cell. The other cells follow the brief's order.

The selected PNG masters and verbatim prompts, including earlier attempts where applicable, are in `graphics/source/world-kit/`. Run `python tools/process_world_kit.py` from the repository root with Pillow installed to rebuild the runtime atlases. The script crops the textures and sprite cells, blends the texture joins, reduces the art to its working pixel grid and palette, and scales it up with nearest-neighbor sampling. It verifies PNG sizes and modes, texture edge joins, and sprite cell occupancy and alignment.

## Doors and title key art (2026-12-02)

The built-in image generation tool created twelve original entrance sprites and a title illustration for Pleb-Bound. The door sheet uses the project's world prop, ground, and wall atlases as style references. The title illustration uses the character and portrait sheets, the dusk bus and dead-letter arrival cinematic plates, and the Maple Loop map as references. The second title pass extended the dark hillside for the menu overlay.

- Door master and prompt log: `graphics/source/world-kit/doors.png` and `graphics/source/world-kit/prompts.json`.
- Door runtime: `graphics/atlases/world-doors.png`, a 768 × 576 RGBA atlas of twelve 192 × 192 cells. Run `python tools/process_world_kit.py doors` to crop, pixel-scale, lay out, and validate the door sheet. The default build includes it.
- Title master and prompt log: `graphics/source/title/title-key-art.png` and `graphics/source/title/prompts.json`.
- Title runtime: `graphics/bitmaps/title/title-key-art.png` and `title-key-art.ppm`. The RGB 768 × 672 pair uses the same pixels from a centered Pillow `ImageOps.fit` with Lanczos resampling. The PPM is binary P6.
