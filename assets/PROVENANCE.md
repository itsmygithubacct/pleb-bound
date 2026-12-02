# Asset provenance

## World kit (2026-12-02)

The built-in image generation tool created original pixel art for Pleb-Bound. It used the project's `graphics/atlases/environment.png` and `graphics/bitmaps/worlds/maple-loop-world-v1.png` as style references. The new materials and sprites were designed for this kit without third-party game assets.

| Runtime files in `graphics/world-kit/` | Format and layout |
| --- | --- |
| `ground-*.png` (12) | 384 × 384 RGB, repeat on both axes |
| `wall-*.png` (10) | 384 × 96 RGB, repeat horizontally |
| `props.png` | 768 × 864 RGBA, 48 bottom-aligned props in 96 × 144 cells |
| `decals.png` | 1024 × 512 RGBA, 32 centered 128 × 128 cells |

The two optional decal details, a dropped button and a short length of loose thread, share the bottom-right cell. The other cells follow the brief's order.

The selected PNG masters and verbatim prompts, including earlier attempts where applicable, are in `graphics/source/world-kit/`. Run `python tools/process_world_kit.py` from the repository root with Pillow installed to rebuild the runtime assets. The script crops the textures and sprite cells, blends the texture joins, reduces the art to its working pixel grid and palette, and scales it up with nearest-neighbor sampling. It verifies PNG sizes and modes, texture edge joins, and sprite cell occupancy and alignment.

## Doors and title key art (2026-12-02)

The built-in image generation tool created twelve original entrance sprites and a title illustration for Pleb-Bound. The door sheet uses the project's world prop, ground, and wall atlases as style references. The title illustration uses the character and portrait sheets, the dusk bus and dead-letter arrival cinematic plates, and the Maple Loop map as references. The second title pass extended the dark hillside for the menu overlay.

- Door master and prompt log: `graphics/source/world-kit/doors.png` and `graphics/source/world-kit/prompts.json`.
- Door runtime: `graphics/atlases/world-doors.png`, a 768 × 576 RGBA atlas of twelve 192 × 192 cells. Run `python tools/process_world_kit.py doors` to crop, pixel-scale, lay out, and validate the door sheet. The default build includes it.
- Title master and prompt log: `graphics/source/title/title-key-art.png` and `graphics/source/title/prompts.json`.
- Title runtime: `graphics/bitmaps/title/title-key-art.png` and `title-key-art.ppm`. The RGB 768 × 672 pair uses the same pixels from a centered Pillow `ImageOps.fit` with Lanczos resampling. The PPM is binary P6.
