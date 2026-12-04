# Planning Index

Read this file first for planning/status work. It is a stable-name pointer only;
the identified versioned documents and their human-reviewed Git commit/tag are
authoritative.

## Current planning set

| Role | Current file | Status |
|---|---|---|
| Normative requirements baseline | `docs/REQUIREMENTS_microbit_zephyr_hand_swing_pov_v0.8.md` | Candidate durable save/restore extension; effective only after Human-reviewed commit/tag; preserves Power ON -> RESET -> Swing |
| Roadmap | `docs/ROADMAP_microbit_zephyr_hand_swing_pov_v0.42.md` | Current WEB5 public-package candidate; IN_PROGRESS |
| Milestones | `docs/MILESTONES_microbit_zephyr_hand_swing_pov_v0.42.md` | Current WEB5 candidate; package prepared, human gates open |
| Document control | `docs/DOCUMENT_CONTROL_microbit_zephyr_hand_swing_pov_v0.6.md` | Current governance |

The v0.42 rows above supersede the older v0.41, v0.40, v0.39, and v0.38 CURRENT
wording retained below as historical evidence context. WEB5 remains
**CURRENT / IN_PROGRESS**. The v0.40 Host, Target, Glyph and Capacity runners
passed, and human-reported v0.40 glyph visual and cold-power evidence is now
recorded in the v0.41 milestones. Public release gates remain open; no public
release is claimed.

The exact canonical two-frame Dynamic FACE feature remains **BOUNDED PASS /
CLOSED**, applying the v0.18 evidence-audit verdict. WEB1 remains
**HUMAN_BROWSER_PASS_REPORTED** and WEB2 remains **BOUNDED HUMAN
HARDWARE/OPTICAL PASS / CLOSED** for its tested single-bitmap scope. The v0.34
external controller, Host and Target replacement gates passed, and Human
evidence from the exact production HEX closes WEB3 as **BOUNDED HUMAN
HARDWARE/OPTICAL PASS / CLOSED** only for the tested scope recorded in the
v0.35 closeout report. The production target is `bbc_microbit_v2`; the exact
HEX SHA-256 is
`f24b938b4249075500ea24a7cf04ee2d224989aff477399b6cac8c734f6180ac`.

WEB4 text scrolling is **DEFERRED / NOT IMPLEMENTED / NOT REQUIRED FOR INITIAL
RELEASE**. It is neither CLOSED nor PASS and remains an optional future
extension because participants can draw letters and symbols with the existing
bitmap editor. Formal **CURRENT / NEXT** is the historical **WEB5 integrated
release** milestone. Its first beginner-first usability candidate is
implemented and remains **CURRENT / IN_PROGRESS** pending Human browser and
hardware checks, while preserving editor, animation, protocol and Web Serial
capabilities. Later
gates are browser/workshop acceptance, public source/firmware and reproducible
build/flash preparation, GitHub Release preparation, and note publication. No
public release is claimed. P5 and M6-ANIM1 remain **IN_PROGRESS**.

The bounded
same-board stationary OFF/ON comparison is complete. WEB1 is
**HUMAN_BROWSER_PASS_REPORTED**. Human v0.25 evidence proves stationary FRAME
receipt, bootstrap/compiler/staging, one matching publication, certified
ACTIVE and brief visible nonzero output. Later v0.29 evidence establishes
sustained display, STOP darkness, RESUME without RESET and repeated bounded
recovery. Production tracing found
WEB2 lacked the certified retained-content replay used by exact Dynamic FACE.
The correction uses that existing monotonic two-slot replay transaction and
retains every qualified-blank, full-cycle and ACTIVE certification gate.
New v0.26 Human evidence proves MCU admission and exact first compile/stage,
but no initial publication or LED output. It does not prove a target crash,
reset, read-loop survival, or that v0.26 introduced UART silence. Browser
lifecycle errors were not necessarily retained by downloaded traces; v0.27
corrects that confirmed source/test defect and adds bounded RX-idle plus
low-priority target health records. No firmware root cause was reproduced, so
publication behavior is unchanged. New same-board evidence records v0.26 UART
continuity over 30 seconds and v0.27 silence near the Health first wake; both
are **HW OBSERVED**, while the Health root cause remains **NOT CONFIRMED**.
The v0.28 source-tree A/B switch fully removes the Health first-wake path when
OFF and enables corrected bounded diagnostics when ON. Native/JS and both real
WEB2 target builds pass. Human stationary evidence records more than 30 seconds
of OFF UART continuity and more than 40 seconds of ON UART continuity with 8
periodic Health reports. The precise v0.27 root cause remains **NOT
CONFIRMED**; later symptom resolution does not prove stack overflow, deadlock
or UART-driver failure.
Dynamic FACE Host remains
**BOUNDED_HOST_PASS**, Target-T2 is **PASS / CLOSED**, and HW1-S1 Hardware
Smoke is **BOUNDED PASS / CLOSED**. Dynamic FACE Human Optical is committed
and tagged at BASE and is **BOUNDED PASS / CLOSED** on the exact retained
firmware. FRAME OPT-b and ASYM OPT-b remain **BOUNDED PASS / CLOSED**. The
DENSE Host screen passed, ROBOT_FACE was selected, its
Target build passed, and its three independent hardware trials plus exact
`BOTH_GOOD` Human confirmation support **ROBOT_FACE REPEATABILITY BOUNDED PASS
/ CLOSED**. FRAME, ASYM and ROBOT_FACE together support **REPRESENTATIVE STATIC
ACCEPTANCE BOUNDED PASS / CLOSED**.

The v0.30 factual firmware/source baseline is
`76f00510fb1457b9830f12be281c934efb19bb2f`. Human v0.28 Health ON evidence
now exceeds 100 stationary seconds with normal progress and `fault=0`.
Independent Web Serial and Tera Term tests both received the FRAME and then
observed UART silence; Tera Term ended with a lone `#` whose source is not
confirmed. Source/target-object inspection confirms inadequate baseline WEB2
stack margin on the first post-receipt diagnostic path, but the precise
hardware root cause remains **ROOT_CAUSE_NOT_CONFIRMED**. The bounded v0.29
candidate retains phase counters and replaces that detailed variadic record
without changing protocol or publication behavior. Its HEX SHA-256 is
`178933d82623736df0bc0f882f6b0d02fd83d5477caa563bb243be983f1b93ed`.
Human v0.29 hardware evidence records continuing PIPE/RX_STATS/ACTIVE/HEALTH,
certified Atomic Publication and ACTIVE/nonzero output, multiple qualified
recoveries, and naked-eye sustained FRAME/ROBOT_FACE display, STOP darkness
and RESUME without RESET. Independent Web Serial sequence 5 proves a fresh
FRAME was accepted and published apart from retained Tera Term content. ACKs
are protocol evidence, not optical proof. HELLO preserves pending content and
can therefore cause BUSY; RESET before a fresh Web app session when a prior
Tera Term FRAME may remain pending.
The Health OFF/ON candidate HEX
SHA-256 values are respectively
`b901f3febef627cadbcd2f01cc29fee3f985e0f5119990f361d7343f7df24dd4` and
`19f24628d744d8a8931de6055ec4f53df80064509f476cc3f4f5a3b7576f9b41`.
The retained bounded-feature evidence baseline is
`02b66a98e58ce8593d3d95c2ccc163d17d847bb8`, tagged
`pov_save_M6_VRES13_P5_dynamic_face_bounded_optical_pass_v0_17_2026-11-28`.
The HW1-S1 controller stack is
4096 bytes; the retained run reports 2472 bytes used and 1,624 bytes headroom.
Its exact HEX SHA-256 is
`e42e1bb7ca1138514a75aea0bd3aeca03625daf685426b0b0a04d41af0a6506e`.
The exact ROBOT_FACE static HEX SHA-256
is `ea1e4d7cef70b677aa3aea8bc1ee7f5d05f29cb5a14c38ec406e2aeacf6f8f2a`.
The bounded configuration retains exact canonical 13x16 FRAME/ROBOT_FACE
order, `HOLD_FULL_CYCLES=4`, MID-- `gain_q30=28811516`, centered q1408
geometry, Q16 phase offset `57344`, the 85-event-per-direction ceiling and the
1 ms display slot. ROBOT_FACE has a 117-Q15 minimum gap and all three captures
record nonzero `begin_not_ready`; neither complete intermediate-event
presentation nor machine-measured optical fidelity is claimed. FRAME and
ROBOT_FACE are symmetric content. No visible mirror problem was reported, but
no independent dynamic asymmetric-pattern mirror-polarity proof is claimed.
WEB1 editor format tooling and a default-OFF WEB2 interrupt-driven deferred
single-bitmap transport/build candidate, publication correction and UART
monitor are implemented. WEB2 bounded sustained/recovery hardware and Human
optical acceptance is closed for tested FRAME and ROBOT_FACE single-bitmap
behavior. WEB3 general multiframe animation is bounded closed only for its
recorded tested scope. Text scrolling and geometry adaptation are not
implemented; universal optics, arbitrary-bitmap optical acceptance and
all-motion-envelope acceptance are not claimed.

The accepted procedure remains POWER ON -> RESET -> SWING -> DISPLAY ->
STOP/PHYSICAL DARK -> RESUME WITHOUT RESET. No further routine power-cycle
trials are required for unchanged bitmap-only content. Future bitmap-only
changes normally require Host evidence plus one bounded hardware smoke;
additional repetitions are for failure, safety/architecture change or explicit
release requirements. P5 and M6-ANIM1 remain **IN_PROGRESS**; M5f remains **NOT
YET PASS**; H center-gap is **OPEN**; CG-GAP-c2 is not implemented; FACE-c is
**WAIT**; and historical VRES13-c2-c and c2-d remain unfinished. All historical
**OPEN** and **WAIT** items remain unchanged. No universal optical PASS,
arbitrary-bitmap optical PASS, all-motion-envelope PASS, or every-event optical
PASS is claimed.

## Git authority and synchronization

- Factual completed PROD-b2 savepoint:
  `35ed20bd252feab434411233575ced0f6c91b9e8`.
- Verified completed savepoint tag:
  `pov_save_M6_VRES13_PRODb2_ownership_host_pass_2026-10-27`.
- Factual PROD-b3 build-candidate savepoint:
  `e931ef65e0a515b949394fc3dfe5328e0f9f90ef`, tagged
  `pov_save_M6_VRES13_PRODb3_resource_stack_build_candidate_2026-10-30`.
- Factual P5-OPT-b savepoint:
  `c1f77cb5305bad0bf3d7cd3eb997146c800c026d`, tagged
  `pov_save_M6_VRES13_P5_OPT_b_reset_start_FRAME_repro_closed_2026-11-18`.
- Factual ASYM OPT-b review savepoint:
  `c5606027f71b1f496a89b398a1037744475d8d0f`, tagged
  `pov_save_M6_VRES13_P5_ASYM_OPTb_3trial_reviewed_2026-11-20`.
- Factual ROBOT_FACE three-trial review baseline:
  `9fa0febaaffd5f83d50a889f95d56517e2925fdf`.
- Factual HW1-S1 source/savepoint baseline:
  `153c55f17e6145103f81fcb6cba4f8345991857f`, tagged
  `pov_save_M6_VRES13_P5_HW1_stack4096_host_build_pass_retest_wait_2026-11-28`.
- No v0.19 planning savepoint commit or tag is asserted or fabricated here;
  the human savepoint workflow remains governed by DOCUMENT_CONTROL v0.6.
- The committed/tagged Git repository is the source of truth.
- ChatGPT Project knowledge files are manually uploaded reference copies only
  and may lag Git.
- The human performs commits, tags, and pushes, then uploads the current
  planning pair and authority/index files to Project knowledge.

Previously committed revisioned planning files and historical experiment/design
evidence remain immutable. Follow DOCUMENT_CONTROL v0.6 for the paired
ROADMAP/MILESTONES revision-per-accepted-update policy.
