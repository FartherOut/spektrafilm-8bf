# Development plan

Status: **current, 2026-12-12.** The forward-looking list: what is worth doing,
what is waiting on something, and what is parked with a reason. v0.2.0 is
shipped; nothing here is committed to a date.

This is the only place new work is proposed. `ROADMAP.md` is frozen as the
record of how the plug-in got to v0.1.0, and the other roadmaps under `docs/`
are closed records with banners. Current state of the tree is in
`ARCHITECTURE.md`, `CONVENTIONS.md` and the hub README; this doc is the only
one that describes work that has not happened.

**Maintenance:** one item per entry, with what it needs and where its evidence
lives. When an item ships, delete it here and let `CHANGELOG.md` carry it. When
an item is refused, move it to *Out* with the reason, so the answer is on the
record the next time someone asks.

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
- Windows and MSVC are the shipping build; the two Linux gates validate.
- Vendored code is never edited: `spektra-core/third_party/**`,
  `upstream/**` (`docs/CONVENTIONS.md`).
- The GPU render path is the source of truth (decision of 2026-12-10). The CPU
  render path is being retired (item 12), so byte-parity against the CPU
  reference engine (`tools/refrender`) is no longer the contract. Anything that
  changes the default render is still a decision to be made, not a refactor to
  be slipped in.

## Development - what lands before the final phase

9. **The Effects family (the lens framework), still-image subset.** Scope
   confirmed 2026-12-09: the still-image Effects family is now in scope for
   0.3.0, to be implemented independently in the GPU renderer. The subset is:
   lens distortion, vignetting, chromatic aberration, bokeh, coma, film gate
   (black borders simulating a film gate), and the film plane enlarger (crop,
   scale, pan). Motion-based features are excluded: gate weave, animated grain,
   film breathe, camera shake, flicker/breathing, timing shift. The upstream
   source is not available (the GitHub repository is stale at v0.2.8/v0.1.9 and
   predates the Effects family entirely; the compiled runtime is proprietary),
   so these must be reimplemented from first principles or published optical
   literature (`docs/EFFECTS_FAMILY_FINDINGS.md`). The film plane enlarger is
   already implemented in the GPU renderer and exposed in the host
   (`enlargerScale`, `enlargerOffsetXPercent`, `enlargerOffsetYPercent` in
   `SpektraParameters.h`; commit `ef8b89c`, recorded under item 8). The orphan
   `IDC_EFX_*` / `IDC_BOKEH_*` /
   `IDC_VIGNETTE_*` identifiers in `hosts/ps8bf/res/resource_ids.h` are already
   there for the UI wiring. The Vulkan framework (item 7) is complete and is the
   prerequisite; the Effects shaders need to be written from scratch.

   The open-source reference research is recorded in
   `docs/EFFECTS_FAMILY_REFERENCES.md` (2026-12-10): the mapping of each OFX
   Effects group to GPL-compatible references (openfx-misc, lensfun, darktable,
   opendefocus, purzos-ofx, the LensStyle forward model), the licence gate, and
   the Petzval swirl research. Decisions taken 2026-12-10: Mitsuba 3 is skipped
   (architectural mismatch, it ray-traces 3D scenes, not flat 2D images);
   Photivra/engine is a concept reference only (Apache-2.0, TypeScript,
   unproven); hyperframes is dropped (an AI video editor, not an optics library).
   The work is phased E1 to E6, each independently shippable and testable against
   the render harness, all landing in `spektra-core/gpu/`:

   - **E1 Foundations, Film Gate and Vignette.** How effects attach to the
     renderer (pass ordering after the film simulation, parameter-block plumbing,
     preset support, the Quick Access mirror toggles). Film Gate (13 params,
     rounded-rectangle mask, black outside, ratio, rounded corners, softness,
     padding, and the affect-Distortion/Vignette/Bokeh/Coma clipping). The ratio
     list is the ten-entry de-duplicated set decided 2026-12-10 (Original, 135,
     126, 4x5, Academy, 1.85:1, 2.39:1, 2.20:1, IMAX, Cinerama) plus a
     landscape/portrait orientation toggle, recorded in
     `docs/EFFECTS_FAMILY_REFERENCES.md`. Vignette
     (~30 params, darktable superellipse + lensfun focal-length natural falloff +
     mechanical cat's-eye).
   - **E2 Lens Distortion.** Radial barrel/pincushion/moustache, anamorphic twist
     and scale (including mumps), decentering, and the five fisheye projections
     (equisolid, equidistant, stereographic, orthographic, circular), from the
     openfx-misc DistortionModel and the lensfun projection formulae. Establishes
     the coordinate-remap machinery Chromatic Aberration reuses. Design settled
     2026-12-10: the warp runs before the E1 pass (the lens precedes the gate and
     vignette); it is not point-wise, so it reads `destination` and writes a
     tile-local `distortionScratch` that a copy pass returns to `destination`,
     leaving E1 and FormatConvert untouched; warp displacement joins
     `estimateVulkanTileOverlap` as a spatial radius and the shader clamps sample
     coordinates to the tile buffer; the parameter set (~13 fields: on, type, k1,
     k2, cx, cy, squeeze, twist, scaleX, scaleY, ax, ay, focalLength) extends the
     `effectsParams` float buffer; the sampling map is the closed-form `undistort`
     (radial divide + twist rotate + anamorphic scale), each output pixel sampling
     the input at `undistort(output_position)`, so no Newton iteration is needed.
   - **E3 Bokeh.** Centre/edge defocus (opendefocus circle-of-confusion plus
     convolution), aperture blades (openfx-misc DiscBlades: count, curvature,
     rotation), cat's-eye, rim bias, highlight response, and the LensStyle
     aperture forward model (circular/polygonal/donut/cat-eye, defocus and
     diffraction PSFs). The largest phase; establishes the defocus machinery that
     axial CA and Petzval reuse. Design settled 2026-12-11: the pass runs after
     the E2 distortion warp and before the E1 gate/vignette (the lens defocus
     precedes the gate). It is not point-wise, so it reads `destination` into a
     tile-local `bokehScratch` that a copy-back dispatch returns to `destination`,
     the same scratch pattern as E2. There is no depth map, so the circle of
     confusion is driven by radial distance from the frame centre (a
     field-curvature profile): `R(p) = radius * r_norm^fieldPower`, with `r_norm`
     the distance from the frame centre normalised to the half-diagonal, giving
     the sharp-centre / dissolving-corners look. Each output pixel gathers a fixed
     number of samples (a Vogel spiral over the disc, so the cost is independent
     of the radius) and weights each by the aperture shape, the rim bias and a
     highlight response. The aperture is the openfx-misc DiscBlades signed-distance
     model (a disc, or a polygon with `blades` curved blades blended by
     `curvature` and rotated by `rotation`), with a LensStyle donut obstruction
     and a cat's-eye elliptical clip that scales with the pixel's off-axis
     distance. The parameter set (11 fields: on, radius, fieldPower, blades,
     curvature, rotation, catEye, rimBias, highlightResponse, obstruction,
     softness) extends the `effectsParams` float buffer (indices 34..44); the
     gather radius joins `estimateVulkanTileOverlap` as a spatial radius. The
     LensStyle diffraction starburst (an FFT of the aperture) is deferred; the
     highlight response is an independent luminance-weighted kernel reimplementation.
     This establishes the variable-radius defocus machinery that E4 axial CA and
     E6 Petzval reuse.
   - **E4 Chromatic Aberration.** Lateral CA (lensfun TCA model plus darktable
     shift maths, radial and tangential R/B shifts) and axial CA (per-channel
     defocus, colour blur, purple fringe) reusing the E3 defocus machinery.
     Design settled 2026-12-11: the pass runs after the E3 bokeh and before the
     E1 gate/vignette (the lens CA precedes the gate). It is not point-wise, so
     it reads `destination` into a tile-local `chromaticAberrationScratch` that a
     copy-back dispatch returns to `destination`, the same scratch pattern as E2
     and E3. The model has two parts. *Lateral CA* is a per-channel coordinate
     remap in the lensfun TCA spirit: the R and B channels are sampled at
     radially scaled positions about the frame centre, `p_c = centre + (p -
     centre) * s_c(r)`, where `s_c(r) = 1 + amount_c * r^edgeBias` and `r` is the
     distance from the centre normalised to the half-diagonal (the same
     normalisation E2 and E3 use). The `amount_c` for R and B are independent
     (so the split can be asymmetric, matching the lensfun LINEAR/POLY3 kr/kb and
     vr/vb parameters), G stays at 1.0, and an optional tangential term adds the
     ACM-style `2*(a4*y + a5*x)` shear. *Axial CA* is a per-channel defocus that
     reuses the E3 Vogel-spiral gather: each channel gathers with its own radius
     `R_c = axialRadius * r^axialFieldPower`, so the channels come to focus at
     slightly different field positions and produce the purple-fringe / colour-
     blur look. The two parts compose: the lateral remap picks the sample
     position, the axial gather blurs around it. The parameter set (11 fields:
     on, lateralAmountR, lateralAmountB, edgeBias, tangential, axialAmount,
     axialRadius, axialFieldPower, purpleFringe, colourBlur, mix) extends the
     `effectsParams` float buffer (indices 45..55); the gather radius
     joins `estimateVulkanTileOverlap` as a spatial radius. The lensfun POLY3 and
     full ACM models are reference-only; the implemented form is the closed-form
     radial scale plus tangential shear, which covers the visible behaviour
     without the iterative raw-sensel correction darktable uses.
   - **E5 Coma and the Seidel/Zernike engine.** A Zernike/Seidel aberration
     framework built in our own engine, driving the OFX coma group (edge coma,
     field onset/falloff, orientation, tangential spread, RGB scale, shared
     pupil); the same framework gives astigmatism, spherical aberration and field
     curvature nearly for free. The hardest, first-principles phase. Design
     settled 2026-12-13: the pass runs after the E4 chromatic aberration and
     before the E1 gate/vignette (the lens coma precedes the gate). It is not
     point-wise, so it reads `destination` into a tile-local `comaScratch` that a
     copy-back dispatch returns to `destination`, the same scratch pattern as E2
     to E4. The model is the third-order Seidel coma built from first principles:
     the coma wavefront `W = C*H*(x^3 + x*y^2)` on the unit-disc pupil (x, y),
     whose transverse ray aberration is the wavefront gradient `TA = C*H*(3x^2 +
     y^2, 2xy)`, peaking at `3*C*H` on the pupil rim along the x axis. The coma
     point-spread function is the pushforward of the uniform pupil measure under
     TA, so rendering is a Vogel-spiral gather `output(q) = mean_i source(q -
     TA(x_i, y_i))` over the unit disc, a Monte-Carlo estimate of the convolution
     of the source with the coma PSF; the comet shape (dense head at the source,
     sparse tail flaring radially outward) emerges automatically. The pupil x axis
     aligns with the radial direction from the frame centre (plus the orientation
     control), so the tail points radially outward by default. The field profile
     `H = t^fieldPower`, with `t = clamp((rNorm - onset) / (1 - onset), 0, 1)`,
     grows the coma with the distance from the centre (fieldPower = 1 is the
     physical linear-in-H law). The tangential spread scales the TA_y component;
     the RGB scale gives each channel its own coma coefficient (the chromatic
     difference of coma), normalised by `maxK = 1 + 0.5*|rgbScale|`. The coma
     coefficient `C = D / (maxComaTa(spread) * maxK)` divides by the worst-case
     |TA| for the given spread, so the peak displacement is exactly `D = amount *
     radius * H` for every spread and the gather can never push past the tile
     overlap the radius ceiling reserves. The parameter set (10 fields: on,
     amount, fieldPower, onset, orientation, tangentialSpread, rgbScale,
     sharedPupil, radius, mix) extends the `effectsParams` float buffer (indices
     56..65); the gather radius (ceiling 64 px, E4-consistent) joins
     `estimateVulkanTileOverlap` as a spatial radius. Alpha is unmodified
     (sampled at the pixel's own position). The gate-affect flag stays
     forward-declared and unconsumed, consistent with E2 to E4.
   - **E6 Petzval swirl.** The rotational swirl of the vintage Petzval portrait
     lens, implemented as an extension of the E3 bokeh pass rather than a new
     pass: the swirl rotates the bokeh kernel orientation by θ(r) = k·r², part
     of the bokeh convolution itself (a separate pass would double-convolve if
     E3 were also on). E3 already supplies the other two Petzval ingredients
     (field curvature via `fieldPower`, default 2 = the r² Petzval sag; cat's-eye
     via `catEye`); E6 adds only the rotational swirl. Design settled
     2026-12-13: the shader rotates the kernel position `q = offset/R` by −θ
     into `qs` before `apertureWeight()` and the cat's-eye clip (equivalent to
     rotating the aperture shape and the cat's-eye ellipse by +θ); the sampling
     offset `gid + offset` is not rotated. θ is constant per output pixel (it
     depends on the pixel's `rNorm`, not the sample position), so the rotation
     is computed once per pixel. Rim bias is rotation-invariant (`length(q)` is
     preserved), so it needs no change; the swirl does not change the gather
     radius, so `estimateVulkanTileOverlap` is unchanged. The parameter set
     (2 fields: on, strength) extends the `effectsParams` float buffer (indices
     66..67); strength is the rotation at the field edge in degrees
     (−180..180). The swirl is a sub-control of the bokeh pass: it only has
     effect when bokeh is on, which is physically correct (the swirl is a
     bokeh phenomenon). No new pass, scratch buffer, descriptor set or overlap
     term. The research and the real-lens defaults are in
     `docs/EFFECTS_FAMILY_REFERENCES.md`.

17. **The film-body effects family (light leaks, dust and scratches, sprocket
    holes).** Scope confirmed 2026-12-12: three new effect categories that model
    film-body, film-handling and presentation phenomena, the sibling of item 9's
    lens framework. Where item 9 models what the lens does to the light, this
    family models what the film body, the handling and the film strip itself do.
    All three are to be as physically based as possible, built from published
    research and standards rather than borrowed open-source material, and all
    follow the E1 to E4 wiring pattern (parameter-block plumbing, a mapped
    scratch parameter buffer, the spatial radius joined into
    `estimateVulkanTileOverlap`), landing in `spektra-core/gpu/`. Each is
    independently shippable and testable against the render harness. The research
    for each is recorded inline below and joins `SOURCES.md` in the same commit
    as its implementation, per the provenance discipline.

    - **F1 Light leaks.** A light leak is stray light entering the light-tight
      camera chamber through a gap (a worn seal, the back door, the cassette),
      adding exposure to the film and fogging it. The physical model is
      sensitometry: the leak adds a spatially varying stray-light field to the
      scene exposure, `E_total = E_scene + E_leak(x)`, and the film's
      characteristic (H&D / D-log E) curve maps the total to density, with
      base-plus-fog as the floor. There is no dedicated light-leak research
      paper; the model is built from sensitometry principles (Hurter and
      Driffield's characteristic curve) and the well-documented practical
      archetypes, and the plan says so plainly rather than overclaiming a
      source. Design settled 2026-12-12: the leak is added in the **exposure
      domain**, before the film's tone response, so it interacts with the
      stock's curve (a high-contrast stock clips the leak differently from a
      low-contrast one), which is the physically correct placement. The
      controls: an amount (how much light comes in from the edges), a type (from
      a veiled colour leak due to improper sealing to a harsh burning edge like
      the start or end of a film roll), a seed to make the shape easily
      changeable, and a base colour via a standard colour picker like the
      halation one. A preset dropdown sits at the top, right below the enable
      button, populated with the common light-leak archetypes rather than film
      stocks (a light leak is a camera-body phenomenon, not an emulsion one):
      veiled seal leak, cassette/back edge burn, start-of-roll flash burn,
      hinge-side streak, and full-frame fog wash. Each archetype seeds a shape,
      falloff and colour temperature; the stock still shapes how the leak
      renders through its response curve.
    - **F2 Dust, scratches and hairs.** Two physically distinct classes.
      *In-camera* dust and hairs sit in the film gate or on the film during
      exposure and occlude light, a multiplicative darkening that renders as
      dark marks. *Post-development* scratches and abrasions are surface damage
      to the developed emulsion that scatters scan light, an additive
      brightening that renders as white marks. The research is strong here:
      Ivanova, Williamson and Henderson 2023, "Simulating analogue film damage
      to analyse and improve artefact restoration on high-resolution scans"
      (Computer Graphics Forum 42(2), arXiv 2302.10004), gives physically
      motivated per-artifact models for high-resolution scans; the
      AbsoluteDegradation pipeline (arXiv 2607.02131) models scratches with a
      physically grounded width (5 to 40 micrometres) and a sinc²-Gaussian
      hybrid kernel standing in for the Fraunhofer diffraction point spread of a
      narrow slit, and splits polarity bright (emulsion abrasion) against dark
      (surface contamination); and the scratch-iridescence work (arXiv
      1705.06086) covers wave-optical diffraction if the spectral sheen is
      wanted later. Design settled 2026-12-12: one effect with a **stage**
      control (in-camera or post-development) that sets the polarity and domain,
      plus an optional "both" mode so the two classes can coexist, a seed to
      quickly change the appearance, and density and size controls. Hairs get an
      independent rim sub-option (on/off, count, which edge), modelling hairs
      stuck in the film gate during loading and unloading.
    - **F3 Sprocket holes and film edge.** The 135 format's perforation geometry
      is exact and standardised: KS-1870, pitch 4.750 mm, perforation 2.794 mm
      wide by 1.981 mm high (a rounded rectangle), film width 34.98 mm, with
      about eight perforations spanning the 36 mm frame length along each edge
      (36 / 4.75 ≈ 7.6), fact-checked 2026-12-13 against SMPTE 56-2005, the
      Kodak 135 specifications and the ISO 1007 preview geometry. (ISO 491 is
      motion-picture DH/BH, not this format.) This is a standards problem, not a
      research-paper problem. Design settled 2026-12-12: a **separate category**
      from the E1 film gate, which masks the image; F3 renders the film strip's
      transport features in the edge margin outside the image area, turning the
      gate's black border into a film strip, and can carry edge markings (frame
      numbers, edge codes) as a later extension. 135 (KS-1870) is the only
      format for the first cut; other gauges (120, 110, motion-picture KS/BH)
      are a later extension.

12. **Retire the CPU render path.** Decision of 2026-12-10: the GPU render path
    is the source of truth, the CPU path is no longer a parity oracle, and it is
    to be removed from the project once nothing depends on it. The final render
    already runs GPU-only (every `sp_chain_create` in `filter_loop.c` sits behind
    `#ifndef SPEKTRAFILM_GPU_RENDER`), but the CPU path is not dead yet. What
    still uses it, and what the removal has to deal with:
    - **The shipping build.** `hosts/ps8bf/CMakeLists.txt` still compiles and
      links the whole engine (`SF_CORE`: `spektra_core.c`, `spektra_sim.c`, the
      shims, `sim_port/sp_chain.c`, `sp_color.c`, `sp_params.c`). The preview has
      a CPU fallback: `sf_gui_imgui.cpp` calls `sf_preview_render` whenever the
      GPU preview returns NULL, and that call is not gated. `plugin_main.c` also
      registers the engine's parallel loop runner via `sf_parallel_install`,
      ungated. Removal means dropping `SF_CORE` from the build, removing the
      preview fallback (or replacing it with a GPU-only error), and removing the
      parallel-loop registration.
    - **The byte-parity gate.** `hosts/ps8bf/test/run.sh` compiles
      `filter_loop.c` without `SPEKTRAFILM_GPU_RENDER` and compares the mock host
      byte-for-byte against `tools/refrender`. With the CPU path gone that
      comparison disappears; the automated validation becomes the GPU render test
      (`spektra-core/gpu/test/run_render_test.sh`), which checks the GPU path runs
      and produces output but holds no byte reference. The "is it correct"
      guarantee then rests on the GPU render test and our own golden-image
      review; the optional OFX reference check (item 5) is an extra sanity
      check, not a gate. This is a real shift from measured byte-parity to
      runs-plus-golden-image checks, and it is the intended consequence of
      making the GPU path the product.
    - **The reference tooling.** `tools/refrender` (built by
      `spektra-core/Makefile`), `tools/parity/parity.py` and
      `tools/edge_overshoot.py` all run on the CPU chain and go with it.
    Lands before the remaining Effects phases (E5, E6), coupled with the data
    consolidation in item 16 (decision of 2026-12-11); the release documentation
    pass still describes a GPU-only tree.

16. **Data consolidation and CPU-path retirement (restructuring).** Decision of
    2026-12-11: before the remaining Effects phases (E5, E6) land, vendor the
    data the GPU path needs and retire the CPU render path (item 12), dropping
    both data submodules. This reverses item 12's original ordering, which had it
    landing after the Effects family; the GPU path is the source of truth, so the
    CPU path and its data dependencies come out first.

    The GPU path's data already comes from the OFX submodule, not the darktable
    one. `generate_profile_curves.py` reads the profile curves, the
    `bandpass_hanatos2025`, the Hanatos spectral LUT (`irradiance_xy_tc.npy`),
    the filters and the standards through `SPEKTRAFILM_DATA_DIR`, which both build
    routes point at the OFX submodule's `Resources/data`. The darktable
    submodule's only GPU-path contribution is `spectra_lut.f32`, used as a
    delivery mechanism (decision D4: the provider maps the renderer's
    `SpektraHanatos2025Spectra.f32` request onto the pack asset and strips the
    SFS2 header, saving ~11.9 MB of double-embedding); the pack's `profiles/*.json`
    and `pack.json` are read only by the CPU path. Once the CPU path is gone
    (item 12), the darktable submodule has no remaining consumer.

    The work, re-ordered on 2026-12-11 into three steps. This supersedes the
    original seven-step split: the CPU-path retirement, the parameter-block
    decoupling and the gate rebase merge into a single step, because keeping the
    CPU path alive between steps is wasted work.

    - **Done: vendor the OFX data tree** into the repo, following the beta04
      vendoring under `spektra-core/gpu/data/arctic2026beta04/` as the model,
      with a provenance README. Cite `andreavolpato/spektrafilm` as the origin
      in `SOURCES.md`: the data is Andrea Volpato's, verified byte-for-byte
      against his repo (the 28 top-level profiles, 17 filters and spectral LUT
      match commit `c4f2d23`, 2026-05-15; the 28 archive profiles match
      `26eabba`, 2026-04-29). It is a GPL v3.0-era snapshot taken before his
      2026-05-28 re-licensing to CC BY-SA 4.0, redistributed by the OFX tree
      (GPL-3.0, Aedan Diez); the spectral LUT is additionally bit-identical to
      the CC BY-SA 4.0 darktable pack. All licences in play are compatible with
      this project's GPL-3.0-or-later. Decision: vendor the OFX-layout files,
      not Andrea's original layout, because the generator is written against the
      OFX tree and the pinned OFX commit is the more stable dependency; Andrea's
      repo is cited as the origin. The `standards/` folder is deliberately not
      vendored (decision D7): the Academy printer-density CSVs are licensed, so
      the generator degrades gracefully and emits
      `kSpektraAcademyPrinterDensityEnabled = false`. (Commit `68bda16`.)
    - **Done: repoint the generators and the build routes** at the vendored
      data. Keep build-time generation (decision of 2026-12-11): the `.f32`
      LUTs stay generated at build time from the vendored data rather than
      committed, so `generate_profile_curves.py` remains the single source of
      truth and a stale LUT cannot drift from the data. Python is a build
      requirement on both the Linux and the Windows/MSVC routes either way
      (`CMakeLists.txt` requires `Python3` with numpy/scipy/colour-science at
      configure time), so this adds no new dependency. (Commits `bdf4f38` and
      `d79a369`; `tools/sync_pack.py` goes with Step B.)
    - **Step A: retire the CPU render path (item 12)**, with the forced gate
      updates in the same commit. Remove the `SF_CORE` engine TUs, the preview
      fallback, `sf_parallel_install`, the `sp_chain`/`spektra_sim` coupling and
      `sf_params_to_chain`; move the halation sigma and the film-format gauge
      host-side (`sf_`-prefixed, single source of truth, not duplicated). The
      one real complication is that the host parameter block is coupled to the
      CPU engine's headers (`params.h` includes `sp_chain.h`, which includes
      `spektra_sim.h`); decouple it first by moving the few constants it needs
      host-side. Update `build-mingw.sh` (warning baseline 5 to 0) and `run.sh`
      (drop the CPU half) in the same commit, since retiring the CPU path is
      what makes those baselines change; the gates must pass before any commit.
      The GPU render test is the safety net.
    - **Step B: drop the pack derivation and both data submodules.** Resolve the
      GPU render test's ten-OFX-shader GLSL dependency first (the shipping build
      embeds committed SPIR-V, but `run_render_test.sh` recompiles the ten OFX
      shaders from the submodule's GLSL), then drop `tools/sync_pack.py`,
      `merge_bandpass_hanatos2025.py`, `PACKDIR`, `sf_assets`, `pack.rc`,
      `asset_ids.h`, `pack_list.h` and both `.gitmodules` entries; repoint
      `run_render_test.sh` and rework `package-for-windows.sh`.
    - **Step C: the provenance ledger.** Update `SOURCES.md` and
      `THIRD-PARTY-NOTICES.md` in the same commit: remove the darktable
      submodule, record the vendored data with its Andrea Volpato attribution
      travelling with the files, state plainly that the `standards/` folder is
      deliberately absent (decision D7), and update `CONVENTIONS.md`'s "Data and
      submodules" rule. Also fix the stale "Direct3D 11" string in the About
      modal (`sf_gui_imgui.cpp:2288`), which still reads "on Direct3D 11" even
      though the GUI has run on the ImGui Vulkan backend since the phase 4
      cutover; correct it to "on Vulkan."

    Lands before the remaining Effects phases (E5, E6). The repo grows by the
    size of the vendored data (profiles, filters and the Hanatos LUT, on the
    order of 15 to 20 MB), a deliberate trade of size for self-containedness.

    A related decision was deferred rather than part of these steps; it was
    taken on 2026-12-12 and has since landed: remove the vendored darktable
    tree (`spektra-core/third_party/darktable/`) and all the dead code around
    it, since nothing compiled references it. The removal took the darktable
    tree, the two orphaned tests (`spektra-core/tests/blur_test.c` and
    `unsharp_test.c`), `tools/gen_mallett_basis.py`, the
    `upstream/spektrafilm-rs` fetch and the orphaned shims
    (`spektra-core/shims/common/`, `dt_stubs.c` and the `portability/`
    glib/json/stdio stubs) with it; `pc_json.h` and `assets.h` stay, as
    `preset.c` and the GPU resource loader still use them. The Mallett 2019
    basis is independent of the tree: the GPU path computes it from the
    colour-science library (`generate_profile_curves.py`,
    `colour.recovery.MSDS_BASIS_FUNCTIONS_sRGB_MALLETT2019`), not from the
    baked `spektra_mallett_basis.h`, so removing the tree did not remove the
    Mallett 2019 conversion method. The GUI credit string was re-attributed to
    Mallett and Yuksel (2019) and colour-science. Colour-science (BSD-3-Clause,
    a build-time tool that is not redistributed) is recorded in the provenance
    ledger (Step C), with the Mallett and Yuksel (2019) citation for the basis
    numbers.

18. **The effects GUI (hierarchical wiring of the effects family).** Scope
    confirmed 2026-12-12: a dedicated phase that wires the whole effects family
    (items 9 and 17) into the dialog, so the GUI grows as a structured hierarchy
    rather than nine more sections tacked onto the end of the scrolling settings
    column. It lands after all the effects implementation, once every parameter
    that needs exposing exists, and before the final documentation phase, so the
    wiring is done against a complete picture. The existing sections are left
    exactly as they are; this phase adds the effects hierarchy alongside them.
    The effects are GPU-only, so the bridge maps the parameter block straight to
    the render params; the E1 to E4 parameters already exist in the block and the
    F1 to F3 parameters arrive with their own implementations, so this phase is
    the dialog side of the wiring.

    - **The hierarchy.** "Effects" becomes a top-level collapsing header, a peer
      of Halation, Grain and the rest. Inside it the effects are grouped into
      categories, and each individual effect is a collapsible section in the same
      style the dialog already uses, its knobs and dials hidden until it is
      expanded. Every effect carries its own enable checkbox at the top of its
      section, matching the "Enable halation" pattern; when an effect is off, all
      of its settings grey out.
    - **The categories.** Grouped by where the phenomenon sits in the imaging
      chain. *Lens effects* (what the lens does to the light): Vignette, Lens
      Distortion, Bokeh, Chromatic Aberration, Coma, Petzval swirl. *Camera body
      effects* (what the camera body does): Film Gate, Light leaks. *Film
      handling and presentation* (what the film strip picks up): Dust, scratches
      and hairs; Sprocket holes and film edge. Film Gate and Vignette share the
      E1 pass but are separate effects with separate enable flags, so they are
      exposed separately and land in different categories.
    - **The strength slider.** Artistic effects may carry a single strength
      slider running 0 to 2, default 1, reading as 0% to 200%: an advanced
      transparency control that scales the whole effect and can be pushed past
      100% for an exaggerated look. Light leaks are the primary example. Effects
      whose amount is physically meaningful (a vignette's aperture falloff, a
      distortion's coefficients) expose their natural controls instead. Which
      effects carry the slider is decided per effect during the phase, "if it is
      pertinent".

     **Done 2026-12-13.** The hierarchy landed as the last group of the
     settings column, a peer of the existing sections, which are untouched:
     Effects > Lens effects (Vignette, Lens distortion, Bokeh, Chromatic
     aberration, Coma, Petzval swirl), Camera body effects (Film gate, Light
     leaks), Film handling and presentation (Dust, scratches and hairs;
     Sprocket holes and film edge). Each effect is a collapsing section with
     its enable checkbox at the top; its rows grey out while it is off, and
     the hairs rows nest under both the dust enable and the hairs enable,
     matching the renderer, where hairs only render under the dust flag. The
     gate ratio set is the aspect-ratio table of `docs/EFFECTS_FAMILY_REFERENCES.md`;
     slider ranges and defaults mirror `sf_params_init()` and
     `sf_params_validate()` exactly; the seeds follow the grain_seed precedent
     (0..1,000,000). The strength-slider decision, per the bullet above: no
     effect carries a second 0..2 strength multiplier. Every artistic effect
     already has its own strength knob (light leaks' amount, chromatic
     aberration's and coma's mix), so a transparency multiplier on top would
     be a redundant dial, and pushing light leaks past amount 1 would re-open
     the committed F1 parameter semantics; the natural controls are exposed
     instead, which the bullet explicitly allows.

### Complete milestones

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
   pinned OFX submodule data (decision of 2026-12-09). Both Linux gates are
   green: the mingw build is at the 5-warning baseline and the harness stays
   byte-identical to `refrender` on the CPU path. The phase 4 in-host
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

   The Effects family (item 9) is the largest remaining piece of the parity work.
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

The last phase, done once the development work above lands. Mostly documentation
and editorial work, plus the closing validation, best done at the end. The
version bump is decided here (item 11), not before.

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
   positioning note above). It is most useful for the Effects family (item 9),
   as a way to sanity-check our lens effects against the real thing they are
   inspired by. Needs a Windows GPU capture (`SpektraVulkanCopyHarness`, which
   ships in the vendored `upstream/spektrafilm-ofx` submodule) and an image-diff
   reporter in `tools/parity/`. The capture runs on the project's own Windows
   box, so this is not blocked on hardware.
6. **Granular surface reconciliation.** The rows the parity inventory marks
   `Partial`, plus the granular controls the `ROADMAP.md` banner of 2026-10-14
   queued: the full halation set, grain micro-structure beyond what the CPU path
   models, the physical lens model behind camera optical blur at scan time.
   Each is a small piece of upstream behaviour the engine approximates. Needs a
   pass per row to say whether the difference is in the port or in the
   reference model itself, since only the first is something we can change.
11. **Release documentation pass.** The last phase of the GPU milestone, done
    once the cutover (phase 4 of `docs/VULKAN_GPU_PLAN.md`) lands and the
    release is cut. Two jobs. First, update every document for the release -
    `ARCHITECTURE.md`, `BUILDING.md`, `CONVENTIONS.md`, `USER_GUIDE.md`, the hub
    `README.md`, `CHANGELOG.md` and the version banners - so they describe the
    shipped GPU path rather than the CPU path and the D3D11 dialog. Second, move
    `ROADMAP.md` from the project root into `docs/`, where it belongs as the
    historical record it now is, and fix the references to it across the tree.
    The version number is a decision to make here, not a foregone conclusion:
    **0.3.0** is the honest number while the GPU path is new, and **1.0.0** is
    the right number only once the GPU path has proven itself in real use.
    Record the choice and its trigger here when it is made.
13. **Process-negative documentation corrections.** The GPU renderer already
    implements process negative (mode 2) as a distinct path
    (`makeProcessNegativePaperWeights` in `SpektraVulkanRenderer.cpp`, mapped
    straight through in `sf_gpu_params.cpp`), so the old claim that Scan negative
    and Process negative render identically is stale. Three places carry it and
    need a pass: `docs/USER_GUIDE.md`, `hosts/ps8bf/README.md` and the
    `docs/PORT_PARITY_ROADMAP.md` banner. Folds into the final documentation
    phase.
14. **Mode-2 render validation (optional).** The GPU path's process negative is
    implemented but not covered by an automated render test. A small case in the
    GPU render test confirming mode 2 differs from mode 1 would make the claim
    measured rather than assumed. Optional; lands in the final phase.
15. **Update the hub README for the project's identity.** The root `README.md`
    is the public face of the repo and will need a pass once the development
    plan lands. Update it to reflect what the project is now (a stand-alone
    project, see the positioning note above, not an OFX-parity port) and where
    it draws inspiration and sources from, so the intro and the "Original
    projects used and referenced" section match the project's current state.

    Also add a short "References" / "Scientific background" section near the
    bottom, after "Original projects used and referenced". List the specific
    research papers where they exist (LensStyle, arXiv 2609.04939, for now);
    state plainly that the rest of the lens effects are standard lens design
    optics (Seidel/Zernike/Petzval, the falloff laws) with no single source
    paper, optionally citing one or two standard references; and point to
    `SOURCES.md` as the authoritative per-effect ledger. The README stays a
    curated highlight and `SOURCES.md` the complete record, so the two cannot
    drift.

## To establish

Gaps in what we know, phrased as the work that closes them.

- **Whether the mid-tone DIR coupler band is intended behaviour.** At a
  full-contrast edge the adjacency band is +3.2 % median, which is physical. At
  a shallow mid-tone boundary the same stocks lift by tens of percent and hold
  the dark side down by more, which is what makes a rim visible in a normal
  picture. The measurement is done and reproducible
  (`docs/DIR_COUPLER_EDGE_FINDINGS.md`); what is missing is a comparison
  against something other than our own engine, since `tools/refrender` embeds
  the same code and cannot judge it. The optional OFX reference check (item 5)
  would provide such a comparison as a side effect.

## Out

- **Video, motion picture, temporal grain animation.** The host is a still
  image filter; `grainAnimate` has nothing to animate across.
- **HDR scene output.** Outside the SDR, space-preserving contract. The 32-bit
  float path that exists is a sample-mapping convenience, not a target.
- **The synthetic grain shader.** About a thousand lines of GPU Monte-Carlo with
  no CPU reference, so a faithful port is not practical
  (`docs/GRAIN_SYSTEM_ROADMAP.md` §Phase 3).
- **A WASM/PhotoCraft host.** Removed 2026-10-12; the rationale is kept in
  `ROADMAP.md` §7 as historical only.
- **APD printer-timing spectral calibration.** Decided 2026-12-08 not to
  pursue (decision D7 in `docs/VULKAN_GPU_PLAN.md`). The toggle exists and does
  per-channel trim, but the calibrated neutrality needs the licensed
  `st2065-2a-2020.csv` / `st2065-2b-2020.csv`, and the data's use is too limited
  in both the OFX plug-in and this port to be worth the licensing effort. The
  stub stays with APD disabled and zero-filled tables; the CSVs are not
  committed. Revisit only if the use case expands.