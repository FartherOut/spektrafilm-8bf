# Vulkan GPU plan

Status: **phases 1-4 complete and validated in-host, 2026-12-09.** Phase 4
(the cutover) is done in code, green on both Linux gates (mingw build +
harness), and validated in Affinity on Windows: a 48 MP image renders on the
GPU path in 9-10 seconds at 6.9 GB of VRAM, faster than the CPU path. This
document records the research behind moving the plug-in onto a single Vulkan
framework:
the GPU render path for the film simulation and the GUI, replacing the current
CPU render path and the Direct3D 11 dialog stack. It is the proposal for the
next release milestone; nothing here is committed to a date.

Phase 1 (framework foundation) and phase 2 (simulation port) are done and
validated headlessly on this machine: the Khronos Vulkan headers are vendored,
the dynamic loader and device framework are written, the OFX renderer is ported
with the parameter bridge and the embedded-resource provider, and the headless
compute and render smoke tests pass on a real ICD (NVIDIA GeForce GTX 960).
Phase 3 (Vulkan GUI) is complete: the host-agnostic GUI framework
(`sf_vulkan_gui`) and its Linux X11 smoke test are written and present frames
on the same ICD. The ImGui Vulkan backend integration module (`sf_vulkan_imgui`)
and its Linux smoke test are also written and present ImGui frames through the
backend on the same ICD. The Windows side is now written too: the Win32 surface
glue (`sf_vulkan_win32`), the Vulkan preview texture (`sf_vulkan_tex`) and the
dialog wiring, which ran the Vulkan GUI behind `SPEKTRAFILM_GUI_VULKAN=1` and
fell back to the D3D11 dialog on any failure (D3D11 was the default until the
phase 4 cutover). The first in-host validation in Affinity on Windows
(2026-12-08) ran the Vulkan GUI path: the dialog opened and the engine
rendered, but the preview texture upload failed and the dialog burned
50-60% of all cores while idle.
Both are addressed in code (a host-visible staging-memory fallback for the
upload, and a fix to the re-mark-dirty loop that re-rendered the preview every
frame after a failed upload, plus the upload's concrete error and loop
diagnostics now logged to the transcript), and the preview upload path has a
Linux smoke test (`vk_tex_smoke`). The second in-host run (2026-12-08)
confirmed the idle-spin fix and that the engine renders, and surfaced two
further bugs, both fixed: the dialog froze when maximised (the in-flight fence
was never reset before submit, and the resize path destroyed the swapchain
before rebuilding it; fixed with a fence reset and a build-then-commit resize),
and the preview pane stayed blank (the preview upload read a second,
never-assigned copy of the Vulkan flag, so it took the D3D11 branch with a NULL
texture; fixed by making the context field the single source of truth). A third
in-host run (2026-12-08) validated the blank-preview fix: the preview pane now
shows the image correctly in both whole-image and 1:1 crop, the plug-in and GUI
work as normal, and the Vulkan-path log shows "Vulkan GUI path active" with no
D3D11 fallback and no preview-upload failure. That completes phase 3's in-host
validation. Phase 4 (the cutover) is now done in code: GPU render and the Vulkan
GUI are the default, `sf_d3d11.cpp`/`sf_d3d11.h`, the `d3dcompiler` shim and the
WARP logic are removed, and both Linux gates are green (mingw build at the
5-warning baseline, harness byte-identical to `refrender` on the CPU path). The
phase 4 in-host validation in Affinity on Windows passed on 2026-12-09: on a
48 MP image (8064x6048) the GPU path renders in 9-10 seconds at 6.9 GB of VRAM,
faster than the CPU path. The first run after the cutover exposed a VRAM
problem, 21.8 GB of VRAM and no speed-up over the CPU path, because the
renderer's default tiling mode (LegacyFullFrame) allocates every scratch buffer
at full image resolution and keeps them all alive at once, which at 48 MP
exceeds the 12 GB card and spills to system RAM, making the render PCIe-bound.
The bridge now selects the tiled path (GpuRenderTilingMode::Tiled, commit
349d53c), which processes the image in 512x256 tiles and reuses the scratch
buffers, cutting VRAM to 6.9 GB. The planner briefly became VRAM-budget aware
(2026-12-15), halving tile dimensions until the working set fit 65 % of the
largest device-local heap, but that shrink was removed before the first
release: measured on Windows it left the GPU at roughly half its throughput
and capped card memory near 8.8 GB, slower than letting the driver spill the
working set to system RAM. Tiles keep their halo-amortised size and spill as
they did before; `SPEKTRAFILM_VULKAN_TILE_WIDTH/HEIGHT` still pin the cut
pattern. The adaptation is a candidate for a later release. The
`tiledWorkingSetBytes` diagnostic remains; `tiledWorkingBudgetBytes` is now
always 0. What remains for this
milestone is phase 2's
golden-image validation against the OFX plug-in, which needs a Windows GPU
capture (`docs/DEVELOPMENT_PLAN.md` item 5). Phase 5 (fallback removal)
needs no separate step: with the cutover and decision D2 the shipping build has
no CPU render fallback, so a missing or failed Vulkan device reports "render
failed" rather than silently rendering on the CPU. The CPU engine stays in the
tree as the harness oracle and development reference, not a shipping path.

The standing constraints still frame the work (`docs/DEVELOPMENT_PLAN.md`):
SDR stills, space-preserving output, Windows/MSVC shipping build, vendored code
never edited, GPL-3.0 throughout. Three of those constraints are revisited by
this plan and are flagged as decisions below.

## Questions

1. How do we implement the GPU-accelerated features of the OFX plug-in with a
   Vulkan framework, so the plug-in leans less on the CPU engine, which is slow
   in general?
2. Is upgrading the dialog from Direct3D 11 to Direct3D 12 feasible or
   desirable?
3. Is it feasible to run everything on one framework, Vulkan, GUI and
   simulation alike?

## Answers in brief

1. **Yes.** Seed a Vulkan compute framework from the OFX plug-in's own Vulkan
   renderer (`upstream/spektrafilm-ofx`, pinned `86476afc`): host-agnostic C++,
   Vulkan 1.1, no extensions, ten GLSL compute shaders with source in the tree.
   Copy it into our tree, adapt it (dynamic loader, embedded resources,
   parameter bridge), and validate against the OFX plug-in's output.
2. **D3D12 is feasible but moot.** The ImGui DX12 backend is vendored and the
   dynamic-load pattern exists, but a parameter dialog is a few dozen draw
   calls; D3D12 adds command queues, allocators, descriptor heaps and fences
   for no user-visible gain. Under an all-Vulkan target the whole D3D stack is
   removed, so there is nothing to upgrade.
3. **All-Vulkan is feasible and is the recommended target.** The ImGui Vulkan
   backend is vendored (v1.93.0), its SPIR-V shaders are embedded as C arrays,
   and it has built-in dynamic function loading. One VkInstance/VkDevice can
   serve both the compute simulation and the dialog. The cost is that there is
   no software Vulkan fallback on Windows (unlike D3D11's WARP); per the
   2026-12-07 direction the plug-in simply does not run without a GPU, and that
   is accepted.

## Parity reference: the OFX project

The main project to reference for parity with upstream is the **OFX project**
(`chaert-s/spektrafilm-ofx`), not the darktable CPU project
(`darktable-org/darktable-spektrafilm`) that most of the current plug-in is
based on. This matters for the GPU work in three ways:

- The GPU render path is seeded from the OFX Vulkan renderer, so parity with
  the OFX plug-in is *by construction*: same host code, same shaders, same
  parameter surface. Validation is a golden-image comparison against the OFX
  plug-in over the parameter surface we expose, not a byte-parity chase across
  two different implementations.
- The parameter and algorithm reference is `SpektraParameters.h` and
  `SpektraVulkanRenderer.cpp` in the OFX tree, not the darktable model.
- The darktable-derived CPU engine (`spektra-core/sim_port`) and its
  `tools/refrender` oracle remain in the tree as the development harness and
  the byte-parity reference for the CPU path, but they are no longer the
  shipping parity target. The `refrender` byte-parity contract describes the
  CPU engine; the GPU path's contract is OFX parity. This shift is decision D1
  below.

The film-pack data (`spektra-core/data/pack`, derived from `b15cfe1`) is still
the source of the film profiles, but the GPU path's LUT pipeline must be
aligned with what the OFX renderer expects (the two `.f32` resources it loads);
see decision D4.

## Upstream state (2026-12-07)

Checked against the GitHub API on 2026-12-07:

| Repo | State since our pin |
|---|---|
| `chaert-s/spektrafilm-ofx` | **Unchanged.** HEAD is still `86476afc` (2026-07-06). No new commits, tags or releases. The Vulkan renderer and the ten compute shaders at our pin are the current reference. |
| `andreavolpato/spektrafilm` | `main` unchanged since v0.3.3 (`3bb2c2d`, 2026-06-06). The `dev` branch carries 44 unmerged Python commits (B&W pipeline, grain presets, DIR-coupler Langmuir saturation, cine coupler presets), last touched 2026-07-08. `experimental` is one April 2026 commit, superseded. None of this is GPU code. |
| `darktable-org/darktable-spektrafilm` | **Identical to our pin.** HEAD is `b15cfe1`, the pack we derive from. |

Nothing upstream has moved in a way that changes this plan. The OFX Vulkan
renderer at `86476afc` is the reference for the GPU path.

## What the OFX Vulkan renderer gives us

Facts established by reading `upstream/spektrafilm-ofx` at the pin:

- **`src/SpektraVulkanRenderer.cpp`, 7,859 lines**, host-agnostic C++17. Raw
  Vulkan C API (`<vulkan/vulkan.h>`), no vulkan.hpp, no volk. It links
  `vulkan-1.lib` directly today; for the `.8bf` we replace that with a dynamic
  loader (below).
- **Vulkan 1.1, no device extensions, no special features.** Core compute plus
  storage buffers only. `apiVersion = VK_API_VERSION_1_1`; the device is
  created with an empty feature/extension list. Any Vulkan 1.1 compute device
  from roughly 2016 onward qualifies. Device selection scores physical devices
  and prefers a dedicated compute queue; queue count is overridable by
  `SPEKTRAFILM_VULKAN_QUEUE_COUNT`.
- **Ten GLSL 450 compute shaders, 5,058 lines total**, source in
  `shaders/vulkan/*.comp`, compiled to `.spv` at build time with `glslc` (or
  `glslangValidator`). They cover the whole engine surface:

  | Shader | Lines | Stage |
  |---|---|---|
  | `SpektraCopy` | 24 | buffer copy |
  | `SpektraFormatConvert` | 90 | pixel format conversion |
  | `SpektraCurveDevelop` | 246 | develop curves |
  | `SpektraFilmExposure` | 263 | exposure / auto-exposure |
  | `SpektraHalation` | 322 | halation scatter/bounce |
  | `SpektraDir` | 329 | DIR coupler blur + redevelop |
  | `SpektraDiffusion` | 513 | camera/print diffusion |
  | `SpektraScannerPost` | 600 | scanner post (MTF/USM/glare) |
  | `SpektraGrain` | 1,183 | grain (preview + production/synthesis) |
  | `SpektraPrintScan` | 1,488 | print expose/develop + scan |

  The dispatch order in `renderCoreBootstrap` mirrors the CPU chain in
  `sp_chain.h`: exposure, curve develop, halation, camera diffusion, DIR
  coupler, grain, print diffusion, print/scan, scanner post, then copy/format.
- **About 50 distinct `vk*` entry points** (instance, device, buffer, memory,
  pipeline, descriptor, command, queue, fence). That is the whole dynamic
  loader surface for the simulation; the GUI adds swapchain/surface/present
  functions on top.
- **Mature host machinery we would otherwise rewrite:** tiled rendering for
  large images (overlap, working sets), a scratch-buffer pool with transient
  budgets and shared/private scratch, multiple queue slots, per-pass GPU
  timing and tile diagnostics, and a transient-resource registry.
- **Two `.f32` LUT resources** loaded at runtime: `SpektraHanatos2025Spectra`
  and `SpektraOutputGamutCompression`, generated from Python (numpy/scipy/
  colour) at OFX build time. Resource resolution order:
  `SPEKTRAFILM_RESOURCE_DIR` env var, then `<module>/../Resources`, then the
  module directory, then the current directory.
- **No internal CPU fallback.** On Windows the Vulkan renderer is the renderer;
  the OFX plug-in's CPU fallback is a macOS/Metal concern. Our plug-in supplies
  its own fallback story (decision D2).

## Target architecture: everything on Vulkan

One GPU framework, one VkInstance and VkDevice, shared by the simulation and
the dialog:

```
+------------------------------------------------------------------+
|  .8bf (hosts/ps8bf)                                              |
|                                                                  |
|  filter_loop.c  -- selector bodies                               |
|       |                                                          |
|       +--> GPU path: spektra-core/gpu (copied OFX renderer)      |
|       |      Vulkan compute, ten shaders, tiled, scratch pool    |
|       |                                                          |
|       +--> CPU path: spektra-core/sim_port (unchanged)           |
|              parity oracle + harness target, not a ship fallback |
|                                                                  |
|  sf_vulkan.c/.cpp  -- shared Vulkan layer (NEW)                  |
|       dynamic loader (vulkan-1.dll via LoadLibraryA)             |
|       instance/device/queue selection, buffers, pipelines        |
|       |                                                          |
|       +--> simulation: compute queues, SSBOs, the ten shaders    |
|       +--> dialog: ImGui win32 + ImGui Vulkan backend            |
|              swapchain, surface, preview image (zero-copy)       |
+------------------------------------------------------------------+
```

- **Simulation:** the copied OFX renderer, adapted for dynamic loading,
  embedded resources and our parameter block. Compute-only; no surface.
- **Dialog:** the existing `imgui_impl_win32` platform backend plus the
  vendored `imgui_impl_vulkan` renderer backend. The host provides the
  surface, swapchain and per-frame acquire/submit/present.
- **Shared device:** the simulation needs a COMPUTE queue, the dialog needs a
  GRAPHICS queue that can present. Prefer one queue family with
  COMPUTE|GRAPHICS|PRESENT (true on essentially every real device); fall back
  to separate queues if a device splits them. The OFX renderer already supports
  multiple queue slots, so this is a selection tweak, not a rewrite.
- **Preview:** with the simulation on GPU the preview is a Vulkan image the
  dialog displays directly (zero-copy). With the CPU oracle path it is uploaded
  through a staging buffer. The final render still ends in a GPU-to-CPU
  readback because the host's FilterRecord buffers are CPU memory; that is
  unavoidable and unchanged.
- **Removed at cutover:** `sf_d3d11.cpp`, the `d3dcompiler_47.dll` shim, the
  WARP fallback and the DXGI swap chain. The import guard is unaffected:
  `vulkan-1.dll` is reached through `LoadLibraryA`, so the static import table
  stays KERNEL32/USER32/GDI32 (`build.ps1` line 183 check unchanged).

### Why all-Vulkan rather than Vulkan simulation plus D3D11 dialog

- One GPU stack to build, load and maintain instead of two.
- One device: the preview can stay on the GPU when the simulation is on the
  GPU, and the dialog and simulation share queues and memory.
- No `d3d11.dll`/`dxgi.dll`/`d3dcompiler_47.dll` loading, no WARP logic, no
  second swap-chain implementation.
- The simulation framework is portable: the Linux gate can run compute tests
  headlessly against a real ICD (this machine has `vulkaninfo`, `glslc`,
  `glslangValidator`, `spirv-dis` and nvidia/radeon ICDs).
- It matches the direction set on 2026-12-07: one framework, Vulkan.

### Honest consequences (on the record)

- **No software Vulkan fallback on Windows.** D3D11 ships WARP inside the OS;
  Vulkan does not ship a software ICD. A machine with no Vulkan ICD cannot run
  the plug-in. That covers GPU-less machines, most VMs and RDP sessions (the
  Remote Display Adapter exposes no Vulkan ICD). Per the 2026-12-07 direction
  this is accepted: a GPU is near-universal today and the plug-in simply does
  not run without one. Bundling SwiftShader/lavapipe (10 to 30 MB, the option
  `ROADMAP.md` §4 already rejected for the simulation) is not proposed.
- **Driver variability.** Vulkan 1.1 is a low bar and the major vendors are
  solid, but older or hybrid-graphics drivers can misbehave. The OFX renderer's
  device scoring and per-pass diagnostics carry over and help here.
- **Development is unaffected.** The CPU engine stays in the tree as the
  harness oracle, so the Linux gate and `tools/refrender` keep working while
  the GPU path is built and validated.

## D3D12 assessment (superseded by the all-Vulkan target)

Recorded for completeness, because the question was asked:

- **Feasible.** The ImGui DX12 backend is vendored (`imgui_impl_dx12.cpp`,
  995 lines, unmodified v1.93.0). D3D12 is a COM API, so dynamic loading is
  small: `LoadLibraryA("d3d12.dll")` plus `GetProcAddress("D3D12CreateDevice")`;
  the COM interfaces come from headers via vtables. mingw-w64 ships `d3d12.h`,
  so the cross-build gate is fine. WARP is available as the GPU-less fallback,
  exactly as today. The shader dependency is the same `d3dcompiler_47.dll` the
  D3D11 path already shims.
- **Not desirable.** The dialog is a few dozen draw calls plus one RGBA8
  preview upload per preview change. D3D11's immediate context handles that
  with enormous headroom. D3D12's benefits (lower per-draw CPU overhead,
  multi-queue, ray tracing, explicit memory control) are all irrelevant to a
  parameter dialog, and its costs are real: command queues, command
  allocators, command lists, descriptor heaps, resource state tracking and
  fences, roughly doubling the host-side GPU code for zero user-visible gain.
- **Moot under all-Vulkan.** If the dialog moves to the vendored ImGui Vulkan
  backend, the D3D stack is removed entirely and there is nothing to upgrade.
  The D3D12 question only has an answer if a D3D dialog were being kept.

## All-Vulkan GUI assessment

- **The backend is vendored and ready.** `imgui_impl_vulkan.cpp` (2,050 lines,
  unmodified v1.93.0) ships with its vertex and fragment SPIR-V embedded as C
  arrays (`__glsl_shader_vert_spv[]`, `__glsl_shader_frag_spv[]`), so there are
  no runtime shader files for the GUI. It has built-in dynamic function loading
  (`ImGui_ImplVulkan_LoadFunctions` takes a loader callback), which can share
  our `vulkan-1.dll` loader table, and optional `VK_KHR_dynamic_rendering`
  support.
- **What the host must provide** (per `ImGui_ImplVulkan_InitInfo`): a
  VkInstance with `VK_KHR_surface` + `VK_KHR_win32_surface`, a VkSurfaceKHR
  created from the dialog HWND, a VkDevice with `VK_KHR_swapchain`, a queue
  family and queue, a descriptor pool (or a size for the backend to create
  one), image count, and the main-viewport pipeline info. Then per frame:
  acquire, begin command buffer, `ImGui_ImplVulkan_NewFrame`/`DrawFrame`,
  submit, present. Plus swap-chain recreation on resize. That is roughly 400
  lines of new host code (`sf_vulkan.c`/`.cpp`), against the ~300 lines of
  `sf_d3d11.cpp` today.
- **The platform backend is unchanged.** `imgui_impl_win32.cpp` is already in
  use and is renderer-agnostic; only the renderer backend swaps.
- **Texture binding.** The preview becomes a Vulkan image bound through
  `ImGui_ImplVulkan_AddTexture`; with the simulation on GPU it is the same
  image the compute path wrote, so the preview is zero-copy.
- **Risk.** The main risks are the ones already recorded: no software fallback,
  and Windows Vulkan driver variability. The ImGui backend itself is
  well-trodden (the vendored `example_glfw_vulkan` shows the full setup; the
  win32 variant is standard).

## Implementation plan (phased)

The work is substantial: an ~8,000-line renderer to adapt, ~5,000 lines of
shaders to build, and a GUI backend to integrate. The phasing front-loads the
hard, headlessly-validatable work and isolates the risky in-host cutover.

- **Phase 0 - decisions.** Settled on 2026-12-07; see the Decisions section
  below. No code.
- **Phase 1 - framework foundation.** Vendor the Khronos Vulkan headers
  (mingw-w64 does not ship them; decision D5). Write the dynamic loader
  (`LoadLibraryA("vulkan-1.dll")` + `GetProcAddress`, ~50 functions), device
  and queue selection, buffer/scratch management and compute-pipeline
  creation. Add a headless compute smoke test to the Linux gate (this machine
  has real nvidia/radeon ICDs and `glslc`). No user-visible change.
- **Phase 2 - simulation port.** Copy the OFX renderer into our tree with
  attribution (decision D6 for the location). Adapt resource loading to
  embedded RCDATA, build the parameter bridge (`sf_params_block` to the
  renderer's `RenderParams`), align the LUT pipeline (D4). Run the full engine
  surface on GPU. Validate against the OFX plug-in's output over the exposed
  surface (golden images). The CPU path stays the default render during this
  phase, so nothing user-facing changes.
- **Phase 3 - Vulkan GUI.** Add `sf_vulkan.c`/`.cpp` (surface, swapchain,
  present), wire the ImGui Vulkan backend, preview through a Vulkan image.
  Validate in-host in Affinity on Windows. The D3D11 dialog stays the default
  during this phase (or the Vulkan dialog sits behind a flag), so the cutover
  is a single isolated step.
- **Phase 4 - cutover.** GPU render and GPU GUI become the default. Remove
  `sf_d3d11.cpp`, the `d3dcompiler` shim and the WARP logic. Update the
  import-guard notes, `hosts/ps8bf/README.md` and the harness. The CPU engine
  stays as the oracle and harness target.
- **Phase 5 - fallback removal (per the 2026-12-07 direction).** With no GPU
  the plug-in reports an error rather than falling back to CPU. The CPU engine
  remains in the tree for the harness and as the development oracle, but it is
  not a shipping render path.

Phases 2 and 3 can be compressed if the speedup is wanted sooner (GPU render
default at the end of phase 2, with the D3D11 dialog showing read-back
previews), but the headless validation in phases 1 and 2 is cheap and
de-risks the expensive in-host work, so it is worth keeping.

The Effects family (`docs/DEVELOPMENT_PLAN.md` item 7) is not in this plan's
scope, but the framework is its prerequisite: once the Vulkan path exists, the
Effects shaders still need recovering from the compiled `.spv` or being
reimplemented, and that is a separate piece of work.

## Decisions

D1 to D6 below were settled with the maintainer on 2026-12-07, and D7 on
2026-12-08. They are recorded here so the document reflects the agreed position
before any code is written.

- **D1 - parity contract: decided.** The GPU path's parity target is the OFX
  plug-in's output, checked by golden images with a tolerance; the `refrender`
  byte-parity contract governs the CPU engine only. The GPU check is built as a
  **separate tool** (a Windows golden-image capture plus an image-diff
  reporter, per `docs/DEVELOPMENT_PLAN.md` item 5), not as a mode bolted onto
  the byte-parity harness. The two contracts have different failure modes and
  different run environments, so they stay separate.
- **D2 - CPU fallback: decided.** This work is the definitive switch to a
  complete GPU-based framework and workflow. There is **no shipping CPU render
  fallback**: with no Vulkan ICD the plug-in reports a clear error and does not
  render. The CPU engine stays in the tree as a **hidden relic** and the
  development oracle (the harness and `tools/refrender` keep using it), but it
  is not a shipping render path.
- **D3 - default render path: decided.** GPU render and the Vulkan GUI become
  the default **together, at the phase 4 cutover**. There is no half-migrated
  state in which the render is on GPU while the dialog is still D3D11, and no
  state in which the GUI is on Vulkan while the render is still CPU. The CPU
  render path stays the default until that single cutover step.
- **D4 - LUT/data alignment: decided, and investigated 2026-12-07.** The
  investigation is done. The Hanatos RGB-to-raw LUT the GPU renderer loads
  (`SpektraHanatos2025Spectra.f32`, 192x192x81 float32) is **bit-identical** to
  the float32 conversion of our pack's `spectra_lut.f32` (the `SFS2` float16
  payload re-encoded by `tools/gen_assets.py`'s `half_to_float_bits`, which
  mirrors `spektra_sim.c` exactly). Both descend from the same
  `irradiance_xy_tc` source: the OFX `.npy` is float16 (192,192,81) and our
  pack payload is byte-identical to it. So the GPU path reuses **our** pack
  data, converted to float32 at build time; no separate OFX LUT generation is
  needed for the spectra LUT. The output-gamut-compression LUT
  (`SpektraOutputGamutCompression.f32`, 26x18 float32) is computed by the OFX
  generator from the colour-space matrices and is not in our pack; it is
  generated the OFX way (see the profile-curves note below). The film-pack data
  stays the source of the spectra LUT; the profile density curves come from the
  OFX submodule's profiles, not our pack's (see the data-source correction in
  the profile-curves note below).
- **Profile curves (phase 2 discovery, 2026-12-07).** The renderer does not
  only read the two LUTs: it also calls ~17 functions declared in
  `SpektraProfileCurves.h` (`filmProfileCurves`, `paperProfileCurves`,
  `colorDecodeLuts`, `colorEncodeLuts`, `standardObserverCmfs`, and so on)
  that the OFX build implements in a
  **generated** `SpektraGeneratedProfileCurves.cpp` (~5 MB, ~62k lines) produced
  by `tools/generate_profile_curves.py` from the profile JSON, filter and
  standard data. That generator needs `numpy`, `scipy` and `colour-science`.
  **Data-source correction (2026-12-07, phase 2).** An earlier note here said
  the generator runs "against our own pack data (the same source the OFX build
  uses)". That is not so, and the difference is material. The generator reads
  each profile's precomputed `density_curves`; our pack's density curves differ
  from the OFX submodule's by 13% (`density_curves`) to 45%
  (`density_curves_layers`) on `kodak_portra_160`, because the two trees carry
  different derivations of the same Andrea Volpato stock set (our pack is the
  CC BY-SA darktable-spektrafilm derivation, newer, and additionally carries a
  `density_curves_model` norm_cdfs block the OFX profiles lack;
  `log_sensitivity` and `base_density` are identical, and the bandpass merge
  only adds the separate `bandpass_hanatos2025` field). The generator therefore
  runs against the **OFX submodule's** data (`upstream/spektrafilm-ofx`, the
  source the OFX build itself uses and the generator's own stated source of
  truth), not our pack's profiles. This is the right call for two reasons:
  decision D1 makes OFX output the GPU parity target, so the GPU path must
  consume the same profile data the OFX build consumes; and the generator also
  needs the submodule's filter CSVs, `profiles/archive` bandpass and spectra-LUT
  `.npy`, none of which our pack carries. Consequence to keep in view: the GPU
  path (OFX density curves) and the CPU path (our pack's density curves, via
  the vendored `spektra_sim.c`) will diverge on density-curve-dependent output;
  that is acceptable because the CPU engine is a development oracle (D2), not
  the GPU parity target. Three consequences are recorded here:
  (1) the SMPTE ST 2065-2 CSVs are licensed standards data that the public OFX
  source does not redistribute; the Academy Printer Density feature that
  consumed them was removed from this port on 2026-12-14 (decision D7,
  superseded), so nothing here references them any more.
  (2) The generated tables are a build artefact derived from the
  submodule data, not vendored source, so they are regenerated by the build
  rather than committed (settled 2026-12-09, following the OFX model; see the
  build-strategy note below); the generator script is vendored under
  `spektra-core/gpu/tools/` with OFX attribution. (3) The spectra LUT remains
  the one place our pack data is reused (D4: bit-identical to the submodule's
  `.npy`), so the generator's `--hanatos-output` and our pack's
  `spectra_lut.f32` float32 conversion are interchangeable for that file.
- **Stock-list mismatch (phase 2 discovery, 2026-12-07; resolved 2026-12-22).**
  The host's parameter surface used to offer 22 films and 9 papers
  (`SF_FILMS`/`SF_PAPERS`, derived from our data pack) while the GPU path's
  profile tables covered only the 20 films and 8 papers of `ofx_stock_lists.py`
  (legacy order), and the two lists were in different orders, so the parameter
  bridge mapped by stock *name*. Three host-only stocks (`kodak_doublex`,
  `kodak_trix`, `kodak_2302`) had no OFX counterpart and fell back to the
  renderer default. The mismatch is now structurally impossible: since
  2026-12-22 the stock set and its order come from one scan of the vendored
  profiles directory (`tools/data_stock_lists.py`), shared by the dropdown
  generator, the profile-curve generator and the bridge's order header, and the
  pack-only stocks are gone with the CPU pack. All three lists hold the same
  stocks in the same alphabetical order; the bridge still maps by name as a
  safeguard. `ofx_stock_lists.py` remains in the tree as provenance only;
  nothing in the build imports it.
- **D5 - Vulkan headers: decided.** Vendor the **Khronos Vulkan-Headers** (the
  `include/vulkan/` tree only, Apache-2.0 permissive) into the repository, with
  an attribution row in `THIRD-PARTY-NOTICES.md`. This is a deliberate
  divergence from the OFX project, which requires an external Vulkan SDK
  (`VULKAN_SDK` / `find_package(Vulkan)`) and vendors no headers. We cannot copy
  that approach: the mingw cross-build gate needs `vulkan/vulkan.h` and
  mingw-w64 does not ship it, and we want the shipping build to be
  self-contained. Because we load `vulkan-1.dll` dynamically we need only the
  headers at build time, not the loader.
- **D6 - renderer copy location: decided.** The host-agnostic simulation
  renderer is copied into **`spektra-core/gpu/`**, consistent with the engine
  port living in `spektra-core/sim_port/` and letting the Linux gate build and
  test it headlessly. The Win32-specific GUI Vulkan code (surface, swapchain,
  present, ImGui wiring) lives in **`hosts/ps8bf/src/`**, where the D3D11
  dialog stack (`sf_d3d11.cpp`) lived before the cutover removed it. The OFX
  renderer is GPL-3.0 like the whole repository, so the
  copy is licence-compatible, but it must be attributed in
  `THIRD-PARTY-NOTICES.md` as a derived component, the same way the darktable
  tree is.
- **D7 - APD / SMPTE ST 2065-2 data: superseded (2026-12-14).** Decided
  2026-12-08 not to source the data; on 2026-12-14 the whole Academy Printer
  Density feature was removed instead: the print-timing toggle, the
  printer-point controls, the shader APD path and the generator's ST 2065-2
  machinery are all gone, and the licensed CSVs (`st2065-2a-2020.csv`,
  `st2065-2b-2020.csv`) are neither committed nor referenced. Their use was
  too limited, in both the OFX plug-in and this port, to be worth the
  licensing effort, and removal keeps the feature surface honest. The default
  Filtered Enlarger print path is unchanged.

### Upstream-update strategy (design principle for phases 1 and 2)

The renderer is a **fork with adaptations**, not a use-as-is dependency, so
upstream changes are not free to pull. Three adaptations force the divergence:
dynamic loading of `vulkan-1.dll`, embedded RCDATA resources instead of disk
loading, and the parameter bridge from `sf_params_block` to the renderer's
`RenderParams`. To keep future updates a bounded merge rather than a re-fork,
the adaptations are **isolated from the upstream code**:

- the dynamic loader lives in its own file, ideally a dispatch shim that keeps
  the renderer's `vk*` calls looking like upstream's so the renderer body stays
  close to the original;
- resource loading sits behind a small interface the renderer calls, instead of
  editing its disk-loading code in place;
- the parameter bridge is a separate translation unit.

The `upstream/spektrafilm-ofx` pin (`86476afc`) stays in the tree as the diff
reference. An upstream shader fix is a clean re-copy; an upstream host-code
change is a bounded merge against the pin. Upstream updates are treated as
deliberate, planned work, never an automatic pull.

### Resource-provider seam (phase 2 design, 2026-12-07)

The renderer loads twelve resources: ten SPIR-V shader modules
(`shaders/*.comp.spv`, about 500 KB in total) and two float32 LUTs,
`SpektraHanatos2025Spectra.f32` (11,943,936 bytes) and
`SpektraOutputGamutCompression.f32` (1,872 bytes). Upstream reads them from
disk through `findResourcePath`, `readSpirvFile` and `readFloatResourceFile`.
The shipping `.8bf` has no filesystem to read from, so these must be served
from embedded RCDATA; this is the resource-loading adaptation the
upstream-update strategy above isolates.

The seam is a small interface, `spektra-core/gpu/SpektraResourceProvider.h`:
a `ResourceProvider` with two virtual methods, `readSpirv(relativePath, out,
error)` and `readFloat(relativePath, expectedElementCount, out, error)`, plus
`diskResourceProvider()` (the default) and `setResourceProvider()` (passing
null restores the disk provider). The renderer's three load sites
(`loadShaderModule`, `loadHanatosSpectraData`,
`loadOutputGamutCompressionData`) call the active provider instead of touching
the filesystem.

- The **disk provider** is the default and wraps the upstream
  `findResourcePath`, `readSpirvFile` and `readFloatResourceFile` functions
  verbatim, so the upstream disk-loading code stays byte-identical and the
  headless render test, which sets `SPEKTRAFILM_RESOURCE_DIR`, exercises it
  unchanged.
- The **embedded provider** lives in `hosts/ps8bf/src/` and implements
  `ResourceProvider` over `sf_asset_lookup`. The ten shaders and the
  output-gamut-compression LUT are embedded as new RCDATA resources. The
  spectra LUT is **not** embedded a second time: per D4 the pack's
  `pack/spectra_lut.f32` asset is bit-identical to the generator's
  `SpektraHanatos2025Spectra.f32` (re-verified 2026-12-07, sha256
  `d615aaed...320f`, 11,943,936 bytes), so the embedded provider maps the
  renderer's `SpektraHanatos2025Spectra.f32` request onto the pack asset and
  strips the SFS2 header at read time (32-byte header plus the 22-byte
  `irradiance_xy_tc@0.3.3` id section, float32 payload at offset 54). This
  saves about 11.9 MB in the shipped binary.
- The provider is a single global pointer, installed once at plugin init
  before the first render and read during resource loads; it is never mutated
  afterwards, so it is race-free. The renderer does not take ownership; the
  provider must outlive every renderer that uses it.

**Build strategy for the GPU artefacts (decided 2026-12-07, profile curves
amended 2026-12-09).** The ten SPIR-V
shaders and `SpektraOutputGamutCompression.f32` are committed under
`spektra-core/gpu/resources/` (with a `README.md` recording provenance and the
regeneration steps) and the shipping builds embed them directly. This departs
from compiling the shaders in the shipping build: it keeps `glslc` off the
Windows prerequisites and the shader set deterministic and reviewable, with
regeneration a documented Linux dev step (`glslc` plus
`regenerate_profile_curves.sh`).
`gen_gpu_assets.py` reads the committed files and emits the resource-id table
and `.rc`. The profile-curve tables are the exception: they are **generated at
build time** from the pinned OFX submodule data (decision of 2026-12-09,
following the OFX model), not committed, and there is no committed fallback.
That makes `numpy`, `scipy` and `colour-science` a Windows build prerequisite
(the OFX README lists the same three for its Windows build, and the shipping
machine has them); the 2026-12-07 "minimal prerequisites" rationale applies to
the shaders and gamut LUT only, and is superseded for the profile curves. Both
shipping builds invoke `spektra-core/gpu/tools/generate_profile_curves.py` with
only `--output` and `--counts-output` (the spectra LUT stays pack-sourced per
D4, so `--hanatos-output` is not used), and the counts header must be on the
include path for `SpektraProfileCurves.h`'s `__has_include`.

## Evidence

- Upstream repo state: GitHub API queries on 2026-12-07 (commits, tags,
  branches, releases for all three repos; `dev`/`experimental` compare for the
  Python repo; pin-to-HEAD compare for the pack repo).
- OFX renderer facts: direct reads of `upstream/spektrafilm-ofx` at `86476afc`
  (`SpektraVulkanRenderer.cpp/.h`, `SpektraRenderer.h`, `SpektraParameters.h`,
  `CMakeLists.txt`, `shaders/vulkan/*.comp`); `vk*` entry-point count by grep.
- GUI stack facts: `hosts/ps8bf/src/sf_d3d11.cpp/.h`, the vendored ImGui
  backends (`imgui_impl_dx11/dx12/vulkan.cpp`, `imgui_impl_win32.cpp`),
  `imgui.h` version, `hosts/ps8bf/build.ps1` import-guard check.
- Gate facts: `vulkaninfo`, `glslc`, `glslangValidator`, `spirv-dis` present;
  nvidia/radeon ICDs under `/usr/share/vulkan/icd.d/`; mingw-w64 has `d3d12.h`
  but no `vulkan/` headers.
- Prior decision history: `ROADMAP.md` §4 (Options A to D, the 2026-10-12
  feasibility study), `docs/EFFECTS_FAMILY_FINDINGS.md`,
  `docs/DEVELOPMENT_PLAN.md` items 5 and 7.
