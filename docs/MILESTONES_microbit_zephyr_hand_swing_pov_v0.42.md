# micro:bit + Zephyr RTOS Hand-Swing POV Milestones

- Revision: v0.42
- Date: 2026-12-03
- Status: **CURRENT CANDIDATE; WEB5 IN_PROGRESS**
- Paired roadmap: `ROADMAP_microbit_zephyr_hand_swing_pov_v0.42.md`

| Area | Status | Boundary |
|---|---|---|
| WEB1 | HUMAN_BROWSER_PASS_REPORTED | prior bounded evidence unchanged |
| WEB2 | BOUNDED HUMAN HARDWARE/OPTICAL PASS / CLOSED | frozen tested scope unchanged |
| WEB3 | BOUNDED HUMAN HARDWARE/OPTICAL PASS / CLOSED | frozen tested scope unchanged |
| WEB4 | DEFERRED / NOT IMPLEMENTED | unchanged |
| WEB5 | **CURRENT / IN_PROGRESS** | package and publication gates remain |
| P5 / M6-ANIM1 | **IN_PROGRESS** | historical status carried forward |

## Carried evidence

- v0.40 visual bounded PASS: human-reported glyph acceptance.
- Eleven glyph uploads reached RECEIVED/PUBLISHED/SAVED acknowledgements.
- Human-reported cold-power PASS restored the final saved `?` after full power loss,
  mobile battery power, RESET, and SWING. This remains human-reported evidence.
- Flash-save timing limitation: approximately 86 skipped 1 ms display slots per
  save were observed in the v0.40 trace. It is not claimed fixed.

## v0.42 gate status

- Documentation and MIT scope: prepared for review.
- PixelMplus license text: copied byte-for-byte from the approved checkout.
- JIS mapping: separate notices identified; redistribution remains REVIEW_REQUIRED.
- Zephyr/NCS dependency audit: concise local evidence prepared; unknown obligations
  remain REVIEW_REQUIRED.
- Manifest/package: generated and dry-run verified offline.
- Host and target: results recorded in `out/web5_v042_20261203/`.
- Hardware flashing and public publication: NOT PERFORMED.

Requirements v0.8 and Document Control v0.6 are unchanged. Historical OPEN and
WAIT items, including H center-gap OPEN, FACE-c WAIT, CG-GAP-c2 not implemented,
and unfinished VRES13-c2-c/c2-d, remain preserved.
