# Sprint 027 (P13-S4) — Core cameras and UI

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S4 |
| Branch / base commit | `master` (closed record; final base recorded in Phase 13/ledger) |
| Started / closed | — / closed (recorded in Phase 13 page) |
| Build number(s) | sample builds; driver/library as recorded in the Phase 13 evidence |
| Tasks | **closed — 10/10 ported** |

## Status

**Closed.** All 10 core camera/UI samples are ported and device-validated using the sample-local pad/nub
remap layer established by P13-S3. Evidence is in `/home/psp/evidence/p13-core11/`; the ledger rows record
`ported — S4`. No platform/library input changes or `examples/` edits were made.

## Ported samples

- `core_2d_camera`
- `core_2d_camera_platformer`
- `core_2d_camera_mouse_zoom`
- `core_3d_camera_first_person`
- `core_3d_camera_fps`
- `core_3d_camera_free`
- `core_3d_picking`
- `core_directory_files` (`LoadDirectoryFiles` on a PSP path)
- `core_screen_recording` (`LoadImageFromScreen` + GIF write to the chosen output path)
- `core_world_screen` (3D camera and world→screen projection)

## Result and evidence

- Every listed sample renders and its interaction is exercised on the device through the sample-local
  pad/nub mapping; each has a build marker, boot log, `DONE` line and two identical captures in
  `/home/psp/evidence/p13-core11/`.
- `core_directory_files` lists a real PSP directory; `core_screen_recording` writes a readable GIF (output
  path recorded in sprint/phase notes).
- `core_world_screen` validates the 3D camera/projection path before Phase 10's render-target work.
- `core_3d_camera_mode` (P13-S1) remains the camera control reference for this wave.

## Exit criteria

- [x] every listed sample renders and its interaction is exercised on the device
- [x] `core_directory_files` lists a real PSP directory
- [x] `core_screen_recording` produces a readable GIF (or has a recorded output-path limitation)
- [x] each sample has a build marker, boot log, `DONE` line and two identical captures
- [x] findings written back to [Phase 13](../phases/13-samples-porting/index.md)
- [x] no file under `examples/` modified

## Follow-ups

- Later camera/input-dependent waves reuse this sprint's remap pattern; remaining input testbeds are in
  P13-S6 (029) and the [sample ledger](../phases/13-samples-porting/ledger.md).
- No placeholder work remains for this sprint; do not renumber or reuse its ID.
