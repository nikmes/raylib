# Sprint 124 (P10-S49) — N3: native textures, render-to-texture and the showcase gate

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S49 |
| Branch / base commit | `master` @ `bbfb91c59`; driver pspgu `b51` (no driver change expected) |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | library only: `RLPSP_NATIVE=1` stays opt-in; no default change |
| Tasks | 0/7 |

## 0. Handover

**Why this sprint.** N1 (sprint 122) put 2D on the driver; N2 (sprint 123) put the merged and
per-object 3D paths on it and closed with every `scene_3d` arm byte-identical, 284/613 intact and the
per-DrawMesh call **3.2 % faster** than the GL control after the matrix-readback cache. The remaining
parity gap is the texture surface the current gates do not exercise: render-to-texture, the cooked
loader, the format policy and the showcase checksum. Without them N4 cannot decide adoption on a complete
gate set.

**What the audit found — the FBO path already exists in the driver.** `tools/pspgu/gl_fbo.c` implements
framebuffers, renderbuffers, attachment and completeness: one colour texture and one depth renderbuffer,
with `glBindFramebuffer` redirecting the draw buffer to the texture's VRAM and restoring the rotating
screen target on `0` (`gl_fbo.c:124-230`). Those entry points are renamed to `pspguNative*` in the native
archive like every other GL name.

What is missing is the **native caller**. rlgl's GL11 FBO block (`src/rlgl.h:4137-4290`) is compiled out
under `RLPSP_NATIVE`, and `platforms/rl_native.c` replaces it with stubs:

| Function | Native state today | Line |
|---|---|---|
| `rlLoadFramebuffer`, `rlFramebufferAttach`, `rlFramebufferComplete`, `rlUnloadFramebuffer` | stubs / `false` / no-op | `rl_native.c:540-544` |
| `rlEnableFramebuffer`, `rlDisableFramebuffer`, `rlGetActiveFramebuffer` | no-op / always `0` | `:463-465` |
| `rlLoadTextureDepth` | returns 0 | `:272` |
| `rlReadScreenPixels`, `rlReadTexturePixels` | warn and return `NULL` | `:219-229` |
| `rlGenTextureMipmaps` | sets 1, no-op | `:213` |

**What already works through the driver.** `rlLoadTexture`, `rlUpdateTexture`, `rlUnloadTexture` and
`rlTextureParameters` are native bodies over the driver's texture table. `PSP_SetTextureFormat` and
`PSP_LoadTextureCooked` call the driver directly (`rcore_psp.c`), so cooked and format-policy parity need
gates, not new code. `PSP_FramebufferHash()` is a driver-level symbol (not a `gl*` name), so the showcase
checksum is available on the native build as long as the scene renders.

**The gates that exist.** `psp-tests/rtt_probe` has `MODE=direct|rtt|readback|depth|churn|size`;
`MODE=readback` calls `glReadPixels` directly (`rtt_probe/main.c:142`), which the native build has no name
for. `psp-tests/cooked_probe` prints a hash, a non-black count and a colour-spread diff for
`host0:/cook7.psptck`. `psp_showcase` prints `FBHASH` from `PSP_FramebufferHash()` at frames 60/120/240
(`psp_showcase/main.c:221`), with `86b1e3c2 / c4b13eb4 / 670d502c` recorded for b48/b50 in sprint 119.

**Read before acting.** `docs/psp/rl-native-backend.md` (N3 row), `platforms/rl_native.c`,
`src/rlgl.h:4130-4300`, `tools/pspgu/gl_fbo.c`, `tools/pspgu/gl_texture.c` (render target and residency),
`psp-tests/rtt_probe/main.c`, `psp-tests/cooked_probe/main.c`,
`psp-tests/samples/psp/psp_showcase/main.c`.

**Hard rules.**

- **The GL build stays the control.** Every arm runs on both builds; parity is the acceptance.
- **No default change.** `RLPSP_NATIVE` stays opt-in; N4 decides adoption.
- **Zero `gl*` entry points**, still. New driver names the native path uses are `pspguNative*` or
  `pspgu*`; a `gl*` symbol fails the audit.
- **No texture-format or residency policy change.** N3 proves parity for the existing policy; it does not
  choose new formats or a new eviction rule.
- **One renderer.** The native path calls the driver's FBO and texture internals; it does not grow a
  second FBO implementation.
- **Pixels do not move.** RTT mode pairs, cooked hashes, showcase FBHASH and 284/613.

## 1. Objective

Make the native backend render to textures, read the result back, load the cooked path and pass the
showcase checksum exactly as the GL build does, with the FBO surface routed through the driver's existing
implementation and the full parity set recorded for N4.

## 2. Scope

**In:** the native `rl*` FBO wrappers and active-FBO tracker; depth renderbuffers; the RTT probe modes
`direct`, `rtt`, `depth`, `churn`, `size` and `readback`; screen-pixel readback; cooked and format-policy
parity; the showcase `FBHASH` gate; gates and numbers. `rtt_probe`, `cooked_probe`, `texture_pattern` and
`psp_showcase` each gain a `NATIVE=1` Makefile arm like `scene_3d`'s.

**Out:** new texture formats or a new residency policy (N4's input, not this sprint), GPU mipmap
generation (unsupported on GL11 in both builds and left as the same warning), cubemaps (the GL11 path is
a no-op), the batch API, and default adoption.

## 3. Preconditions

- Clean worktree at `bbfb91c59`; both builds compile; the 3D and 2D gates pass.
- A lane is free and held for the run; record the lane, the console and the driver content hash.
- `host0:/cook7.psptck` exists on the lane root (generated by `tools/psp-texcook.py` if absent).
- GL reference captures and logs for `rtt_probe` modes, `cooked_probe` and `psp_showcase` are taken in T0.

## 3b. Realignment (2026-12-14)

- N2 closed with a small per-call win and parity; the native backend is no longer a performance
  question, so N3 is judged on **gate coverage**, not speed.
- The driver's FBO implementation is already gate-proven on the GL build; N3 is a native caller, not a
  renderer change. If a driver gap appears, it goes through `pspgu-build.sh`, the version string and the
  full gate set, and is recorded as such.
- `rlGetActiveFramebuffer` currently returns `0`; `EndMode2D` uses it to decide whether to apply the
  screen scale, so the tracker is a correctness requirement, not bookkeeping.

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T0 | **Control numbers.** GL build: `rtt_probe` `direct`, `rtt`, `readback`, `depth`, `churn`, `size` captures and logs; `cooked_probe` hash/nonblack/diff; `texture_pattern` 8888/5650 arms; `psp_showcase` FBHASH at 60/120/240; 284/613 | M | — | every arm captured and archived; the numbers the native arms must match | §6 row 0 |
| T1 | **Native FBO surface.** Implement `rlLoadFramebuffer`, `rlFramebufferAttach`, `rlFramebufferComplete`, `rlEnableFramebuffer`, `rlDisableFramebuffer`, `rlUnloadFramebuffer`, `rlGetActiveFramebuffer` and `rlLoadTextureDepth` over the renamed `pspguNative*` entries; track the bound FBO; declare the driver subset in `pspgu_native.h` | M | T0 | `rtt_probe direct/rtt/depth/churn/size` native ELFs link and run; `LoadRenderTexture` returns a real id | §6 row 1 |
| T2 | **RTT parity and readback.** Match `direct` against `rtt` (1:1 sample), `depth` keeps the near cube, `churn` returns the same target, `size` matches at 300×200; map `glReadPixels` for `MODE=readback` and compare the row/alpha numbers | M | T1 | every mode pair byte-identical or 0 diff; readback `diff=0` and the same black-row counts | §6 rows 2-3 |
| T3 | **Cooked and format policy.** `cooked_probe` native vs GL: hash, non-black count and `diff mini/mag/other/max` equal; `texture_pattern` with 8888 / 5650 / AUTO arms captures identically; residency counters sane | S | T0 | cooked hash and diff equal; format arms 0 diff | §6 row 4 |
| T4 | **Showcase checksum.** Native `psp_showcase` with `SHOWCASE_CHECKSUM`: FBHASH equals the recorded `86b1e3c2` / `c4b13eb4` / `670d502c`; capture identical | S | T1-T3 | the three hashes match; 284/613 unchanged | §6 row 5 |
| T5 | **Gates and numbers.** Both builds: every arm; 284 / 613; zero `gl*`; CPU and binary delta | M | T1-T4 | parity exact; link audit; numbers recorded | §6 row 6 |
| T6 | **Close.** Record the FBO surface, the parity table and the binary delta; update the design N3 row and the phase index; state the N4 input; docs strict; commit and push | S | T5 | decision in §8; docs strict; clean tree | §8 |

### 4.1 The FBO surface, spelled out

The driver's `glBindFramebuffer(id)` establishes the target: it saves the current draw/depth offsets,
stride, PSM, viewport, scissor and dither, then points `sceGuDrawBufferList` and `sceGuDepthBuffer` at the
colour texture's VRAM and the depth renderbuffer. On `0` it restores all of it, marks the colour texture
dirty and resumes the rotating screen target. The native wrappers are therefore thin:

- `rlLoadFramebuffer` → `pspguNativeGenFramebuffers(1, &id)` + `pspguNativeBindFramebuffer(GL_FRAMEBUFFER, 0)`;
- `rlFramebufferAttach` → bind, `pspguNativeFramebufferTexture2D` for colour,
  `pspguNativeFramebufferRenderbuffer` for depth, unbind;
- `rlFramebufferComplete` → bind, `pspguNativeCheckFramebufferStatus`, unbind;
- `rlEnableFramebuffer`/`rlDisableFramebuffer` → bind `id`/`0` and maintain the active-FBO tracker;
- `rlLoadTextureDepth` → renderbuffer generate/storage/bind, returning the id;
- `rlUnloadFramebuffer` → unbind if active, delete.

No new driver behaviour is expected. If one is needed, it is a driver change with a version bump and the
full gate set.

### 4.2 What RTT parity means here

- `MODE=direct` draws the pattern to the screen; `MODE=rtt` renders it into a 256×256 target and samples
  it 1:1. The two captures must be byte-identical.
- `MODE=depth` draws the near cube first and the far cube second; only a correct depth attachment keeps
  the near cube.
- `MODE=churn` creates and deletes textures beside the target; the re-sample must not move.
- `MODE=size` uses a 300×200 target with padding and `TexScale`; the capture must match the GL build.
- `MODE=readback` compares `glReadPixels` from inside the bound target; the native build needs the name
  mapped to the driver's readback and must produce `diff=0` with the same bottom/top black rows.

## 5. Budgets

- **Pixels:** every RTT mode pair and the showcase capture byte-identical; cooked hashes equal; 284/613.
- **Submissions:** the same GE draw counts per mode; the FBO path may add no per-frame draws.
- **CPU:** record the RTT modes' frame work; no adoption claim from this sprint.
- **Link:** zero `gl*` entry points in the native ELF; the GL ELF unchanged.
- **Binary:** record the delta; a larger native archive needs an explanation.
- **Memory:** RTT targets are the driver's existing VRAM budget; no new reservation.

## 5b. Profiler plan

- **Draws:** the `sceGuDrawArray` counter per RTT mode on both builds.
- **RTT:** the driver's `pspguTextureMarkDirty`/residency counters and the VRAM ledger before and after a
  target is created and unloaded.
- **Readback:** the readback numbers (`diff`, black rows, alpha) are the correctness instrument; time is
  recorded but not claimed.
- **Frame:** STAT/SPLIT per mode, with the same vblank caveat as N2.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| FBO restore path disagrees with the three rotating buffers | flicker or a stale target after `EndTextureMode` | the driver's candidate (b) is already gate-proven; compare captures across 8 frames | Planned |
| Active-FBO tracker not reset | `EndMode2D` applies the wrong screen scale | set it in enable/disable/unload; add a `BeginTextureMode` → `EndTextureMode` 2D arm | Planned |
| Readback row order or alpha differs | `MODE=readback` fails despite correct pixels | use the driver's GL-convention readback; compare the exact rows and alpha fields | Planned |
| Cooked path assumed broken when it is not | wasted work or a false fix | cook the blob and run the probe first; only change code if the hash/diff differs | Planned |
| Depth renderbuffer format | depth arm loses the near cube | use the driver's renderbuffer path exactly as the GL build does | Planned |
| Showcase checksum is weak on the native build | gate passes falsely | the hash comes from the driver, not the GL layer; also compare the capture | Planned |

## 6. Measurements

| # | Arm | Build | Result | Captures | GE draws/frame | Binary B |
|---|---|---|---|---|---|---|
| 0 | control | GL 1.1 | to fill | reference | to fill | — |
| 1 | FBO surface | native | to fill | — | — | — |
| 2 | RTT direct/rtt/depth/churn/size | native | to fill | 0 diff | to fill | — |
| 3 | RTT readback | native | to fill | — | — | — |
| 4 | cooked + format policy | native | to fill | 0 diff | — | — |
| 5 | showcase FBHASH | native | to fill | 0 diff | — | — |
| 6 | final, both builds | GL / native | 284 / 613 | 0 diff | equal | to fill |

## 7. Exit criteria

- `RLPSP_NATIVE=1` builds and links the full FBO surface with zero `gl*` entry points.
- Every `rtt_probe` mode matches the GL build; `MODE=readback` reports `diff=0`.
- `cooked_probe` hash, non-black count and diff are equal; format-policy arms are 0 diff.
- `psp_showcase` FBHASH matches the recorded set and the capture is byte-identical.
- 284 / 613 unchanged; both 3D arms unchanged.
- Docs strict; commit and push.

## 7b. Verification

- Build both arms; `psp-nm` audit for `gl*` on the native ELF and the non-zero GL control.
- Lane run per mode; capture each mode twice for the identical-capture rule; compare with `cmp`.
- Check the VRAM ledger before/after a target create + unload; no leak.
- `mkdocs build --strict`; commit and push.

## 8. Result

Not started. The FBO parity table, the cooked/format results, the showcase hashes and the N4 input land
here when T5 closes.

## 9. Follow-ups

- **N4** takes the adoption decision with N1-N3: parity first, then the per-call and per-frame numbers.
- If the native FBO path needs a driver change, that change is a driver sprint, not a hidden edit here.
- Texture readback of a texture (not the screen) stays unsupported in both builds; if a later workload
  needs it, the driver grows one entry and both backends call it.
- The next texture-format or residency decision belongs to a separate measured sprint; N3 proves the
  current policy is carried, it does not choose a new one.
