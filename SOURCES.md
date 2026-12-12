# Upstream sources

Where every external code/data source lives, how it is vendored, and what it
is used for. Two mechanisms: **git submodules** for what the build reads
directly (pinned to an exact commit, fetched with `git submodule update --init`),
and **`tools/fetch-sources.sh`** for upstream trees that are consulted when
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

- **Vendored or derived**: code or data copied into the tree (pinned submodules,
  vendored-by-file, derived data packs). These ship in the binary, so their
  notices travel with it.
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

## Submodules (build inputs, pinned)

| Path | Upstream | Pinned at | Used for |
|---|---|---|---|
| `spektra-core/third_party/darktable-spektrafilm` | <https://github.com/darktable-org/darktable-spektrafilm> | `b15cfe1` | Shipping film packs: `packs/0.3.3` is the pristine source that `tools/sync_pack.py` derives the build input `spektra-core/data/pack` from (see below); the darktable `spektra` grain stage is the CPU baseline. |
| `upstream/spektrafilm-ofx` | <https://github.com/chaert-s/spektrafilm-ofx> | `86476afc` (main, 2026-07-06) | The OFX plug-in we port from: parameter surface, tooltips, shader reference. Its `Resources/data/profiles/archive` supplies the per-channel `bandpass_hanatos2025` that `tools/sync_pack.py` folds in while deriving the build pack — every build route runs the sync and stops if the archive is missing. Its `documentation/spektrafilm_reference_guide.pdf` (GPL-3.0-or-later) is the adaptation source for parts of `docs/USER_GUIDE.md`, which carries the attribution; upstream `main` has moved on since the pin, so the guide describes our controls, not its current ones. |

Update a pin deliberately: `git submodule update --remote <path>`, build, run
the parity harness, then commit the moved pointer.

## The embedded data pack is derived, not stored

The film/paper pack the `.8bf` embeds is neither checked in nor hand-maintained:

```
darktable-spektrafilm submodule, packs/0.3.3   pristine, CC BY-SA 4.0
  + bandpass_hanatos2025 from the OFX profile archive
  = spektra-core/data/pack                      git-ignored build input
```

`tools/sync_pack.py` is the only writer of that directory, every build route runs
it before generating assets, and it fails when either upstream tree is missing.
Before it existed the build fell back to the pristine submodule pack whenever the
working copy was absent — which is exactly what a fresh clone sees — so a fresh
clone configured, built and passed tests while shipping a filter whose 20
bandpass-carrying film profiles rendered differently from the released one. The
stamp `spektra-core/data/pack.stamp` records the source pack, archive and tool
hashes it came from, so an unchanged rebuild copies nothing and leaves the
generated assets alone.

## Attribution, as upstream asks for it

The pack's licence (`SPEKTRAFILM_LICENSE.txt`, copied byte-for-byte into the
submodule as `LICENSE`) states what must travel with every copy and derivative —
"an app's About screen" is one of the places it names:

```
spektrafilm by Andrea Volpato
https://github.com/andreavolpato/spektrafilm
Licensed CC BY-SA 4.0
```

plus, for modified files, a note that they were modified and by whom. The pack we
embed is exactly that: 20 film profiles carry the `bandpass_hanatos2025` folded in
from the OFX archive. Both About surfaces (the ImGui dialog and the host's
plug-in About selector) therefore give the author, the URL, the licence and that
modification note.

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
| `upstream/spektrafilm-rs` | <https://github.com/turbasvin/spektrafilm-rs> | A Rust port. `crates/spektrafilm-core/src/mallett.rs` is the source of truth for `tools/gen_mallett_basis.py`, which bakes the Mallett 2019 RGB→raw basis table into the engine as `spektra-core/third_party/darktable/spektra_mallett_basis.h`. The script is a maintenance-time generator, not a build step, so this tree does not need to be a submodule; `fetch-sources.sh` pins it to `v0.1.2` — the tag the committed header came from — so `gen_mallett_basis.py --check` keeps reporting something meaningful. |
| `upstream/vkdt` | <https://github.com/hanatos/vkdt> | Origin of the Hanatos sensitivity model (`src/pipe/modules/filmsim/`). |

## Effects-family references (consulted, not vendored)

The Effects family (`docs/DEVELOPMENT_PLAN.md` item 9) reimplements lens and
film effects from published optics and open-source references. None of these
sources is vendored, compiled or shipped; each is a reference we study and
reimplement against, so no redistribution condition is triggered. The full
mapping, licence gate and per-formula provenance are in
[`docs/EFFECTS_FAMILY_REFERENCES.md`](docs/EFFECTS_FAMILY_REFERENCES.md); this
section indexes the sources and the phase that uses each.

| Source | Licence | Used for |
|---|---|---|
| openfx-misc (`Distortion/`, `DiscBlades/`, `ConvolveCImg`, `ZDefocusCImg`), NatronGitHub | GPL-2.0-or-later | E2 distortion models (Nuke radial, 3DE fisheye/decentering, anamorphic), implemented in `SpektraDistortion.comp`; E3 aperture blades (DiscBlades signed-distance model), implemented in `SpektraBokeh.comp`; FFT convolution, depth defocus. |
| lensfun (`lfDistortionModel`, `lfTCAModel`, `ApplyColorModification`) | LGPL-2.1 | E2 projection formulae (equisolid, equidistant, stereographic, orthographic, rectilinear), implemented in `SpektraDistortion.comp`; E1 physical vignetting (cos^4 natural falloff); E4 lateral CA (TCA radial scale, implemented in `SpektraChromaticAberration.comp`). |
| darktable (`src/iop/vignette.c`, `cacorrect.c`, `cacorrectrgb.c`, `borders.c`, `crop.c`) | GPL-3.0 | E1 vignette superellipse falloff and gate mask maths; E4 CA shift model (reference-only: the implemented form is closed-form, not the iterative raw-sensel correction). |
| purzos-ofx (fisheye, CA plugin) | MIT | E2 barrel/pincushion remap sanity check; E4 radial RGB fringing (reference-only). |
| opendefocus (`bokeh-creator`, `circle-of-confusion`) | EUPL-1.2 | E3 lens-accurate GPU defocus and circle-of-confusion; the E3 radial field-curvature CoC profile stands in for the depth-driven formula, as the opendefocus "direct map" mode does without camera data. |
| LensStyle (arXiv 2609.04939, ECCV 2026) | CC BY 4.0 | E1/E3/E6 cat-eye aperture clip; E3 aperture forward model (donut obstruction, energy-conserving `B = A / sum A` normalisation), implemented in `SpektraBokeh.comp`; defocus/diffraction PSFs. |
| Liu, Geng, Liu and Klette, "Star-effect simulation for photography" (Computers & Graphics 61, 2016) | consulted only (no code or text reproduced) | A dedicated starburst/diffraction-simulation paper, cited by LensStyle as prior physical-simulation work (no released implementation). Identified via LensStyle's reference list; a pointer for a future starburst phase (deferred from E3). |
| Photivra/engine (`pupil-vignetting.ts`) | Apache-2.0 | E1/E3 cat's-eye and pupil-vignetting concept reference only. |
| stosifian/Aberrations | none (approach only) | E5 Zernike-expansion approach to first-order aberrations. |
| Published Seidel/Zernike/Petzval optics | public-domain science | E5 coma, astigmatism, spherical aberration; E6 Petzval sum and field curvature. |

The darktable rows refer to the upstream darktable tree
(<https://github.com/darktable-org/darktable>) read at research time; this is
distinct from the vendored darktable **spektra stage** at
`spektra-core/third_party/darktable/` described below. Mitsuba 3 and hyperframes
were evaluated and skipped or dropped; see the licence gate in
`docs/EFFECTS_FAMILY_REFERENCES.md`.

## Vendored by file (not a submodule)

- `spektra-core/third_party/darktable/` — the darktable spektrafilm stage and
  support code, ported file-by-file into the engine (GPL-3.0-or-later, like
  darktable: its own notices read "either version 3 of the License, or (at
  your option) any later version").
- `hosts/ps8bf/third_party/imgui/` — Dear ImGui (MIT), vendored as the **complete
  v1.93.0 release tree**: 304 files copied in with the upstream `.git` removed, so
  there is no gitlink and no build-time fetch (decision D4, `docs/GUI_ROADMAP.md`).
  Upstream is <https://github.com/ocornut/imgui>, pinned to the `v1.93.0` tag —
  commit `c1aaac65e896a45f81f47a4d68f9959e0f86c859` (a lightweight tag, so the tag
  *is* that commit; 2026-10-14, `master` branch, not `docking`). `IMGUI_VERSION` in
  `imgui.h` reads `"1.93.0"`, and `diff -r` against a checkout of that commit
  leaves only the two patched files below: every other file is byte-identical.

  **Two files are patched**, each marked `[SPEKTRAFILM PATCH]` where it stands, and
  both for the same reason — keeping the static import table at four DLLs
  (decision D8, `docs/GUI_ROADMAP.md`):

  | File | Change | Why |
  |---|---|---|
  | `backends/imgui_impl_win32.cpp` | drops `#pragma comment(lib, "dwmapi")`; `ImGui_ImplWin32_EnableAlphaCompositing()` reduced to a no-op | no static `dwmapi.dll` import. Nothing calls that function, and the one DWM call this plug-in makes (caption colour) goes through `LoadLibrary("dwmapi.dll")` in `src/sf_gui_imgui.cpp` |
  | `backends/imgui_impl_dx11.cpp` | drops `#pragma comment(lib, "d3dcompiler")` | no static `d3dcompiler_47.dll` import: `D3DCompile` is redirected to `sf_d3d_compile_shim()`, which `LoadLibrary`s the DLL at runtime. The redirect is a per-source compile definition in `hosts/ps8bf/CMakeLists.txt`, mirrored in `build-mingw.sh`, so MSVC and MinGW build the same way |

  Nothing else in the tree is modified. MIT permits modifying the code; its
  obligation is the notice, which `LICENSE.txt` keeps unmodified.

  The build compiles six translation units — `imgui.cpp`, `imgui_draw.cpp`,
  `imgui_tables.cpp`, `imgui_widgets.cpp`, `backends/imgui_impl_win32.cpp`,
  `backends/imgui_impl_dx11.cpp` — and the preprocessor opens fourteen files in
  this tree in total: those six plus the eight `imgui`/`imconfig`/`imstb` headers
  they include. `LICENSE.txt` is the only other file that matters; the remaining
  289 (51 more files under `backends/`, `examples/`, `docs/`, `misc/`,
  `imgui_demo.cpp`, ImGui's own repo config) are read by nothing in the build.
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
darktable's files state their own grant, Dear ImGui's `LICENSE.txt` is MIT, and
the data pack's `LICENSE` is the CC BY-SA 4.0 text the author asks not to be
changed. Where a file of ours contains code copied verbatim from darktable
(`spektra-core/shims/dt_stubs.c`) the header says which functions and that they
remain © the darktable developers.

## Vendored GPU data (spektrafilm profiles, filters, spectral LUT)

The Vulkan renderer's film simulation consumes Andrea Volpato's spektrafilm data:
28 film/photo-paper profiles, 28 archive profiles carrying the per-stock
`bandpass_hanatos2025`, 17 optical filter transmission sets and the Hanatos 2025
spectral upsampling LUT. These are vendored at
`spektra-core/gpu/data/spektrafilm/` (with a provenance README), following the
beta04 LUT vendoring under `spektra-core/gpu/data/arctic2026beta04/` as the model.

Provenance, verified byte-for-byte against `andreavolpato/spektrafilm`: the 28
top-level profiles, the 17 filters and the spectral LUT match commit `c4f2d23`
(2026-05-15), including the profiles' `metadata` block; the 28 archive profiles
match commit `26eabba` (2026-04-29) in every `data` field. The data was copied
from the spektrafilm OFX plug-in's `Resources/data` tree
(<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez), which
redistributes it. It is a snapshot taken **before** Andrea Volpato re-licensed his
profiles to CC BY-SA 4.0 (commit `ad5c8d2`, 2026-05-28, which also refit the curve
data): the top-level profiles' own metadata states "licensed under GNU GPL v3.0",
accurate for the version they are. The spectral LUT is additionally bit-identical
to the CC BY-SA 4.0 darktable pack's `spectra_lut.f32`. All licences in play are
compatible with this project's GPL-3.0-or-later; the obligations are recorded in
[`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is deliberately not vendored (decision D7); the generator
degrades gracefully without it.

The generators now read this data from the vendored copy (repointed as part of
the restructuring, `docs/DEVELOPMENT_PLAN.md` item 16); dropping the OFX
submodule is a later step of the same restructuring.

## Vendored GPU shaders (the ten OFX compute shaders)

The Vulkan renderer's ten core compute shaders are vendored at
`spektra-core/gpu/shaders/`, alongside our own four effects shaders, copied
file-by-file from the spektrafilm OFX plug-in's `shaders/vulkan/` tree
(<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez), pinned at
`86476afc`. They are byte-for-byte identical to the submodule's GLSL.

The headless render test (`spektra-core/gpu/test/run_render_test.sh`) compiles
all fourteen GLSL sources under `spektra-core/gpu/shaders/` to SPIR-V with
`glslc`; the shipping build embeds the committed SPIR-V modules under
`spektra-core/gpu/resources/shaders/`, which are byte-identical to that output.
The compiled modules are derivative works under the OFX tree's GPL-3.0-or-later;
see [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md) section 4 for the full
attribution.
