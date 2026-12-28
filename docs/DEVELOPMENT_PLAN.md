# Development plan

Status: **current, 2026-12-28.** The forward-looking list: what is worth doing,
what is waiting on something, and what is parked with a reason. **0.4.0 is in
preparation**; nothing here is committed to a date.

This is the only place new work is proposed. `docs/ROADMAP.md` is frozen as the
record of how the plug-in got to v0.1.0, and the other roadmaps under `docs/`
are closed records with banners. Current state of the tree is in
`ARCHITECTURE.md`, `CONVENTIONS.md` and the hub README; this doc is the only
one that describes work that has not happened.

**Maintenance:** one item per entry, with what it needs and where its evidence
lives. When an item ships, delete it here and let `CHANGELOG.md` carry it. When
an item is refused, move it to *Out* with the reason, so the answer is on the
record the next time someone asks.

**Release state (2026-12-28).** v0.3.0 was released on 2026-12-17 and is the
latest tag. The next release is planned as **0.4.0**, but `version.h` and
`resource.rc` still identify the product as 0.3.0 and no 0.4.0 tag or release
exists. Before tagging, fold the changelog into a dated 0.4.0 section, bump the
version files in their own commit, make all three Linux gates green, and
complete the MSVC shipping build and full Affinity Photo sign-off. The current
`effects` and `film` render-test failures are listed in `docs/TESTING.md`. The
existing `sf-win-src.zip` still contains the 16 untracked lens records removed
from the working tree; it has not been regenerated, and its profile scope needs
a release decision before another bundle is made.

**Version decision (2026-12-13, historical).** The 0.3.0 release was the
honest number while the GPU path was new, with 1.0.0 reserved for once the GPU
path had proven itself in real use. The version was bumped on `dev` in its own
commit, and the Windows in-host test passed on 2026-12-17 with Affinity 3.3.4.

**Positioning (decision of 2026-12-10).** This is a stand-alone project, not an
OFX-parity port. Its core framework comes from the spektrafilm project and its
darktable implementation; the other projects it draws on (the OFX plug-in,
darktable, lensfun, vkdt and the rest) are codebases, references and inspiration
for building and improving our own. Matching the OFX plug-in is no longer the
goal or the measure of correctness. Where we compare against it, as in the
optional golden-image reference check (item 5), it is a reference, not a target.

## Standing constraints

These are not up for revision inside a task; they are the frame the work moves
inside, and each is stated where it is enforced.

- SDR still images, space-preserving output, no video (`hosts/ps8bf/README.md`).
- Windows and MSVC are the shipping build; the three Linux gates validate.
- Vendored code is never edited: `spektra-core/third_party/**`,
  `upstream/**` (`docs/CONVENTIONS.md`).
- The GPU render path is the source of truth (decision of 2026-12-10). The CPU
  render path is retired, so byte-parity against the CPU reference engine is no
  longer the contract. Anything that changes the default render is still a
  decision to be made, not a refactor to be slipped in.

## Complete milestones

Shipped and kept here for reference; the CHANGELOG carries the record.

7. **The Vulkan GPU framework (complete).** Move the plug-in onto one
   Vulkan framework: the film simulation on GPU compute and the dialog on the
   vendored ImGui Vulkan backend, replacing the CPU render path and the D3D11
   dialog stack. Research and a phased plan are in `docs/VULKAN_GPU_PLAN.md`;
   the GPU path is seeded from the OFX plug-in's own Vulkan renderer, so its
   parity reference is the OFX project, not the darktable CPU engine. The
   decisions (D1 to D7) at the end of that doc were settled on 2026-12-07 and
   2026-12-08.
   Phase 1 (framework foundation: vendored headers, dynamic loader, device
   framework, headless smoke test) and phase 2 (simulation port: renderer,
   parameter bridge, embedded resources) are complete and validated headlessly
   on this machine. Phase 3 (Vulkan GUI) is complete: the host-agnostic GUI
   framework and the ImGui Vulkan backend integration are written and present
   frames on this machine's ICD. The Windows surface glue, the Vulkan preview
   texture and the dialog wiring (the Vulkan GUI behind `SPEKTRAFILM_GUI_VULKAN=1`,
   falling back to the D3D11 dialog on any failure) are written too, and the
   in-host validation in Affinity passed on 2026-12-08: the preview pane shows
   the image correctly and the plug-in and GUI work as normal. Phase 4 (the
   cutover) is now done in code: GPU render and the Vulkan GUI are the default,
   `sf_d3d11.cpp`/`sf_d3d11.h`, the `d3dcompiler` shim and the WARP logic are
   removed, and the profile-curve tables are generated at build time from the
   pinned OFX submodule data (decision of 2026-12-09). At the phase 4 cutover,
   the then-current Linux gates were green and the CPU harness was
   byte-identical to `refrender`. The CPU render path and byte-parity harness
   have since been retired; `docs/TESTING.md` records the current gates. The
   phase 4 in-host
   validation in Affinity on Windows passed on 2026-12-09: a 48 MP image
   renders on the GPU path in 9-10 seconds at 6.9 GB of VRAM, faster than the
   CPU path. The first run exposed a VRAM blow-up (21.8 GB, no speed-up over
   CPU), fixed by selecting the renderer's tiled path by default (commit
   349d53c). The milestone's technical work is complete and is the
   prerequisite for item 9; the remaining validation is our own GPU render
   test and golden-image review.
8. **0.3.0 scope: OFX parity for still images (complete).** The agreed scope
   (confirmed 2026-12-09) is to bring the plug-in to OFX feature parity for
   still images, excluding motion-based features. The work breaks into four
   pieces, all now complete:
   - **Retire the legacy grain scales** (`grain_blur`, `grain_granularity`,
     `grain_uniformity`, `grain_sublayer_scale`, `grain_density_min`,
     `grain_dye_cloud`, `grain_usm_sigma`, `grain_usm_amount`) in favour of the
     OFX grain fields the GPU already uses, to bring the plug-in closer to OFX
     behaviour. Done: the eight darktable-derived scales are removed from the
     GUI but remain in the params block for backward compatibility.
   - **Output colour space:** the bridge's `kColorSpacePairs` covers 26 host
     pairs. A nine-space SDR output control was added to the dialog, then
     removed in favour of space-preserving output: the .8bf filter works on the
     host's pixel layer, which keeps its own colour space, so an independent
     output selection would mislabel the returned pixels. The render now encodes
     the output back into the same colour space the input was decoded from; the
     `output_space` params field is kept as legacy/unused so old presets still
     load.
   - **Map the remaining unmapped sliders** (the bridge notes them at
     `sf_gpu_params.cpp:347-355`). Done: the film plane enlarger
     (`enlargerScale`, `enlargerOffsetXPercent`, `enlargerOffsetYPercent`) is
     now exposed in the dialog and mapped in the bridge, and the Scan negative
     checkbox is mapped to the renderer's `ProcessMode::ScanNegative`.
   - **Move the preview onto the GPU** to reconcile the preview/final-render
     mismatch: the preview currently runs the CPU chain and converts the
     space-preserving result to sRGB, while the final render is display-referred
     on the GPU. Done: the GUI now calls GPU preview paths when
     `SPEKTRAFILM_GPU_RENDER` is defined, so the preview matches the final
     render exactly.

   The Effects family shipped in 0.3.0. Remaining polish and validation work is
   listed below and in `docs/TESTING.md`.
10. **Arctic2026 spectral upsampler (its own 0.3.0 phase, complete).** Confirmed
    2026-12-09 as its own phase for 0.3.0, alongside the Effects family.
    Arctic2026 is a reflectance-basis spectral upsampler, a "nicer natural
    colours, warmer skintones" alternative to the irradiance-based Hanatos
    path, listed in the OFX plug-in's changelog as a beta feature and present
    in darktable 5.7.0+ and the Python reference (beta04). Its source is
    available: the `experimental` branch of `andreavolpato/spektrafilm`
    carries the `arctic2026beta04` reflectance LUT
    (`arctic2026beta04_reflectance_xy_tc.npy`, 192x192x81 float16) and a
    manifest describing a generic consume path shared by all the spectral
    upsampling LUTs (load spectra, relight by the reference illuminant,
    integrate, midgray-normalise, cubic-apply); the consume code is in
    `spectral_upsampling.py`. The LUT data is CC BY-SA 4.0 (per the repo's
    `SPEKTRAFILM_LICENSE.txt`), compatible with this project's GPL-3.0, and
    attribution already travels in `THIRD-PARTY-NOTICES.md`. The generation
    toolchain is private but not needed: we consume the data, we do not
    regenerate it. Done (commit `197fae0`): the beta04 LUT is vendored
    unmodified under `spektra-core/gpu/data/arctic2026beta04/` (with a
    provenance README and a `THIRD-PARTY-NOTICES.md` section 2a), the
    renderer gains an `Arctic2026` upsampler method that relights the
    reflectance by the film reference illuminant, integrates against the
    film sensitivity and midgray-normalises per channel (following the
    Python reference, not the Rust port which omits the normalisation),
    precomputing the response into the same buffer the vendored exposure
    shader's generic TC lookup reads, so no shader change was needed. The
    input projection is swapped to D65-referred matrices (the LUT is
    recovered under D65) and the input-gamut-compression remap is centred on
    the D65 scene white. The LUT is converted to float32 at build time and
    embedded as its own GPU asset (it has no pack equivalent). The host
    exposes the method in the RGB-to-raw combo. The process-negative paper
    response stays on the Hanatos irradiance LUT (the Arctic reflectance LUT
    has no printer-weight consume path defined yet; noted in a code comment).
    The existing Hanatos upsampler stays; Arctic2026 is an added option, not
    a replacement.

## Final phase - end-of-development polish and documentation

The last phase, done once the development work lands. Mostly editorial work,
plus the closing validation, best done at the end. The version decision is
recorded in the header.

2. **Factory preset set.** The dialog already saves, applies, exports and
   imports named presets (`hosts/ps8bf/src/preset.c`, hand-editable JSON keyed
   on pack stems). What it lacks is a set that ships with the plug-in: a short
   list of named looks a photographer can start from instead of thirty controls.
   Needs a curated list, a read-only source for it, and a few lines in the
   Presets group. The interesting part is editorial, not technical.
3. **In-dialog group intros (Layer 3).** The dialog's groups explain themselves
   only by their controls. A one-or-two-line intro per group, in the same voice
   as the tooltips, is the cheapest remaining comprehension win. The guide
   carries these texts already, so the wording exists.
4. **Split the advanced part of the user guide.** `docs/USER_GUIDE.md` is one
   file for both audiences; the Grain, Scanner and Halation groups are the
   longest and are aimed at people who want to model a specific film. Either
   trim those three to about sixty lines or move them into a companion doc.
   Decide which, because "long but complete" and "short" cannot both win.
5. **OFX golden-image reference check (optional).** An optional comparison of
   our renders against captures from the OFX plug-in. This is a reference check,
   not a parity gate: matching the OFX plug-in is no longer the goal (see the
   positioning note above). It is most useful for the Effects family, as a way
   to sanity-check our lens effects against the real thing they are inspired
   by. Needs a Windows GPU capture (`SpektraVulkanCopyHarness`, which ships in
   the vendored `upstream/spektrafilm-ofx` submodule) and a small image-diff
   reporter (the old `tools/parity` machinery was retired with the CPU path, so
   the reporter is new work). The capture runs on the project's own Windows
   box, so this is not blocked on hardware.
6. **Granular surface reconciliation.** The rows the parity inventory marks
   `Partial`, plus the granular controls the `docs/ROADMAP.md` banner of
   2026-10-14 queued: the full halation set, grain micro-structure beyond what
   the CPU path models, the physical lens model behind camera optical blur at
   scan time.
   Each is a small piece of upstream behaviour the engine approximates. Needs a
   pass per row to say whether the difference is in the port or in the
   reference model itself, since only the first is something we can change.

## To establish

Gaps in what we know, phrased as the work that closes them.

- **Whether the mid-tone DIR coupler band is intended behaviour.** At a
  full-contrast edge the adjacency band is +3.2 % median, which is physical. At
  a shallow mid-tone boundary the same stocks lift by tens of percent and hold
  the dark side down by more, which is what makes a rim visible in a normal
  picture. The measurement is done and reproducible
  (`docs/DIR_COUPLER_EDGE_FINDINGS.md`); what is missing is a comparison
  against something other than our own engine, since the measuring tooling ran
  against the same code and cannot judge it. The optional OFX reference check
  (item 5) would provide such a comparison as a side effect.

## Out

- **Video, motion picture, temporal grain animation.** The host is a still
  image filter; `grainAnimate` has nothing to animate across.
- **HDR scene output.** Outside the SDR, space-preserving contract. The 32-bit
  float path that exists is a sample-mapping convenience, not a target.
- **The synthetic grain shader.** About a thousand lines of GPU Monte-Carlo with
  no CPU reference, so a faithful port is not practical
  (`docs/GRAIN_SYSTEM_ROADMAP.md` §Phase 3).
- **A WASM/PhotoCraft host.** Removed 2026-10-12; the rationale is kept in
  `docs/ROADMAP.md` §7 as historical only.
- **APD printer-timing spectral calibration.** Decided 2026-12-08 not to
  pursue (decision D7 in `docs/VULKAN_GPU_PLAN.md`) and removed entirely on
  2026-12-14: the print-timing toggle, the printer-point controls, the shader
  APD path and the generator's SMPTE ST 2065-2 machinery are all gone. The
  licensed `st2065-2a-2020.csv` / `st2065-2b-2020.csv` were never committed,
  and the data's use was too limited in both the OFX plug-in and this port to
  be worth the licensing effort.
- **The film-body effects F2 (dust, scratches and hairs) and F3 (sprocket
  holes and film edge).** Removed 2026-12-15, before the 0.3.0 tag: F2 is not
  ready for primetime and needs a framework redesign before it can work the
  way it should, so rather than ship it half-finished it comes out entirely
  (generator, parameters, GUI section, renderer passes, shaders and test
  cases); F3 goes with it. The design work is kept in
  `docs/EFFECTS_FAMILY_REFERENCES.md` as historical reference. F1 light leaks
  stay.