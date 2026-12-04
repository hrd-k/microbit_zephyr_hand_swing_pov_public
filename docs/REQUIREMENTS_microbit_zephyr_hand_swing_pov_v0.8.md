# micro:bit + Zephyr RTOS Hand-Swing POV Requirements

- Revision: v0.8
- Date: 2026-12-01
- Status: **CANDIDATE; EFFECTIVE ONLY AFTER HUMAN REVIEWED COMMIT/TAG**
- Predecessor: v0.7 (all requirements carried forward unless explicitly extended below)

## Durable accepted content

The product shall durably retain the latest completely accepted and published
WEB2/WEB3 content: one through four exact 16x13 frames and the WEB3 HOLD value.
Receipt is not publication and publication is not durable completion. A
separate `ACK,SAVED` shall be sent only after the matching published identity
has been committed and verified by the storage implementation. The UI shall
not advise power removal before SAVED.

The record shall contain magic/version, generation, geometry, frame count,
HOLD, exact frame data, CRC and a final commit marker. Empty, incomplete,
corrupt, unsupported-version, wrong-geometry and otherwise invalid records
shall fail closed. If two generations exist, the newest valid generation is
used; a damaged newest generation may fall back to the older valid generation.
No invalid record may mutate ACTIVE content.

Restore shall enter RAM first, then use the normal Production compiler and
atomic publication path only after sensor synchronization. Flash erase/write,
validation and compilation shall not occur in the 1 ms display or 200 Hz
sensor paths. Writes occur once per newly matching published upload, never on
frame advance, STOP or RESUME.

## Standard procedure

The v0.7 procedure remains normative: **Power ON -> RESET -> Swing**. After a
new upload, the operator waits for SAVED, powers fully off, reconnects the
mobile battery, presses RESET once, then swings. RESET-free cold boot is not a
requirement.

Power-cycle retention and retention across firmware reflashing are distinct.
The latter is not guaranteed because a programmer or mass erase may erase the
storage partition. Storage failure or invalid content leaves the device dark
and waiting for valid transfer. Hardware cold-power acceptance is NOT YET RUN.
