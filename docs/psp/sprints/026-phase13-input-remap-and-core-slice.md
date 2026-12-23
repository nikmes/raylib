# Sprint 026 (P13-S3) — Input remap and core input slice

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S3 |
| Branch / base commit | `master` (closed record; final base recorded in Phase 13/ledger) |
| Started / closed | — / closed (recorded in Phase 13 page) |
| Build number(s) | sample builds; driver/library as recorded in the Phase 13 evidence |
| Tasks | **closed — 10/10 ported** |

## Status

**Closed.** All 10 core input/slice samples are ported and device-validated using the shared sample-local
pad/nub remap layer. Evidence is in `/home/psp/evidence/p13-possible/` and
`/home/psp/evidence/p13-core11/`; the ledger rows record `ported — S3`. No platform/library input changes or
`examples/` edits were made.

## Ported samples

- `core_input_gamepad` (480×272 primitive layout; P8-S1 `GetGamepadName()` path)
- `core_input_actions`
- `core_basic_screen_manager`
- `core_compute_hash`
- `core_custom_frame_control`
- `core_random_sequence`
- `core_scissor_test`
- `core_storage_values`
- `core_text_file_loading`
- `core_delta_time`

## Result and evidence

- Every listed sample renders and its interaction is exercised on the device through the sample-local
  pad/nub layer (pad→keyboard/key mapping, nub→mouse as needed by the sample).
- Each ported sample has a build marker, boot log, `DONE` line and two identical captures in the evidence
  directories above.
- The sample-local remap pattern is the baseline reused by later input-dependent waves (P13-S4/S5/S6/S9/S10/S11).
- The `G1` mapping decision and residual caret/testbeds remain recorded in Phase 13; no library-level input
  rewrite is part of this sprint.

## Exit criteria

- [x] every listed sample renders and its interaction is exercised on the device
- [x] each sample has a build marker, boot log, `DONE` line and two identical captures
- [x] the remap pattern is recorded in Phase 13/sprint notes
- [x] findings written back to [Phase 13](../phases/13-samples-porting/index.md)
- [x] no file under `examples/` modified

## Follow-ups

- Remaining keyboard/mouse testbeds and input exercises are tracked in P13-S6 (029) and the
  [sample ledger](../phases/13-samples-porting/ledger.md).
- No placeholder work remains for this sprint; do not renumber or reuse its ID.
