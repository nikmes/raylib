# Phase 12 — Release gate

| | |
|---|---|
| State | **done** — P12-S1 (161) measured all four configurations, P12-S2 (162) reviewed the matrix, wrote the [release report](report.md), evaluated every gate and answered the decision: the project finishes at configuration 4 (native GU) |
| Depends on | every previous phase, including the build and config flags chosen in Phase 11, or a documented reason why one was skipped |
| Exit criterion | four configurations measured on the same console, one report, and a decision about whether anything still needs the direct-GU path |

## What this phase is about

Proving the stack, not assembling it. Four configurations, same console, same workload, same clocks:

1. shipped pspGL + unbatched raylib (the baseline from phase 1)
2. upgraded pspGL + unbatched raylib (phase 3)
3. upgraded pspGL + the PSP batcher (phase 4)
4. native GU backend (phase 5 and later)

That ordering is the whole point: it separates the library's contribution from ours, so a regression can be
attributed instead of argued about. Compiler, linker and raylib config flags are held identical across all four
configurations and printed with the report; [Phase 11](../11-general-optimisation.md) chose them, this phase only
proves them on the release workload.

## Tasks

- [x] Run all four with the phase 2 counters and the same fixed workloads
- [x] Report frame-time percentiles, not averages
- [x] Report logical objects versus actual submissions per configuration
- [x] Report GE waits, command-list utilisation, texture binds and uploads
- [x] Report memory: heap, VRAM high-water, largest block
- [x] Archive screenshots with build numbers for every configuration
- [x] Check input and audio do not appear in the frame profile
- [x] Write the report into this site, not into a chat log

## Release gates

- [x] no correctness regression in the five samples (C4 exact on all recorded native hashes; C3 byte-identical on 2D; unbatched text-pixel and pspGL-vs-native 3D differences recorded)
- [x] no hidden unconditional `glFinish`-class wait in a steady frame
- [x] same-texture 2D workloads show submissions collapsing from object count to state runs (1003 → 2 pspGL-batched / 3 native)
- [x] frame-time variance no worse than the baseline (r1/r2 ≤0.007 %, vs 0.1 % floor)
- [x] every new configuration switch documented, including how to turn it off

## What this phase decides

Whether the project is finished at configuration 4, or whether specific workloads still need something the
generic path cannot give them. That answer comes from the table, not from preference — and if the table says
pspGL plus a batcher is within a few percent, then the native backend is a maintenance cost that has to justify
itself.

**Answered in the [release report](report.md): the project finishes at configuration 4 (native GU).**
On the fixed 1000-sprite bunnymark workload (vsync 0) native CPU work is **3.20 ms** per frame against
**6.33 ms** for upgraded pspGL + batcher (2.0×), **35.39 ms** for upgraded pspGL unbatched and **56.95 ms**
for shipped pspGL unbatched. At 60 fps both batched arms hold 16.683 ms, leaving ~13.5 ms headroom on
native vs ~10.4 ms on pspGL + batcher; both collapse 1003 primitives to 2–3 submissions and 2 binds per
frame, and C3's 2D pixels are byte-identical to native. No workload needs the direct-GU path beyond what
native already supplies; pspGL + batcher is not within a few percent, so the native backend's maintenance
cost is justified. Documented gaps: no pspGL VRAM counters, C1 has no GE-wait export, C2/C3 waits are from
a profiling-only build, the GL control archive needs a five-symbol pspgu-hook shim, and cubicmap's 3D
output differs between pspGL and native (2D overlay exact). Raw evidence in `/home/psp/evidence/p12s1/`.
Follow-up `98a32fd50`: the five hooks are guarded (GL control links without the shim); the Phase 2 harness
adds upload counters and pspGL runtime stats/VRAM via `glGetStatisticsuivPSP` + `__pspgl_vidmem_avail`
(`PSPGLSTATS`); native gates re-verified exact (`bc08fe61…` native library); evidence
`/home/psp/evidence/p12opt/`. Documentation updated, including the repository shim notes, for traceability.

## Sprints and features

| sprint | scope | state |
|---|---|---|
| [P12-S1 — 161 — Four-configuration release gate harness and measurements](../../sprints/161-phase12-release-gate-harness.md) | reconstruct/identify the four configurations under frozen compiler/linker/config flags; comparable Phase 2 counters; percentiles, submissions, GE waits, memory, captures and correctness gates | **done** — evidence `/home/psp/evidence/p12s1/` |
| [P12-S2 — 162 — Release report, gate evaluation and decision](../../sprints/162-phase12-release-report.md) | publish the report on the site, evaluate every release gate with evidence, record the native-GU vs pspGL+batcher decision and close the phase | **done** — [release report](report.md); `/home/psp/evidence/p12s2/` |

Use the [sprint template](../../templates/sprint.md) for further work.
