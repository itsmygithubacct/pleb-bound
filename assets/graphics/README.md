# Pleb-bound graphics pack

This directory contains the original production graphics pack for Pleb-bound. It was generated on 2026-07-22 and 2026-07-23 with OpenAI's built-in image generator from original Pleb-bound descriptions. Its prompts and image references were created specifically for this project.

`source/` preserves immutable generated masters, including magenta chroma sheets and thirteen high-resolution cinematic plates. `atlases/` contains chroma-cleaned, despilled PNGs normalized to exact cell grids, including the 2026-07-27 Maple Loop neighbor sheet. `bitmaps/backdrops/` contains each battle scene as both a 320×180 PNG and a P6 PPM; `bitmaps/worlds/` contains the continuous 1920×1152 Maple Loop runtime plate as a PNG/PPM pair; `bitmaps/cinematics/` contains each illustrated story scene as a 480×270 PNG and P6 PPM pair displayed at its original 16:9 aspect inside the 8:7 runtime frame. Every cinematic runtime pair is produced by `tools/generate_cinematic_derivatives.py`, which downsamples the 1672×941 master once with Lanczos filtering; no runtime derivative is ever resampled from another derivative. High-resolution cinematic masters remain source-only and are not installed.

At runtime, the game loads nine gameplay atlases, four PNG backdrops, one continuous world plate, and thirteen PNG cinematic plates from the installed data directory, falling back to this source-tree directory for local builds. The bounded PNG decoder accepts the pack's non-interlaced 8-bit RGB/RGBA files, verifies chunk CRCs and exact catalog dimensions, and exposes atlas cells without copying them. Rendering uses the pack across world, full-screen encounter, dialogue, inventory, ending, and postgame Reminisces states; any unavailable atlas cell falls back independently to code-native art, while a missing cinematic uses a neutral text panel.

The complete graphics contract is in `manifest.json`. `cinematics/index.json` adds stable scene IDs, keyed story triggers, replay keys, alt text, skip policy, dimensions, and runtime PNG hashes for authoring-pipeline and future campaign integration. Cell coordinates are zero-based: `x = column * cell_width`, `y = row * cell_height`. Transparent sheets use straight RGBA; environment and backdrop sheets are opaque. Use nearest-neighbor sampling for pixel art.

Run `make test-graphics` after changing any generated file or grid metadata. Run `make cinematics` to regenerate the cinematic runtime pairs from their masters and `make test-cinematics` to prove the committed pairs, manifest hashes, and scene index still match a fresh generation. This provenance record documents the workflow; it is not a legal opinion about any particular distribution.

`atlases/maple-loop-bus-v1.png` and `atlases/maple-loop-car-v1.png` are original
transparent vehicle assets generated with the built-in image tool. Their full
prompts and provenance are in `source/vehicles-prompts.txt`. Each uses a one-cell
atlas entry. They are drawn at 336×120 and 168×70 world pixels beside 80-pixel
character cells. Alpha comes from the asset, not a tile-mask overlay.
