# micro:bit + Zephyr RTOS Hand-Swing POV Roadmap

- Revision: v0.42
- Date: 2026-12-03
- Status: **CURRENT CANDIDATE; WEB5 IN_PROGRESS**
- Baseline: `pov_save_M6_VRES13_WEB5_v0_41_release_prep_mit_review_2026-12-03`
- Requirements: v0.8 unchanged; Document Control v0.6 unchanged
- Paired milestones: `MILESTONES_microbit_zephyr_hand_swing_pov_v0.42.md`

v0.42 finalizes the offline public-package candidate without changing firmware,
Web app behavior, CMake behavior, overlays, or development history. It adds a
positive source manifest, beginner and developer packages, exact M+ license
text, a local dependency audit, and reproducible package verification.

WEB5 remains IN_PROGRESS until human review closes publication gates. WEB4
remains DEFERRED. Historical OPEN and WAIT items remain unchanged. No commit,
tag, push, flash, GitHub repository, Release, or public URL is claimed here.

The retained evidence is the v0.40 bounded visual PASS, eleven glyph SAVED
acknowledgements, and human-reported cold-power PASS for the final saved `?`.
The save timing limitation remains approximately 86 skipped 1 ms display slots
per save in the v0.40 trace; it is not claimed fixed.

## v0.42 sequence

1. Preserve the approved source and verified HEX.
2. Copy and hash the approved PixelMplus license; identify the separate JIS mapping notice.
3. Audit locally available Zephyr/NCS/HAL/compiler license evidence.
4. Validate the positive public source allowlist and package it offline.
5. Run applicable host tests and a clean target build; compare HEX bytes.
6. Leave unresolved dependency and human publication decisions for review.
