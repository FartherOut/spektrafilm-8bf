# Upstream sources

Where every external code/data source lives, how it is vendored, and what it
is used for. Two mechanisms: **vendored into the tree** for what the build
reads directly (the film data, the OFX compute shaders, and the third-party
trees under `spektra-core/third_party/` and `hosts/ps8bf/third_party/`), and
**`tools/fetch-sources.sh`** for upstream trees that are consulted when
porting instead of compiled (git-ignored, cloned on demand).

What each of those sources' licences requires of a distribution — the attribution
blocks, notices and full texts that must travel with the plug-in — is collected in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md). This file is about where things
come from; that one is about what we owe for them.

## Provenance discipline

Every external source this project vendors, derives from, or consults is
recorded here, and every licence obligation it carries is recorded in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md). Sources fall into three
categories:

- **Vendored or derived**: code or data copied into the tree (vendored-by-file
  third-party trees, the film data, the OFX compute shaders). These ship in the
  binary, so their notices travel with it.
- **Reference-only**: trees consulted when porting or reimplementing, never
  compiled or shipped. Some are fetched by `tools/fetch-sources.sh` (pinned);
  the Effects-family references below are consulted on demand and not vendored.
  Their redistribution conditions are not triggered, but the model or formula is
  acknowledged.
- **Published science**: standard optics or mathematics with no single
  authoritative codebase, such as Seidel and Zernike aberration theory.
  Reimplemented from first principles; the science is public domain.

Detailed research for a phase lives in its `docs/` document (for the Effects
family, `docs/EFFECTS_FAMILY_REFERENCES.md`); this file indexes the sources and
links in. When a phase that uses external sources is complete, its ledger
entries are updated in the same commit, before the next phase starts.

## Data submodules (removed)

The two build-input submodules this project once pinned, `darktable-spektrafilm`
(the film packs) and `spektrafilm-ofx` (the OFX plug-in), are gone, removed as
part of the restructuring (`docs/DEVELOPMENT_PLAN.md` item 16). Their
build-relevant content now lives in the tree: the profiles, filters and spectral
LUT are vendored under `spektra-core/gpu/data/spektrafilm/` (see "Vendored GPU
data" below), and the ten OFX compute shaders under `spektra-core/gpu/shaders/`
(see "Vendored GPU shaders" below). The OFX plug-in's reference guide was also
the adaptation source for parts of `docs/USER_GUIDE.md`, which carries the
attribution itself. The reference-only upstreams below are unaffected; nothing in
the build reads them.

## The film data is vendored; the LUTs are generated at build time

The film/paper profiles, optical filters and spectral LUT the renderer consumes
are vendored in the tree at `spektra-core/gpu/data/spektrafilm/` (see "Vendored
GPU data" below), not derived from a submodule. The `.f32` LUTs the shipping build
embeds are generated at build time from that vendored data by
`generate_profile_curves.py`, which keeps the generator as the single source of
truth (`docs/DEVELOPMENT_PLAN.md` item 16, the build-time-generation decision of
2026-12-11).

The earlier scheme is retired: `tools/sync_pack.py` used to derive
`spektra-core/data/pack` from the darktable submodule's pristine pack, folding in
the OFX archive's per-stock `bandpass_hanatos2025`. The bandpass data now ships
as the vendored archive profiles and is read directly, so there is no separate
derivation step and no `pack.stamp`.

Divergence note (2026-12-22): the generator no longer takes its stock set and
order from the hardcoded legacy list `tools/ofx_stock_lists.py`. Both now come
from a scan of the vendored profiles directory (`tools/data_stock_lists.py`, our
own module), shared by the generator, `gen_stock_lists.py` and
`gen_ofx_stock_order.py`, so the dropdowns, the profile tables and the bridge
cannot drift apart and a new profile JSON is picked up at the next build with no
list to edit. `ofx_stock_lists.py` stays in the tree as provenance only; nothing
in the build imports it. The generator's own header records the divergence; it
was already diverged in behaviour before this change (the `bw` channel model,
the monochrome grain flag and the Academy Printer Density removal each modified
it), with the changes tracked here and in the commit log.

## Lenswright lens data is derived and vendored

The JSON-driven lens library is a separate, lenswright-derived data set at
`spektra-core/gpu/data/lens_profiles/`; it is not part of Andrea Volpato's
upstream `data/spektrafilm/` film/paper pack. One lenswright single-lens or
family JSON record is copied manually into that folder and the build generates a
compiled C++ table. The tracked set currently contains three version 1 records:
the Leica Summicron-M 35 mm f/2 ASPH., the G-CLARON WA 210, 240 and 270 mm
family, and the Zeiss Planar T* 1.4/50 ZF. The Leica, G-CLARON WA and Zeiss
Planar records cite their manufacturers' technical data. The raw datasheets and
lenswright's trace/fit reports remain outside this repository. The profile data
carries the lenswright CC BY-SA 4.0 notice and the manufacturer and
FartherOut/lenswright attributions recorded in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md) and in the data folder's
`README.md`. Lenswright's vector approach is adapted from stockwright; its
separate film/paper profile schema and Andrea Volpato's film/paper data notices
are not part of this lens data. Compatibility references are recorded in
§§3–4 and §14 of the notices.

## Build-time colour-science dependency

`generate_profile_curves.py` — the generator that produces the profile-curve
tables and the spectral LUTs the shipping build embeds — is built on the
[colour-science](https://github.com/colour-science/colour) Python library
(BSD 3-Clause, © 2013 Colour Developers, a NumFOCUS sponsored project). It uses
colour-science for the spectral machinery the profiles need: the CIE 1931
standard observer, illuminants and light sources, blackbody spectra, the log
encoding/decoding curves for the camera log formats (ARRI LogC, Blackmagic Gen 5,
DaVinci Intermediate, Log3G10, SLog3, Canon Log, V-Log, ACEScc/cct), the
colour-space conversions and chromatic adaptation, and the Mallett 2019 sRGB
reflectance basis (`colour.recovery.MSDS_BASIS_FUNCTIONS_sRGB_MALLETT2019`). The
build requires numpy and scipy alongside it; CMake checks that all three import
at configure time, with no committed fallback and no version pin.

colour-science is a build-time tool only: it runs on the build machine and is
never linked into, copied into or shipped with the `.8bf`. Its BSD 3-Clause
redistribution conditions are therefore not triggered at ship time (see
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md) section 12).

The Mallett 2019 basis numbers themselves are published data, not
colour-science intellectual property: Ian Mallett and Cem Yuksel, "Spectral
Primary Decomposition for Rendering with sRGB Reflectance", Eurographics
Symposium on Rendering, 2019, <https://doi.org/10.2312/SR.20191216>. The GPU
path computes the basis from colour-science at build time and embeds the result
in the generated profile-curve tables; the renderer reads those tables (its
`makeMallettRawMatrix()`), so nothing in the shipping binary depends on
colour-science or on the `spektra_mallett_basis.h` that has since been removed.

## Attribution, as upstream asks for it

The film data is Andrea Volpato's spektrafilm data, vendored unmodified (see
"Vendored GPU data" below). The author asks to be credited by name and by the
canonical source URL, and the licence notice travels with the data: the 28
top-level profiles and the neutral print filter database are the CC BY-SA 4.0
refit (their own metadata states the licence, and Andrea's unmodified preamble
is vendored alongside); the archive profiles and part of the filter data are a
GPL v3.0-era snapshot, and the spectral LUT is carried under CC BY-SA 4.0. The
full licence situation is recorded in [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md)
section 2b. Because the data is vendored as-is, there is no modification note.

The ImGui About modal gives the author, the URL and the licence; the host's
plug-in About selector is deliberately just a pointer to it.

Upstream's `CITATION.cff` also records Andrea Volpato's affiliation as **KTH Royal
Institute of Technology, Sweden**. That is bibliographic metadata for citing the
project in academic work — its `preferred-citation` entry omits the affiliation,
and the credit line the file asks plug-ins to show is only an acknowledgement of
`spektrafilm` — so it is noted here rather than taking a line in the dialog. The
acknowledgement it does ask for by name, "spectral film modelling powered by
spektrafilm", is the first line of the About dialog's acknowledgements.

## Reference-only trees (git-ignored, `tools/fetch-sources.sh`)

Consulted when porting rather than compiled; nothing in the build reads them,
so they are not pinned in git.

| Path | Upstream | What it is |
|---|---|---|
| `upstream/spektrafilm` | <https://github.com/andreavolpato/spektrafilm> | The original Python reference implementation (v0.3.4): `runtime/stages/*`, `model/*`, LUT creator. See `docs/EFFECTS_FAMILY_FINDINGS.md`. |
| `upstream/vkdt` | <https://github.com/hanatos/vkdt> | Origin of the Hanatos sensitivity model (`src/pipe/modules/filmsim/`). |

## Effects-family references (consulted, not vendored)

The Effects family (`docs/DEVELOPMENT_PLAN.md` items 9 and 17) reimplements lens
and film-body effects from published optics, published damage models and
open-source references. None of these sources is vendored, compiled or shipped;
each is a reference we study and reimplement against, so no redistribution
condition is triggered. The full mapping, licence gate and per-formula
provenance are in
[`docs/EFFECTS_FAMILY_REFERENCES.md`](docs/EFFECTS_FAMILY_REFERENCES.md); this
section indexes the sources and the phase that uses each.

| Source | Licence | Used for |
|---|---|---|
| openfx-misc (`Distortion/`, `DiscBlades/`, `ConvolveCImg`, `ZDefocusCImg`), NatronGitHub | GPL-2.0-or-later | E2 distortion model (Nuke radial, anamorphic, decentering), implemented in `SpektraDistortion.comp`; E3 aperture blades (DiscBlades signed-distance model), implemented in `SpektraBokeh.comp`; FFT convolution, depth defocus. |
| lensfun (`lfDistortionModel`, `lfTCAModel`, `ApplyColorModification`) | LGPL-2.1 | Source of the lens-profile fits: the measured coefficients are fitted to the E2 undistort family (the projection formulae themselves are not shipped); E1 physical vignetting (cos^4 natural falloff); E4 lateral CA (TCA radial scale, implemented in `SpektraChromaticAberration.comp`). |
| darktable (`src/iop/vignette.c`, `cacorrect.c`, `cacorrectrgb.c`, `borders.c`, `crop.c`) | GPL-3.0 | E1 vignette superellipse falloff and gate mask maths; E4 CA shift model (reference-only: the implemented form is closed-form, not the iterative raw-sensel correction). |
| purzos-ofx (fisheye, CA plugin) | MIT | E2 barrel/pincushion remap sanity check; E4 radial RGB fringing (reference-only). |
| opendefocus (`bokeh-creator`, `circle-of-confusion`) | EUPL-1.2 | E3 lens-accurate GPU defocus and circle-of-confusion; the E3 radial field-curvature CoC profile stands in for the depth-driven formula, as the opendefocus "direct map" mode does without camera data. |
| LensStyle (arXiv 2609.04939, ECCV 2026) | CC BY 4.0 | E1/E3/E6 cat-eye aperture clip; E3 aperture forward model (donut obstruction, energy-conserving `B = A / sum A` normalisation), implemented in `SpektraBokeh.comp`; defocus/diffraction PSFs. |
| Liu, Geng, Liu and Klette, "Star-effect simulation for photography" (Computers & Graphics 61, 2016) | consulted only (no code or text reproduced) | A dedicated starburst/diffraction-simulation paper, cited by LensStyle as prior physical-simulation work (no released implementation). Identified via LensStyle's reference list; a pointer for a future starburst phase (deferred from E3). |
| Photivra/engine (`pupil-vignetting.ts`) | Apache-2.0 | E1/E3 cat's-eye and pupil-vignetting concept reference only. |
| stosifian/Aberrations | none (approach only) | E5 Zernike-expansion approach to first-order aberrations. |
| Published Seidel/Zernike/Petzval optics | public-domain science | E5 coma (third-order Seidel wavefront and transverse aberration, implemented in `SpektraComa.comp`); astigmatism, spherical aberration; E6 Petzval swirl (rotational kernel orientation θ = k·r², implemented in `SpektraBokeh.comp`), with the field-curvature and cat's-eye ingredients already supplied by E3. |
| Ivanova, Williamson and Henderson, "Simulating analogue film damage to analyse and improve artefact restoration on high-resolution scans" (Computer Graphics Forum 42(2), arXiv 2302.10004) | consulted only (no code or text reproduced) | the F2 dust and scratch models (physically motivated per-artifact models for high-resolution scans), once implemented in `SpektraFilmBody.comp`; F2 was removed before the 0.3.0 tag on 2026-12-15 (`docs/DEVELOPMENT_PLAN.md` §Out). |
| AbsoluteDegradation (arXiv 2607.02131) | consulted only (no code or text reproduced) | the F2 scratch width (5 to 40 micrometres), the sinc²-Gaussian hybrid kernel standing in for the Fraunhofer diffraction point spread of a narrow slit, and the bright (emulsion abrasion) versus dark (surface contamination) polarity split, once implemented in `SpektraFilmBody.comp`; removed with F2 on 2026-12-15. |
| Scratch-iridescence diffraction work (arXiv 1705.06086) | consulted only (no code or text reproduced) | a pointer for F2's deferred spectral-sheen extension (wave-optical diffraction); never implemented, and removed with F2 on 2026-12-15. |
| KS-1870 135-format geometry, via SMPTE 56-2005, the Kodak 135 specifications and the ISO 1007 preview geometry | standards data, consulted and not redistributed | the F3 perforation geometry (pitch 4.750 mm, perforation 2.794 x 1.981 mm rounded rectangle, film width 34.98 mm, image 36 x 24 mm), once implemented in `SpektraFilmSprocket.comp`; F3 was removed before the 0.3.0 tag on 2026-12-15, and no standard text or data files are reproduced. |

The darktable rows refer to the upstream darktable tree
(<https://github.com/darktable-org/darktable>) read at research time; this is
distinct from the darktable **spektra stage** that was once vendored at
`spektra-core/third_party/darktable/` and has since been removed (see
`THIRD-PARTY-NOTICES.md` section 1). Mitsuba 3 and hyperframes were evaluated
and skipped or dropped; see the licence gate in
`docs/EFFECTS_FAMILY_REFERENCES.md`.

## Vendored by file (not a submodule)

- `hosts/ps8bf/third_party/imgui/` — Dear ImGui (MIT), vendored as the **complete
  v1.93.0 release tree**: 304 files copied in with the upstream `.git` removed, so
  there is no gitlink and no build-time fetch (decision D4, `docs/GUI_ROADMAP.md`).
  Upstream is <https://github.com/ocornut/imgui>, pinned to the `v1.93.0` tag —
  commit `c1aaac65e896a45f81f47a4d68f9959e0f86c859` (a lightweight tag, so the tag
  *is* that commit; 2026-10-14, `master` branch, not `docking`). `IMGUI_VERSION` in
  `imgui.h` reads `"1.93.0"`, and `diff -r` against a checkout of that commit
  leaves only the two patched files below: every other file is byte-identical.

  **Two files are patched**, each marked `[SPEKTRAFILM PATCH]` where it stands, and
  both for the same reason — keeping the static import table to the three Win32
  DLLs the shipping build may import (the import-table invariant of decision D8,
  `docs/GUI_ROADMAP.md`; the allow-list is `KERNEL32`/`USER32`/`GDI32`, enforced
  in `build.ps1`):

  | File | Change | Why |
  |---|---|---|
  | `backends/imgui_impl_win32.cpp` | drops `#pragma comment(lib, "dwmapi")`; `ImGui_ImplWin32_EnableAlphaCompositing()` reduced to a no-op | no static `dwmapi.dll` import. Nothing calls that function, and the one DWM call this plug-in makes (caption colour) goes through `LoadLibrary("dwmapi.dll")` in `src/sf_gui_imgui.cpp` |
  | `backends/imgui_impl_dx11.cpp` | drops `#pragma comment(lib, "d3dcompiler")` | vestigial. The DX11 backend is no longer compiled — the GUI cut over to the Vulkan backend at phase 4 (`docs/VULKAN_GPU_PLAN.md`, D3) — so this file stays in the tree only so the vendor matches an upstream release file-for-file. The `sf_d3d_compile_shim()` redirect its patch comment describes no longer exists anywhere in the tree |

  Nothing else in the tree is modified. MIT permits modifying the code; its
  obligation is the notice, which `LICENSE.txt` keeps unmodified.

  The build compiles six translation units — `imgui.cpp`, `imgui_draw.cpp`,
  `imgui_tables.cpp`, `imgui_widgets.cpp`, `backends/imgui_impl_win32.cpp`,
  `backends/imgui_impl_vulkan.cpp` — plus the ImGui headers they include. The
  rest of the tree (`backends/` beyond those two, `examples/`, `docs/`, `misc/`,
  `imgui_demo.cpp`, ImGui's own repo config) is read by nothing in the build.
  The tree is kept whole deliberately: upgrading is copying the next release over
  the folder, reading the `git diff` — which is also how the two patches above are
  re-found and re-applied — and a vendor that matches an upstream release
  file-for-file is easier to audit than a hand-picked list.

  One trap when re-vendoring: ImGui's own `.gitignore` arrives with the tree and
  lists `gradle/`, so `examples/example_android_opengl3/android/gradle/`
  `libs.versions.toml`, which upstream does track, is silently skipped by
  `git add -A` and needs `git add -f`.
- `spektra-core/third_party/vulkan-headers/` — the Khronos Vulkan **C** headers
  (Apache-2.0 OR MIT; this project uses the Apache-2.0 option), vendored so the
  plug-in builds self-contained: mingw-w64 does not ship them and the shipping
  build must not depend on an external Vulkan SDK (decision D5,
  `docs/VULKAN_GPU_PLAN.md`). Upstream is
  <https://github.com/KhronosGroup/Vulkan-Headers>, pinned to tag `v1.4.370` —
  commit `ca4ece43971296ea761ab4d80425b2bdc142db71`. Only `include/vulkan/*.h`
  (22 files) and the `include/vk_video/*.h` codec headers `vulkan_core.h`
  includes (12 files) are copied, plus `LICENSE.md` and `LICENSES/`; the C++
  RAII bindings (~20 MB) are left out because everything here is C. The tree is
  otherwise byte-for-byte upstream; `VENDORED.md` inside it records the
  provenance and refresh instructions. The Vulkan API is reached at runtime
  through a dynamic loader (`spektra-core/gpu/sf_vulkan.c`), so no Vulkan import
  library is linked and the import-table invariant holds.
- `hosts/ps8bf/pi/` — this project's own declaration of the `.8bf` ABI layout,
  written from Adobe's published headers as the reference; no Adobe SDK files are
  vendored (see `hosts/ps8bf/INSTALL.md` and the ABI section of
  `hosts/ps8bf/README.md`).

All upstreams are GPL-3.0-compatible, so the combined work stays
GPL-3.0-or-later (see `LICENSE`).

Every file this project writes carries `SPDX-License-Identifier: GPL-3.0-or-later`
on its first line (a `#` comment in scripts, `/* */` in C and `.rc`) — new files
should too. Vendored trees keep whatever notices they arrived with, unmodified:
Dear ImGui's `LICENSE.txt` is MIT, and the vendored film data keeps the licences
its own metadata states (see "Vendored GPU data" below).

## Vendored GPU data (spektrafilm profiles, filters, spectral LUT)

The Vulkan renderer's film simulation consumes Andrea Volpato's spektrafilm data:
28 film/photo-paper profiles, 28 archive profiles carrying the per-stock
`bandpass_hanatos2025`, 17 optical filter transmission sets and the Hanatos 2025
spectral upsampling LUT. These are vendored at
`spektra-core/gpu/data/spektrafilm/` (with a provenance README), following the
beta04 LUT vendoring under `spektra-core/gpu/data/arctic2026beta04/` as the
model. The Athanor 2027 table and descriptor are separately vendored unmodified
under `spektra-core/gpu/data/athanor2027/`; its source is Paulo Cunha Martins /
Alchemy Color's <https://github.com/alchemy-color/athanor> at commit
`826272ba372b018f3051003bfff7f5e53a2feefe`. Only the table, descriptor and
upstream notices are vendored, not the Athanor solver code.

Provenance, verified byte-for-byte against `andreavolpato/spektrafilm`: the 28
top-level profiles, `filters/neutral_print_filters.json` and
`license/SPEKTRAFILM_LICENSE.txt` match commit `3bb2c2d` (2026-06-07), the CC
BY-SA 4.0 refit era (re-vendored 2026-12-16); the 28 archive profiles match
commit `26eabba` (2026-04-29) in every `data` field and were untouched by the
refit; the remaining filters and the spectral LUT match commit `c4f2d23`
(2026-05-15). The pre-refit portion was copied from the spektrafilm OFX plug-in's
`Resources/data` tree
(<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez), which
redistributes it. The top-level profiles and neutral filter database are from the
CC BY-SA 4.0 era (profile data version 0.3.2); their own metadata states the
licence, and Andrea's unmodified preamble is vendored alongside as
`license/SPEKTRAFILM_LICENSE.txt`. The spectral LUT is additionally bit-identical
to the CC BY-SA 4.0 darktable pack's `spectra_lut.f32`. All licences in play are
compatible with this project's GPL-3.0-or-later; the obligations are recorded in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is not vendored and no longer referenced at all: the Academy
Printer Density feature was removed from this port on 2026-12-14 (superseding
decision D7 in `docs/VULKAN_GPU_PLAN.md`).

The generators now read this data from the vendored copy (repointed as part of
the restructuring, `docs/DEVELOPMENT_PLAN.md` item 16); the OFX submodule has
since been dropped (see "Data submodules (removed)" above).

## Vendored GPU shaders (the ten OFX compute shaders)

The Vulkan renderer's ten core compute shaders are vendored at
`spektra-core/gpu/shaders/`, alongside our own six effects and film-body
shaders, copied file-by-file from the spektrafilm OFX plug-in's `shaders/vulkan/`
tree (<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez), at commit
`86476afc`. They are byte-for-byte copies of that tree's GLSL.

The headless render test (`spektra-core/gpu/test/run_render_test.sh`) compiles
all sixteen GLSL sources under `spektra-core/gpu/shaders/` to SPIR-V with
`glslc`; the shipping build embeds the committed SPIR-V modules under
`spektra-core/gpu/resources/shaders/`, which are byte-identical to that output.
The compiled modules are derivative works under the OFX tree's GPL-3.0-or-later;
see [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md) section 4 for the full
attribution.
