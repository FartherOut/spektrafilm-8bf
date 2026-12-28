# Testing

Status: **current-state, 2026-12-28.** What verifies what, how to run it, and
what only Windows can verify. The CPU render path, the byte-parity harness and
the reference-renderer comparison are retired; the Vulkan GPU renderer is the
source of truth, so the GPU tests are the tests.

## 0.4.0 release-cutoff validation (2026-12-28)

MinGW builds from both the working tree and the extracted source archive
completed with zero warnings. The updated `softgate`, `effects` and `film`
regressions pass on the NVIDIA GeForce GTX 960 and AMD Radeon Graphics. The
host-side and Vulkan smoke gate passes as well. The newest Windows build
confirmed the original spill fix. This is the 0.4.0 source cutoff, not a complete
release sign-off.

The earlier `effects` failure came from stale positional stock defaults.
`RenderParams` now uses the generated default indices. The `film` probe selects
its fixture stocks by name, locates the seeded leak edge and measures colour
separation rather than assuming a green-minus-blue fringe.

The complete render-suite run, the MSVC shipping build and full Affinity Photo
0.4.0 validation remain pending before the release is tagged or published.

## The Linux gates

Run all three before declaring a change done. The host and MinGW gates are fast
and non-interactive; the render test needs a Vulkan device and can take longer.
Point `SPEKTRAFILM_GPU_PYTHON` at a Python that has
numpy/scipy/colour-science when the default interpreter does not. The
`hosts/ps8bf/test/run.sh` gate also builds and runs the host-side JSON lens
profile and ImGui control regression tests before the Vulkan smokes. The JSON
test checks exact aperture records and that applying a lens leaves every
non-lens parameter byte unchanged. The GUI test covers enabled and disabled
slider, numeric-input, checkbox, wheel and reset interactions without a Vulkan
device or window system.

### 1. `hosts/ps8bf/build-mingw.sh` - the Windows build compiles

Cross-compiles the shipping DLL with mingw-w64 from Linux. It exercises the
same sources, the same x64 `FilterRecord` ABI and the same embedded resources,
so anything that breaks the Windows compile (a header, a generated resource,
a new source file not added to the build) shows up here without a Windows
machine. The baseline is zero warnings and zero errors; the report names the
toolchain, per-code warning counts, artifact size/sha256, imports and entry
point. The resulting DLL imports the mingw runtime and is never the shipping
artifact.

### 2. `hosts/ps8bf/test/run.sh` - host-side and Vulkan smoke tests

Builds and runs two host-side tests, then four smoke tests against a real
Vulkan ICD (`test/Makefile`):

1. **`lens_profile_smoke`** - generated lens records, exact aperture selection
   and preservation of every non-lens parameter byte.
2. **`gui_controls_smoke`** - headless enabled and disabled slider, numeric
   input, checkbox, wheel ownership and middle/right-click reset interactions.
3. **`vk_smoke`** - the Phase 1 compute framework: dynamic loader, device
   selection, compute pipeline and dispatch, headless end to end.
4. **`vk_gui_smoke`** - the Phase 3 GUI framework: instance + X11 surface +
   swapchain + render pass + two presented frames.
5. **`vk_imgui_smoke`** - the Dear ImGui Vulkan backend through the
   `sf_vulkan_imgui` integration: context + backend init via the dynamic
   loader, three frames of NewFrame -> build UI -> Render -> submit, font
   atlas upload on the first frame.
6. **`vk_tex_smoke`** - the preview-texture upload path the dialog's Vulkan
   preview uses (`sf_vulkan_tex.cpp`): create, upload, descriptor-set
   registration, ImGui draw, then resize and re-register.

Each Vulkan test skips (exit 0) when no Vulkan runtime, device or display is
present, so the gate stays green on Vulkan-less machines; a genuine failure
still fails the gate. The two host-side tests always run.

### 3. `spektra-core/gpu/test/run_render_test.sh` - the render test

From a clean tree it regenerates the profile-curve tables and both float32
LUTs from the vendored film data, compiles all sixteen GLSL compute shaders
(the ten vendored OFX shaders plus our own six effects and film-body
shaders) with `glslc`, links the dynamic loader + renderer + test, and runs
every mode against **every usable GPU** in turn, so the path is validated
across vendors and driver implementations rather than one card. Modes:

| Mode | Exercises |
|---|---|
| `copy` | the copy / format-convert pipeline |
| `full` | the real renderCoreBootstrap pass sequence |
| `space` | space-preserving output (output colour space == input) |
| `effects` | E1 pass (Film Gate + Vignette) |
| `distortion` | E2 pass (Lens Distortion) |
| `bokeh` | E3 pass (Bokeh) |
| `chromatic` | E4 pass (Chromatic Aberration) |
| `coma` | E5 pass (Coma) |
| `swirl` | E6 pass (Petzval swirl, extends the E3 Bokeh pass) |
| `tiling` | Tiled planner consistency against the full-frame path on a large frame |
| `film` | F1 (light leaks) |
| `softgate` | focused soft-gate and soft-leak clipping against the hard rounded mask |
| `processneg` | Process-negative (mode 2) path: reports the per-channel output range for a gradient |

The default is `full`; name one mode to run just that one. Like the smoke
tests it skips (exit 0) with no Vulkan loader or compute device; a genuine
render failure fails. Because it recompiles every shader and regenerates every
table from source, a stale committed artefact cannot hide.

The binary also carries three diagnostic probes: `grainprobe`, `bokehprobe`
and `comaprobe`. Each renders a witness scene with the pass under test off and
at the numbers being tuned, and writes PPMs to `$SPEKTRAFILM_PROBE_OUT`
(default `/tmp`) for visual inspection, because grain strength, the Petzval
preset's blade scallops and swirl, and the coma comet tails on point lights
are things the eye has to confirm. They fail the run like any other mode if
the render itself fails.

## The Windows gate (user-run)

`hosts/ps8bf/build.ps1` on Windows is itself a gate: the zero-warning
baseline, the `dumpbin` import guards (KERNEL32/USER32/GDI32 only, CRT
static), and the build report. Then the in-host checklist from
`hosts/ps8bf/INSTALL.md`: the plug-in appears **once** in Affinity's filter
menu, the dialog opens with a live preview, a render matches the preview,
settings persist across invocations. Visual and host-interop behaviour
(ImGui/Vulkan presentation, DPI, host tile behaviour, the About modal, and
now the Effects and Film Plane groups) can only be confirmed on Windows 11 +
Affinity Photo; the build report and the log (`%TEMP%\spektrafilm.log`) are
what to ask for when something looks wrong there.

## What each layer's guarantee rests on

| Guarantee | Enforced by |
|---|---|
| The render pipeline runs on real Vulkan across vendors | render test, mode and device coverage |
| The effects and film-body passes are wired and run | the per-effect render-test modes |
| The Windows build compiles, warns zero, imports only what it may | `build-mingw.sh`; `dumpbin` guards in `build.ps1` |
| The GUI stack initialises and presents | the four smoke tests |
| The preview texture upload/resize works | `vk_tex_smoke` |
| The `.8bf` struct layout matches the ABI | 121 `SF_OFF` asserts (compile time, Windows x64) |
| Preview matches the final render | structural (same renderer, same parameters), plus in-host eyeball |
| Host behaviour, dialog look, keyboard and slider gestures, About boxes, effects visually | user on Windows 11 + Affinity Photo |

The last row is not a formality: the smoke tests drive the stack directly and
send no host traffic. The headless GUI test covers wheel ownership, disabled
resets and numeric commits, but the actual look, host interaction and remaining
keyboard and slider gestures can only be checked in the host.
