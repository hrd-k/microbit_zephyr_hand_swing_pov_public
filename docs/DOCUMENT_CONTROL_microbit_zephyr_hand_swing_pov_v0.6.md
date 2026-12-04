# micro:bit + Zephyr RTOS Hand-Swing POV Document Control

- Document: `DOCUMENT_CONTROL_microbit_zephyr_hand_swing_pov_v0.6.md`
- Revision: v0.6
- Effective date: upon first human-reviewed commit/tag of this revision
- Status: **CURRENT DOCUMENT CONTROL after human-reviewed commit/tag**
- Factual source baseline: commit `c4de509779d94068e7228019f944d960f6db5deb`

## 1. Authority and current planning set

A human-reviewed Git commit/tag is the authoritative source. The files uploaded
manually to ChatGPT Project knowledge are reference copies only. They may lag
Git and never override the committed repository. After pushing an accepted
revision, the user manually uploads the current ROADMAP/MILESTONES pair plus
the current authority/index files to Project knowledge.

The current set established by v0.6 is:

- normative baseline: `docs/REQUIREMENTS_microbit_zephyr_hand_swing_pov_v0.5.md`;
- current roadmap: `docs/ROADMAP_microbit_zephyr_hand_swing_pov_v0.6.md`;
- current milestones: `docs/MILESTONES_microbit_zephyr_hand_swing_pov_v0.6.md`;
- current governance: `docs/DOCUMENT_CONTROL_microbit_zephyr_hand_swing_pov_v0.6.md`; and
- stable-name pointer: `docs/PLANNING_INDEX.md`.

`PLANNING_INDEX.md` must be read first in future Codex planning work. It is a
pointer only, not a substitute for the versioned documents or Git authority.

## 2. Explicit supersession of v0.5 update policy

DOCUMENT_CONTROL v0.5 permitted ordinary in-place updates to active v0.5
milestones and required a revision bump only for a meaningful architecture,
scope, or normative-requirement transition. **That policy is explicitly
superseded.** From v0.6 onward, every accepted ROADMAP or MILESTONES update
creates the next numbered revision of **both** documents. Previously committed
planning revisions are immutable and shall never be overwritten.

## 3. Revision and freeze rules

1. Git-reviewed commit/tag is authoritative.
2. Project-knowledge uploads are manually synchronized reference copies only.
3. Never overwrite a previously committed planning revision.
4. Every accepted ROADMAP or MILESTONES update creates the next revision of
   both documents.
5. ROADMAP and MILESTONES revision numbers remain aligned.
6. If only one has substantive changes, carry the other forward with an
   explicit no-change note.
7. A revision freezes after its human-reviewed commit/tag.
8. Iterative edits before the first commit of a new revision do not require
   further revision numbers.
9. Revision ordering is numeric: v0.6, v0.7, v0.8, v0.9, v0.10, and onward.
10. `PLANNING_INDEX.md` is a stable-name pointer only and may be updated to
    point at the newly frozen set.
11. Read `PLANNING_INDEX.md` first in future Codex work.
12. REQUIREMENTS may retain its own stable revision when normative intent has
    not changed.
13. Revise DOCUMENT_CONTROL when governance changes; do not revise it merely
    for every status-only planning update if its rules remain current.
14. Preserve historical planning documents, frozen designs, handovers, and
    experiment evidence.
15. The human performs all commits, tags, and pushes.
16. After push, the user uploads the current planning pair and authority/index
    files to ChatGPT Project knowledge.

## 4. Document roles

| Family | Role |
|---|---|
| REQUIREMENTS | Stable normative product requirements; may remain at its own revision |
| ROADMAP | High-level execution sequence, dependencies, and planned work |
| MILESTONES | Detailed status, gates, OPEN/WAIT items, CURRENT/NEXT, and carried evidence |
| DOCUMENT_CONTROL | Authority, revision governance, lineage, and synchronization rules |
| PLANNING_INDEX | Stable pointer to the current versioned set and baseline/savepoint identity |
| `docs/experiments/` and frozen designs | Preserved design/evidence records; not overall CURRENT/NEXT authority |
| Git commits/tags | Immutable authoritative review/savepoint identity |
| ChatGPT Project knowledge | Manually uploaded convenience copies; non-authoritative |

## 5. v0.6 baseline and savepoint

The factual input status is Git commit
`c4de509779d94068e7228019f944d960f6db5deb`. At that baseline, Shadow is
**PASS / CLOSED**, CG-GAP-c1 is **DESIGN FROZEN**, and CG-GAP-c2 runtime
geometry auto-tap implementation is formal **CURRENT / NEXT / NOT
IMPLEMENTED**. H center-gap remains **OPEN** and FACE-c remains **WAIT**.

The first human-reviewed commit/tag containing the four v0.6 planning/index
files is the planned v0.6 savepoint. Its commit hash and tag do not exist at
draft time and must not be invented; the human records them in Git and then
updates the reference copies as needed without rewriting the frozen revision.

## 6. Update workflow

1. Read `PLANNING_INDEX.md`, then all files it identifies.
2. Verify the authoritative Git commit/tag and inspect newer repository
   evidence; do not rely on an older Project-knowledge upload.
3. Create the next ROADMAP and MILESTONES filenames together and carry forward
   complete relevant history. Mark an unchanged partner explicitly.
4. Iterate within those uncommitted new-revision files until human review is
   accepted.
5. The human commits and tags the revision, freezing it, and pushes it.
6. Update the stable index for the accepted set as part of the reviewed
   savepoint or a clearly reviewed pointer update.
7. After push, manually upload the current planning pair, DOCUMENT_CONTROL,
   and PLANNING_INDEX to ChatGPT Project knowledge.

Historical files and evidence remain in place. Normative requirements change
only through an explicit REQUIREMENTS revision; parallel VRES13 evidence does
not silently revise the nine-row REQUIREMENTS v0.5 baseline.
