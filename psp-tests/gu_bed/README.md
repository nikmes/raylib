# gu_bed — raw-GU measurement bed (P10-S40)

No raylib. One `sceGu` draw list per sample, timed with a sync inside the timing, so CPU list build and
GE execution are separate numbers. Every arm of the sprint lives in one table; one run prints every row
and writes `host0:/gu_bed.csv`.

## Rules

- **Serial replay only.** Build with `GU_SEND`, `sceGeListEnqueue`, `sceGeListSync(DONE)`. A number taken
  without the sync is a queue submission, not GE time.
- **CPU and GE are separate.** `cpu_p50` is `sceGuFinish` duration; `ge_p50` is the sync. Never add them.
- **The first and last arm are the same control.** If they differ beyond the spread, the session drifted
  and the block is invalid. Same-day sessions are compared, not days.
- **80 samples per arm** (2 blocks × 40). `ge_p50` is the median of the run, `ge_min` the floor.
- **Pixels decide parity, timings decide speed.** `nonbg` proves the arm rendered something (a blank arm
  with a matching hash is not a parity result); `diff` is the max channel delta against the pair's
  reference. `0` is required for a parity claim.
- **s8 positions need `q8()`'s clamp**: the GE divides by 128, so `x = +4` would be 128.
- **The palette/format arms live in `psp-tests/gu_tex_probe`, not here** — this bed draws an untextured
  lit height field. `normal8_gu` remains the 28-vs-20-byte self-test probe with its own capture path.

## Arms

| arm | purpose |
|---|---|
| `n32f_s16_28_z10` | 108's self-test reference (f32 normals, 28 B) |
| `n8_s16_20_z10` | the adopted 20-byte vertex; first control |
| `s16_20_z20`, `s16_20_z40` | position-extent references |
| `s8pos_16_z20`, `s8pos_16_z40` | 085 T2's candidate: two 8-bit fields in one vertex — renders nothing |
| `s8pos_n32f_24_z20`, `s8pos_n32f_24_z40` | the only s8-position layout that renders |
| `draws_1`, `indexed_shared`, `list_local` | T3/T5 arms |
| `control_last` | same as `n8_s16_20_z10`, last |

## Run

```sh
cd psp-tests/gu_bed && make PLATFORM=PLATFORM_PSP
# Lane A, PSPLink up:
( printf './gu_bed.prx\n'; sleep 40 ) | pspsh -p 11000
```

Output: one `arm=...` line per arm, one `diff <pair>=<n>` per comparison, a `RATIO` line, and
`host0:/gu_bed.csv` with `arm,n,ge_p50,ge_min,ge_mean,cpu_p50,hash,nonbg,diff`.

## Reference numbers

PSP-1000, driver `b45`, 2026-12-08: self-test 1,553 / 1,241 µs (ratio 0.799), s8pos_16 blank,
s8pos_n32f 1,396 µs (+13 %), indexed 3,925 µs (3.16×), list_local 1,261 GE / 2,525 CPU,
control 1,241 both ends. See `docs/psp/sprints/114-phase10-raw-gu-revalidation.md` §8.
