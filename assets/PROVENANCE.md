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
