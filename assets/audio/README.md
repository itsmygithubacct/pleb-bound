# Audio asset contract

The runtime loads 47 semantic cues from two deterministic banks. The
`core/suburban` bank supplies 34 one-shot effects selected from its complete
65-WAV catalog. The `runtime` bank adds eight music or sting cues and five
looping ambience cues. Release archives therefore contain 78 WAV files.

The core bank is synthesized by `tools/render_sfx.py` (0.2.4 redo; the
earlier generator-and-Foley bank is retired). Run `make audio` to re-render it
and `make audio-check` (part of `make test-audio`) to verify that the
committed files match their recipes byte for byte. Nothing is recorded or
sampled: every cue is a function built from mallet-bar, glockenspiel,
FM-bell and plucked-string models, swept-sine thumps, and band-passed noise
whooshes and clicks, with a small synthetic room. Tonal cues share F major,
so overlapping sounds stay consonant. Each cue's random generator is seeded
from the SHA-256 of its name.

Levels are set by class, not by ear per file. `manifest.json` records each
cue's class and its measured peak and RMS:

| Class | Target | Cues |
| --- | --- | --- |
| tick | -31 dB | cursor move, text blip, footstep |
| ui | -24 dB | confirm, cancel, error, dialogue open, scooter |
| sfx | -20 dB | ordinary game events |
| impact | -19 dB | hits and knocks |
| event | -17.5 dB | rewards, stings, big moments |

The loudness measure is a gated 40 ms RMS after a 100 Hz high-pass and a
2 kHz lift, held no lower than the unweighted level minus 1.5 dB so bass
thumps are not over-boosted. Peaks pass a soft knee from -9 dBFS to a -3 dBFS
ceiling. `source-provenance.json` declares no recorded collections.

`runtime/showcase` contains four looping themes and four nonlooping stings.
The themes are original, pattern-authored synthesis with no sample banks.
`tools/postprocess_music_loops.py` applies and verifies a deterministic
equal-power head/tail overlap on the four loop captures; the manifest retains
both source and runtime hashes plus measured seam ratios. The five
`runtime/ambience` profiles are deterministic synthesized wind, crowd,
mechanical, uncanny-space, and Maple Loop woodland loops. Each keeps a
colocated recipe, checksum, format, duration, and seam manifest. The
`maple` bed is rendered by `soundgen ambience render forest` and belongs to
Maple Loop alone, so the opening region does not share a place identity with
any other authored area.

The audio controller maps those assets to world, battle, boss,
Strange-condition, system-UI, recovery, milestone, finale, and defeat scenes.
Each area authors its own ambience bed and field music track, so region
identity is content data rather than a derived environment profile;
Strange-condition and unsettled-region music no longer share the menu theme.
The controller crossfades music, fades ambience between all five authored
beds, ducks music and ambience under important one-shots, and routes master,
music, SFX, UI, and ambience through separate mixer buses. The player-facing
Effects setting controls SFX, UI, and ambience together.

Local development resolves paths below `assets/audio`; installed builds use
`$PLEB_BOUND_DATA_DIR/audio` or the compiled installation path. Missing files
remain silent during ordinary startup. The staged-install and release gates
require all 47 runtime cues, validate all 78 WAVs and six runtime manifests,
check loop seams, and run the deterministic state-transition replay at golden
hash `c89e5951`.
