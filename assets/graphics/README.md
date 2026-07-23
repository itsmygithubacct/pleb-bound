# Pleb-bound graphics pack

This directory contains the original production graphics pack for Pleb-bound. It was generated on 2026-07-22 and 2026-07-23 with OpenAI's built-in image generator from original Pleb-bound descriptions. Its prompts and image references were created specifically for this project.

`source/` preserves immutable generated masters, including magenta chroma sheets and thirteen high-resolution cinematic plates. `atlases/` contains chroma-cleaned, despilled PNGs normalized to exact cell grids. `bitmaps/backdrops/` contains each battle scene as both a 320×180 PNG and a P6 PPM; `bitmaps/cinematics/` contains matching runtime pairs for the illustrated story scenes. High-resolution cinematic masters remain source-only and are not installed.

At runtime, the game loads the six cleaned atlases, four PNG backdrops, and thirteen PNG cinematic plates from the installed data directory, falling back to this source-tree directory for local builds. The bounded PNG decoder accepts the pack's non-interlaced 8-bit RGB/RGBA files, verifies chunk CRCs and exact catalog dimensions, and exposes atlas cells without copying them. Rendering uses the pack across world, encounter, dialogue, inventory, ending, and postgame Reminisces states; any unavailable atlas cell falls back independently to code-native art, while a missing cinematic uses a neutral text panel.

The complete graphics contract is in `manifest.json`. `cinematics/index.json` adds stable scene IDs, keyed story triggers, replay keys, alt text, skip policy, dimensions, and runtime PNG hashes for authoring-pipeline and future campaign integration. Cell coordinates are zero-based: `x = column * cell_width`, `y = row * cell_height`. Transparent sheets use straight RGBA; environment and backdrop sheets are opaque. Use nearest-neighbor sampling for pixel art.

Run `make test-graphics` after changing any generated file or grid metadata. This provenance record documents the workflow; it is not a legal opinion about any particular distribution.
