# Third-party notices

spektrafilm-8bf is a film-simulation filter (`.8bf`) for Photoshop-compatible hosts.
The code this project writes is **GPL-3.0-or-later**; the grant is in
[`LICENSE`](LICENSE) and every owned source file repeats it as an SPDX line.

This file collects what the licences of *everything else* — in the repository and
in the shipped binary — ask to have reproduced, and says where each obligation is
already met. It is meant to travel with the plug-in, so the shipping build
(`hosts/ps8bf/build.ps1`) copies it and `LICENSE` next to `spektrafilm.8bf` into
`hosts/ps8bf/dist/`.

Two licences actually shape a distribution:

- **GPL-3.0** for the GPU renderer and parameter bridge, which are derivative
  works of the spektrafilm OFX plug-in: notices stay attached to the files, and
  the whole work stays under the same licence.
- **Andrea Volpato's film data**, vendored unmodified: the profiles are a
  GPL v3.0-era snapshot and the spectral LUT is additionally carried
  bit-identically by the CC BY-SA 4.0 darktable pack. Attribution — the author's
  name, the canonical source URL and the licence notice — must travel with every
  copy and every derivative, in any format; the author's preamble names "an app's
  About screen" as a place it belongs. The data is unmodified, so no modification
  note applies.

The darktable `spektra` tree this project began from is still in the repository
but is no longer compiled — the CPU render path was retired, and whether to
remove the tree is a separate, deferred decision. Everything else is permissive
(MIT, BSD-2-Clause, BSD-3-Clause, Apache-2.0, public domain) or consulted at
maintenance time without being compiled or shipped.

## What ships inside `spektrafilm.8bf`

| Component | Licence | Where it lives | What it requires, and where it is satisfied |
|---|---|---|---|
| GPU renderer + parameter bridge (derivative works of the spektrafilm OFX plug-in) | GPL-3.0-or-later | `spektra-core/gpu/`, `hosts/ps8bf/src/sf_gpu_params.cpp` | Own notices kept; this file names the upstream. [§4](#4-spektrafilm-ofx--gpl-30) |
| spektrafilm film/paper data (vendored unmodified) | CC BY-SA 4.0 (refit profiles, neutral filters, LUT content); GPL v3.0-era archive profiles | `spektra-core/gpu/data/spektrafilm/`, embedded as build-generated resources | Author, source URL and licence notice on the About dialog; no modification note, the data is unmodified. [§2b](#2b-the-vendored-gpu-data--andrea-volpatos-spektrafilm-data) |
| Arctic2026 spectral upsampling LUT | CC BY-SA 4.0 | `spektra-core/gpu/data/arctic2026beta04/` | Author, source URL and licence notice; the build-time conversion is a format change. [§2a](#2a-the-arctic2026-spectral-upsampling-lut--cc-by-sa-40) |
| lensfun database data (measured lens coefficients, transcribed and fitted) | CC BY-SA 3.0 | the lens-profile table in `hosts/ps8bf/src/sf_gui_imgui.cpp` | Source, licence and the fit record in `docs/LENS_SIMULATION_RESEARCH.md`; the derived coefficients are shared under the same licence. [§13](#13-lensfun-database-data--cc-by-sa-30) |
| lenswright-derived lens profiles (Leica datasheet traces and fits) | CC BY-SA 4.0 | `spektra-core/gpu/data/lens_profiles/`, compiled into `lens_profiles_generated.h` | Leica and FartherOut/lenswright attribution; stockwright is credited for the adapted vector approach and is not vendored. Source and fit limitations and compatibility notes are in §14. [§14](#14-lenswright-derived-lens-profiles--cc-by-sa-40) |
| Dear ImGui 1.93 (full release tree vendored, two backend files patched; built from core + Win32 / Vulkan backends) | MIT | `hosts/ps8bf/third_party/imgui/` | `LICENSE.txt` kept unmodified; full text reproduced here. [§6](#6-dear-imgui-193--mit) |
| `imstb_rectpack.h`, `imstb_textedit.h`, `imstb_truetype.h` (inside ImGui) | public domain / MIT, dual | same tree | Header of each file states both grants; nothing further required. [§6](#6-dear-imgui-193--mit) |
| Mallett 2019 sRGB reflectance basis | numbers are published data (Mallett & Yuksel 2019) | generated at build time from colour-science into the profile-curve tables; the retired `spektra_mallett_basis.h` has been removed | The published numbers are cited; colour-science is a build-time tool, not shipped. [§12](#12-colour-science--bsd-3-clause-build-time-only) |
| Khronos Vulkan-Headers (C headers only, v1.4.370) | Apache-2.0 OR MIT; this project uses the Apache-2.0 option | `spektra-core/third_party/vulkan-headers/` | `LICENSE.md` and both full texts kept unmodified in `LICENSES/`; headers byte-for-byte upstream. [§9](#9-khronos-vulkan-headers--apache-20-or-mit) |
| `.8bf` interface declarations | ours; no Adobe licence involved | `hosts/ps8bf/pi/` | Nothing to pass on — no Adobe file is in the tree. [§7](#7-the-8bf-interface-no-adobe-code) |

Not in the binary, but in the repository: the git-ignored reference clones
fetched by `tools/fetch-sources.sh`
[§3](#3-spektrafilm-andrea-volpato--gpl-30),
[§8](#8-vkdt--johannes-hanika--bsd-2-clause-reference-only). The darktable
`spektra` tree that once lived in the repository has been removed, as has the
CPU render path it powered [§1](#1-darktable-the-spektra-stage--gpl-30-or-later).
The spektrafilm OFX submodule has been dropped; its data and compute shaders
are vendored into the tree and embedded in the binary
[§4](#4-spektrafilm-ofx--gpl-30). The Effects-family references
[§11](#11-effects-family-references-consulted-not-shipped) are consulted at
research time and are in neither the repository nor the binary.

## 1. darktable: the `spektra` stage — GPL-3.0-or-later

The CPU render path this project originally shipped was the `spektra` spectral
film-simulation stage from [darktable](https://github.com/darktable-org/darktable),
vendored file-by-file into `spektra-core/third_party/darktable/`
(`spektrafilm.c`, `spektra_core.{c,h}`, `spektra_sim.{c,h}`, `grain.h`,
`imagebuf.c`, `gaussian.{c,h}`), plus the small shims under `spektra-core/shims/`
that replace darktable's host coupling. Those files kept darktable's own notice
("either version 3 of the License, or (at your option) any later version"), and
`spektra-core/shims/dt_stubs.c` additionally held two functions copied verbatim
from darktable's `src/common/gaussian.c`.

That tree, its shims and the CPU render path they powered have been removed
(restructuring, `docs/DEVELOPMENT_PLAN.md` item 16): the Vulkan GPU renderer is
the only render path, and no darktable code remains in the repository or in the
Windows source bundle. The engine's own code is this project's work and keeps
its GPL-3.0-or-later grant; the upstream darktable project is consulted at
research time only (`SOURCES.md`).

## 2. The film data

The film and paper profiles the renderer consumes are Andrea Volpato's
spektrafilm data. They were originally taken from the
[darktable-org/darktable-spektrafilm](https://github.com/darktable-org/darktable-spektrafilm)
pack (a pinned submodule, `packs/0.3.3`), which repackaged them unmodified; that
pack and its derivation step are retired (the restructuring,
`docs/DEVELOPMENT_PLAN.md` item 16). The data is now vendored unmodified at
`spektra-core/gpu/data/spektrafilm/`, and the build generates the GPU assets from
it at configure time. [§2b](#2b-the-vendored-gpu-data--andrea-volpatos-spektrafilm-data)
records the provenance and the licence situation;
[§2a](#2a-the-arctic2026-spectral-upsampling-lut--cc-by-sa-40) covers the
separate Arctic2026 LUT.

The author's preamble — the CC BY-SA 4.0 text Andrea ships with his current
profiles — also asks, beyond the legal floor, that the name "spektrafilm" not be
used as branding for a derived product. This project is named after the engine it
implements and says so on the About screen; the plug-in is not presented as an
official spektrafilm product.

### 2a. The Arctic2026 spectral upsampling LUT — CC BY-SA 4.0

The Vulkan renderer's `Arctic2026` RGB-to-raw method consumes a reflectance-family
spectral upsampling LUT (beta04) from the `experimental` branch of
[andreavolpato/spektrafilm](https://github.com/andreavolpato/spektrafilm)
(`src/spektrafilm/data/luts/spectral_upsampling/arctic2026beta04_reflectance_xy_tc.npy`
and its `.toml` manifest). The data is (c) Andrea Volpato, licensed CC BY-SA 4.0
under the upstream project's terms ("spektrafilm profiles, LUTs, and direct
derivatives by Andrea Volpato"). It is vendored unmodified at
`spektra-core/gpu/data/arctic2026beta04/` (with a provenance README) and
converted to float32 at build time; the conversion is a format change, not a
derivative work in the licence sense, and the share-alike condition is satisfied
by this project's GPL-3.0-or-later grant.

### 2b. The vendored GPU data — Andrea Volpato's spektrafilm data

The Vulkan renderer's film simulation consumes Andrea Volpato's spektrafilm data,
vendored at `spektra-core/gpu/data/spektrafilm/` (with a provenance README): 28
film/photo-paper profiles, 28 archive profiles carrying the per-stock
`bandpass_hanatos2025`, 17 optical filter transmission sets and the Hanatos 2025
spectral upsampling LUT. The build generates the GPU assets from this data at
configure time; the generated `.f32` LUTs are embedded in the binary.

Provenance, verified byte-for-byte against
[andreavolpato/spektrafilm](https://github.com/andreavolpato/spektrafilm): the 28
top-level profiles, `filters/neutral_print_filters.json` and
`license/SPEKTRAFILM_LICENSE.txt` match commit `3bb2c2d` (2026-06-07), the CC
BY-SA 4.0 refit era (profile data version 0.3.2, re-vendored 2026-12-16); the
28 archive profiles match commit `26eabba` (2026-04-29) in every `data` field
and were untouched by the refit; the remaining optical filters and the spectral
LUT match commit `c4f2d23` (2026-05-15). The pre-refit portion of the tree was
originally copied from the spektrafilm OFX plug-in's `Resources/data` tree
([chaert-s/spektrafilm-ofx](https://github.com/chaert-s/spektrafilm-ofx),
GPL-3.0, Aedan Diez), which redistributes it.

The licence situation, stated plainly because it is easy to get wrong: the
top-level profiles and the neutral print filter database carry Andrea Volpato's
CC BY-SA 4.0 licence (their own `metadata` states it, and his unmodified
preamble, vendored as `license/SPEKTRAFILM_LICENSE.txt`, covers them and their
direct derivatives, which includes the generated GPU curve tables). The re-fit
of 2026-05-28 (commits `a7f0f9a`/`ad5c8d2`) both changed the licence and refit
the curve data; this port consumed the pre-refit GPL v3.0-era snapshot until the
2026-12-16 re-vendoring, which is what removed the tint divergence reported
against the reference. The spectral LUT is unchanged since `c4f2d23`; its
content is additionally carried bit-identically by the CC BY-SA 4.0 darktable
pack ([§2](#2-the-film-data)), so it is consistent with that licence too. The
archive profiles remain the GPL v3.0-era snapshot the OFX tree redistributes.

The attribution obligation is the same under any of these licences: Andrea Volpato
is the author, and his name, the canonical source URL and the licence notice
travel with the data. The profiles carry his copyright notice in their metadata,
and the vendored tree's README records the provenance and the licence era. This
project is GPL-3.0-or-later, which is compatible with GPL v3.0, GPL-3.0 and
CC BY-SA 4.0, so the combined work stays under this project's grant.

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is not vendored and no longer referenced at all: those CSVs
are licensed material, and the Academy Printer Density feature that consumed
them was removed from this port on 2026-12-14 (superseding decision D7 in
`docs/VULKAN_GPU_PLAN.md`).

One boundary worth spelling out, because the vendored tree contains a file with
"LUT" in its name: the OFX repo's `SPEKTRAFILM_OFX_LUT_LICENSE.txt`
([§4](#4-spektrafilm-ofx--gpl-30)) governs LUT files *exported by* the plug-in.
The vendored `irradiance_xy_tc.npy` is an *input* resource (Andrea Volpato's
data), not an exported LUT, so that licence does not reach it.

## 3. spektrafilm (Andrea Volpato) — GPL-3.0

<https://github.com/andreavolpato/spektrafilm> — the original Python research
implementation and the profile-generation foundation the vendored film data
descends from. Consulted as a reference implementation (git-ignored clone,
`tools/fetch-sources.sh`); no code from it is compiled into the plug-in.

Its `LICENSE` is the plain GPLv3 text; its `CITATION.cff` declares
`GPL-3.0-or-later`. Either way the plug-in's own grant satisfies it, which matters
because the author's stated boundary for a derivative is wider than the usual one:

> Derivatve [sic] work includes any software, plugin, or tool that incorporates
> spektrafilm code or is directly inspired by its methods.

We ship no spektrafilm code, but the plug-in implements its model, so it is at
least "inspired by its methods" on the author's reading — and this project is
already GPL-3.0-or-later source, which is what that ask comes to.

The same `CITATION.cff` asks for an acknowledgement rather than a fee:

> Acknowledge spektrafilm in plugin descriptions, marketing, or credits (e.g.
> "spectral film modeling powered by `spektrafilm`" …).

The About dialog's first credit line uses that example wording — "Spectral film
modelling powered by spektrafilm." — with the repository URL under it. This
credit concerns the film-simulation model and data. It does not attribute the
Effects family or lenswright's lens/preset schema to Andrea Volpato; the OFX/Vulkan
lineage is documented in §4 and the lens data in §14.

`CITATION.cff` also records the author's affiliation as KTH Royal Institute of
Technology, Sweden. That is bibliographic metadata for academic citation: the
`preferred-citation` entry omits it and the requested credit line does not include
it, so it is recorded here rather than taking a line in the dialog. See
[`SOURCES.md`](SOURCES.md) for the same note in context.

## 4. spektrafilm OFX — GPL-3.0

<https://github.com/chaert-s/spektrafilm-ofx> (GPL-3.0, Aedan Diez), which
redistributes Andrea Volpato's spektrafilm data and ships a Vulkan compute
renderer. It was once pinned as a submodule at `upstream/spektrafilm-ofx`
(`86476afc`); the submodule is now dropped. What we took from it is vendored into
the tree instead: its `Resources/data` tree (the film data, §2b) and its ten
`shaders/vulkan/*.comp` compute shaders (vendored byte-for-byte at
`spektra-core/gpu/shaders/`). We also use its parameter surface and tooltips as
the reference for our own dialog. The GPU simulation path (phase 2 of
`docs/VULKAN_GPU_PLAN.md`) is derived from it as well: the parameter bridge
(`hosts/ps8bf/src/sf_gpu_params.cpp`) follows its `RenderParams` field set,
`ColorSpace` enumeration and sentinel conventions, and the Vulkan renderer
(`spektra-core/gpu/SpektraVulkanRenderer.cpp` and its headers) is a
near-verbatim port of its compute renderer. Both are compiled into the `.8bf` and
are GPL-3.0-or-later derivative works of this section's upstream.

The profile-curve generator (`spektra-core/gpu/tools/generate_profile_curves.py`)
has diverged further since 2026-12-22: its stock set and order now come from a
scan of the vendored profiles directory (our `tools/data_stock_lists.py`) rather
than the legacy hardcoded list `tools/ofx_stock_lists.py`, which stays in the
tree as provenance only. The divergence is tracked in `SOURCES.md`.

The Windows source bundle (`tools/package-for-windows.sh`) conveys the vendored
spektrafilm data — this section's upstream data, now vendored into the tree
instead of read from a submodule — because the build reads it to generate the
profile-curve tables. Data we convey is still a covered work, so the bundle
carries the project's `LICENSE` and `THIRD-PARTY-NOTICES.md` alongside the
vendored data's own `README.md` (`spektra-core/gpu/data/spektrafilm/README.md`),
which records its provenance and licence era; the required-file check in that
script refuses to write a bundle without the two root notice files.

Its `Legal/` directory holds three notices that are worth distinguishing, because
two of them do **not** apply to what this project builds:

- `SPEKTRAFILM_OFX_LICENSE.txt` governs *official native OFX binary
  distributions* by Aedan Diez, and says explicitly that nothing in it limits the
  rights granted by the repository's GPL-3.0 source licence for user-built
  binaries. We build from GPL-3.0 source and ship no official binary, so it does
  not reach us.
- `SPEKTRAFILM_OFX_LUT_LICENSE.txt` governs *LUT files exported by that plug-in*.
  We export no LUTs and embed none of theirs.
- `THIRD_PARTY_NOTICES.txt` is the upstream's own third-party list. Three of its
  entries also describe our build — Volpato's spektrafilm, the Hanika Hanatos 2025
  upsampling model, Mallett & Yuksel 2019 — and those acknowledgements are
  reproduced in the sections above and below. Its other two do not reach us: the
  vendored OpenFX SDK headers (BSD-3-Clause, plus an X Consortium notice inside
  `ofxKeySyms.h`) belong to the OFX host layer, and this `.8bf` has none
  [§10](#10-not-used).

## 5. spektrafilm-rs — GPL-3.0 (reference only)

<https://github.com/turbasvin/spektrafilm-rs>, a Rust port, labels its repository
GPL-3.0. It was consulted at maintenance time, not compiled or shipped. Its one
supply was provenance: `crates/spektrafilm-core/src/mallett.rs`
(`MALLETT2019_BASIS`) was the table `tools/gen_mallett_basis.py` baked into
`spektra-core/third_party/darktable/spektra_mallett_basis.h`. That generator,
the header and the `fetch-sources.sh` pin that guarded it have all been removed
with the darktable-tree removal (restructuring, `docs/DEVELOPMENT_PLAN.md`
item 16); the Mallett basis the GPU path uses is generated at build time from
the colour-science library instead (§12). The underlying numbers are the
published Mallett (2019) sRGB reflectance basis either way.

## 6. Dear ImGui 1.93 — MIT

The parameter dialog is [Dear ImGui](https://github.com/ocornut/imgui) with the
Win32 and Vulkan backends, vendored under `hosts/ps8bf/third_party/imgui/`
and compiled into the plug-in (`imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`,
`imgui_widgets.cpp`, `backends/imgui_impl_win32.cpp`,
`backends/imgui_impl_vulkan.cpp`). Those six are what the plug-in is built from;
nothing else in the tree is compiled or linked. What is *vendored* is wider — the
complete v1.93.0 release tree, 304 files at upstream commit `c1aaac65`, kept
whole so it can be diffed against an upstream release and upgraded by copying a
tree rather than reconstructing a file list (`SOURCES.md` splits which files are
which). Two files in the tree carry a `[SPEKTRAFILM PATCH]` comment — the Win32
backend, compiled, and the Direct3D 11 backend, no longer compiled but kept so
the vendor matches an upstream release file-for-file — both originally to keep
desktop composition DLLs out of the static import table; `SOURCES.md` gives each
reason. The Vulkan backend resolves its entry points through the dynamic loader
(`IMGUI_IMPL_VULKAN_NO_PROTOTYPES`), so no Vulkan import library is linked.
MIT is GPL-compatible, so linking it into a GPL-3.0-or-later work is permitted,
and MIT permits modifying the code; its obligation is to keep the copyright and
permission notice in all copies of the tree, which `LICENSE.txt` does
unmodified, reproduced below. The About dialog credits it as "Dear ImGui: MIT".

The full notice, from `hosts/ps8bf/third_party/imgui/LICENSE.txt`:

```
The MIT License (MIT)

Copyright (c) 2014-2026 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The three `imstb_*.h` headers ImGui bundles — Sean Barrett's `stb_rect_pack`,
`stb_textedit` and `stb_truetype` (© 2017) — each end with "This software is
available under 2 licenses -- choose whichever you prefer": MIT, or public domain
under the Unlicense. Either grant covers shipping them in a GPL binary, and each
header carries both texts verbatim, so nothing further is required.

## 7. The `.8bf` interface: no Adobe code

A `.8bf` plug-in and its host agree on a published binary layout: the host fills
in a `FilterRecord` and calls the exported `PluginMain` with a pointer to it.
`hosts/ps8bf/pi/pi_types.h` and `hosts/ps8bf/pi/pifilter.h` declare that layout as
this project's own work, written from Adobe's published SDK headers as the
reference, with 121 compile-time asserts pinning `offsetof(FilterRecord, field)`
so a mismatch breaks the build instead of corrupting pixels. The PiPL resource is
generated locally by `hosts/ps8bf/tools/gen_pipl.py`.

**No Adobe SDK file is vendored, distributed, or needed to build**, so there is
nothing Adobe-licensed to pass on. Adobe's headers and samples are mirrored
publicly at [`AdobeDocs/photoshop-cpp-sdk`](https://github.com/AdobeDocs/photoshop-cpp-sdk)
under a proprietary Adobe SDK License; they served only as the public description
of the layout. See the ABI section of
[`hosts/ps8bf/README.md`](hosts/ps8bf/README.md#about-the-8bf-abi).

## 8. vkdt / Johannes Hanika — BSD-2-Clause (reference only)

The film sensitivities in the vendored data follow the Hanatos 2025 spectral
irradiation model from [Johannes Hanika's vkdt](https://github.com/hanatos/vkdt)
(`src/pipe/modules/filmsim/`), which is BSD-2-Clause,
"copyright 2019 johannes hanika". We consult that tree at maintenance time
(`tools/fetch-sources.sh`) and compile nothing from it, so its redistribution
condition is not triggered; the model is acknowledged here and in the vendored
data's own provenance README because the look depends on it.

Worth spelling out, because vkdt's own readme warns that parts of it are GPL-3
and that its LGPL and public-domain parts should be handled with care: the
repository ships both `LICENCE.bsd2` and `LICENCE.gpl3`, and its rule is that the
BSD grant covers a file "if not clearly marked otherwise in the respective source
files". No file under `src/pipe/modules/filmsim/` carries a per-file notice, so
the BSD default covers the whole module we read; the only licence wording inside
it is in `readme.md` and `mklut-profiles.py`, and both concern the CC BY-SA 4.0
spektrafilm profile data that [§2](#2-the-film-data)
already covers. The parts of vkdt under another grant (`rawspeed` and `ffmpeg`
under LGPLv2, `nuklear` public domain) sit in other directories, are not read by
this project, and are not linked by the binary, whose only static imports are
`USER32`, `GDI32` and `KERNEL32`. The direction of travel is safe either way:
this project is GPL-3.0-or-later, and BSD-2-Clause imposes no term that licence
forbids.

## 9. Khronos Vulkan-Headers — Apache-2.0 OR MIT

The Vulkan C headers are vendored at
[`spektra-core/third_party/vulkan-headers/`](spektra-core/third_party/vulkan-headers/)
from [KhronosGroup/Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers)
tag `v1.4.370` (commit `ca4ece43971296ea761ab4d80425b2bdc142db71`), © 2015-2026
The Khronos Group Inc. Upstream offers the tree under either Apache-2.0 or MIT;
this project takes the **Apache-2.0** option. Both full texts are kept unmodified
in `LICENSES/` (`Apache-2.0.txt`, `MIT.txt`) alongside upstream's own `LICENSE.md`
summary, and the vendored tree's `VENDORED.md` records the provenance and what was
copied.

What was copied is the C headers only — `include/vulkan/*.h` (22 files) and the
`include/vk_video/*.h` codec headers `vulkan_core.h` includes (12 files) — plus
the licence files. The ~20 MB of C++ RAII bindings are deliberately left out: the
renderer and the ImGui Vulkan backend both use the C API. The headers are
otherwise byte-for-byte upstream.

They are compiled into the plug-in's include path (decision D5 in
`docs/VULKAN_GPU_PLAN.md`: mingw-w64 does not ship them and the build must be
self-contained). The obligation either grant imposes — keep the copyright and
permission notice in all copies — is met by the licence texts travelling with the
distribution, as this file does. No Vulkan import library is linked: the API is
reached at runtime through a dynamic loader (`spektra-core/gpu/sf_vulkan.c`), so
the `.8bf` import-table invariant (KERNEL32 / USER32 / GDI32 only) is preserved.

## 10. Not used

Stated because they are easy to assume from the surrounding ecosystem:

- **cimgui** is not vendored and not used. The dialog talks to Dear ImGui's C++
  API directly. The name still greps green in this repository, but only inside
  Dear ImGui's own `docs/`, where upstream offers it as a route to language
  bindings we do not take.
- **No Adobe SDK**, in any form [§7](#7-the-8bf-interface-no-adobe-code).
- **No OFX host layer, no OpenCL, no Direct3D.** The `.8bf` renders on the Vulkan
  GPU renderer, and the dialog is drawn by Dear ImGui's Vulkan backend. Vulkan is
  reached at runtime through a dynamic loader (`spektra-core/gpu/sf_vulkan.c`), so
  no Vulkan import library is linked. The CPU engine and the Direct3D 11 dialog
  backend are retired.

## 11. Effects-family references (consulted, not shipped)

The Effects family (`docs/DEVELOPMENT_PLAN.md` item 9) reimplements lens and
film effects from published optics and open-source references. These sources are
consulted at research time and are not vendored, compiled or shipped, so their
redistribution conditions are not triggered. They are indexed in
[`SOURCES.md`](SOURCES.md) and mapped, with the licence gate and per-formula
provenance, in [`docs/EFFECTS_FAMILY_REFERENCES.md`](docs/EFFECTS_FAMILY_REFERENCES.md).

All are GPL-3.0-or-later compatible: darktable (GPL-3.0), openfx-misc
(GPL-2.0-or-later), lensfun (LGPL-2.1; we reimplement the algorithms, we do not
link), purzos-ofx (MIT), opendefocus (EUPL-1.2, one-way compatible), LensStyle
(CC BY 4.0) and Photivra/engine (Apache-2.0, concept reference only).
stosifian/Aberrations carries no licence, so no code is copied from it; the
Zernike and Seidel optics it illustrates is published science. The published
optics itself (Seidel, Zernike, Petzval) is public domain and is reimplemented
from first principles. Mitsuba 3 (BSD-3-Clause) and hyperframes (Apache-2.0)
were evaluated and skipped or dropped; see the licence gate in the references
document. One carve-out: the lensfun *database content* (measured lens
coefficients, CC BY-SA 3.0) is transcribed into the shipped lens-profile
library; see §13.

E1 (Film Gate + Vignette), E2 (Lens Distortion), E3 (Bokeh), E4 (Chromatic
Aberration), E5 (Coma) and E6 (Petzval swirl) are implemented; the exact
formulae E2 researched, the resolution of the "circular fisheye" preset name, the E3
aperture model (openfx-misc DiscBlades signed-distance aperture, LensStyle
donut obstruction and energy-conserving kernel normalisation, with the radial
field-curvature CoC profile standing in for the depth-driven opendefocus
formula), the E4 lateral/axial CA model (lensfun TCA radial scale plus an
ACM-style tangential shear, with the per-channel axial defocus reusing the E3
Vogel-spiral gather; the darktable iterative raw-sensel correction and the
purzos radial split are reference-only), the E5 coma model (the third-order
Seidel wavefront and its transverse ray aberration, gathered as a Vogel-spiral
Monte-Carlo convolution of the source with the coma PSF; the stosifian
Zernike-expansion approach is reference-only), and the E6 Petzval swirl (the
rotational kernel orientation θ = k·r² rotating the E3 bokeh aperture and
cat's-eye clip, an extension of the E3 pass rather than a new pass; the
published Petzval optics is public domain) are recorded in the Lens Distortion,
Bokeh, Chromatic Aberration, Coma and Petzval sections of the references
document.

The film-body family (item 17) is implemented too: F1 light leaks, in
`SpektraFilmBody.comp`. F1 has no dedicated paper: the sensitometry basis
(Hurter and Driffield) is published science and the leak archetypes are our
own design. The former F2 (dust/scratches/hairs) and F3 (sprocket holes and
film edge) models were removed before the 0.3.0 tag on 2026-12-15 (see
`docs/DEVELOPMENT_PLAN.md` §Out); the sources they consulted are recorded in
`SOURCES.md` and none of them is referenced by the shipped code.

## 12. colour-science — BSD-3-Clause (build-time only)

The profile-curve generator (`spektra-core/gpu/tools/generate_profile_curves.py`)
is built on the [colour-science](https://github.com/colour-science/colour) Python
library (BSD 3-Clause, Copyright 2013 Colour Developers). It uses colour-science
for the spectral machinery the profiles need: the CIE 1931 standard observer,
illuminants and light sources, blackbody spectra, the log encoding/decoding curves
for the camera log formats, the colour-space conversions and chromatic adaptation,
and the Mallett 2019 sRGB reflectance basis
(`colour.recovery.MSDS_BASIS_FUNCTIONS_sRGB_MALLETT2019`). The build requires
numpy and scipy alongside it; CMake checks that all three import at configure
time, with no committed fallback and no version pin.

colour-science is a build-time tool only: it runs on the build machine and is
never linked into, copied into or shipped with the `.8bf`. Its BSD 3-Clause
redistribution conditions are therefore not triggered at ship time.

The Mallett 2019 basis numbers themselves are published data, not colour-science
intellectual property: Ian Mallett and Cem Yuksel, "Spectral Primary Decomposition
for Rendering with sRGB Reflectance", Eurographics Symposium on Rendering, 2019,
<https://doi.org/10.2312/SR.20191216>. The GPU path computes the basis from
colour-science at build time and embeds the result in the generated profile-curve
tables; the renderer reads those tables, so nothing in the shipping binary depends
on colour-science or on the retired `spektra_mallett_basis.h`.

## 13. lensfun database data — CC BY-SA 3.0

The built-in lens-profile library (plan item 15) transcribes measured
distortion, TCA and vignetting coefficients for nine stills lenses from the
[lensfun](https://github.com/lensfun/lensfun) database
(`data/db/slr-ussr.xml`, `slr-zeiss.xml`, `slr-canon.xml`, `slr-nikon.xml`),
(c) the lensfun authors, licensed CC BY-SA 3.0
(`data/COPYING.CC_BY-SA_3.0`). The library's eleven entries carry lensfun data
in nine only: the first is the identity Custom profile and the last, Joseph
Petzval 55 mm, is our own artistic approximation anchored to two ray-trace
studies ("The Petzval profile" section of `docs/LENS_SIMULATION_RESEARCH.md`);
neither is a derivative work of the database, and the CC BY-SA 3.0 scope
covers the nine fitted profiles alone. The coefficients are not vendored verbatim:
each profile stores undistort coefficients fitted offline to the shader's
radial family, with the lensfun models' origin scale folded into the profile's
scale, and the vignetting and TCA curves fitted to E1 and E4. The fitting
method, the per-profile numbers and the conventions are recorded in
`docs/LENS_SIMULATION_RESEARCH.md`. The derived coefficients in
`hosts/ps8bf/src/sf_gui_imgui.cpp` are a derivative work of the database
content and are shared under CC BY-SA 3.0 with the same attribution; no
lensfun code is copied or linked (the algorithm side is covered by §11).

## 14. lenswright-derived lens profiles — CC BY-SA 4.0

The JSON-driven lens library is separate from the legacy lensfun table. Its
source records are vendored at `spektra-core/gpu/data/lens_profiles/`; the build
compiles their aperture parameter packages into `lens_profiles_generated.h`.
The current Leica Summicron-M 35 mm f/2 ASPH. record is copied unchanged from
lenswright's `profiles/leica_summicron_m_35mm_f2_asph.json`.

Attribution and licence obligations:

- **Leica Camera AG**, *LEICA SUMMICRON-M 35 mm f/2 ASPH. Technical Data*,
  January 2016. The manufacturer datasheet and graphics remain Leica's property;
  the published measurements are cited for provenance, not claimed as Leica's
  endorsement of this plug-in.
- **FartherOut / lenswright**, 2026, is credited for the vector traces, fitting,
  provenance and generated profile data. The lenswright profile data is offered
  under **CC BY-SA 4.0**; its `LICENSE-DATA.md` and `CREDITS.md` carry the full
  notices. The raw datasheet itself is not vendored in this repository.
- **FartherOut / stockwright** is credited for the vector extraction and
  provenance approach adapted by lenswright; stockwright itself is not vendored.
  Its separate film/paper profile schema and Andrea Volpato's film/paper data
  notices are not reused by lenswright's lens profile schema.

The generated values are bounded approximations to the existing shader models,
not measurement-grade optical simulation. The data README records the exact
aperture scope and the unsupported phenomena that remain neutral.

The lens-effect shaders are implemented in this project, guided by the
OFX/Vulkan parameter surface and published optics references. Their external
parameter/GPU lineage, where applicable, is the OFX project, not Andrea Volpato's
Python reference or lenswright. The OFX code and parameter surface actually
reused here are credited in §4. The available OFX source uses a different
preset format and does not contain the later Effects implementation; see
`docs/EFFECTS_FAMILY_FINDINGS.md`.

## Keeping this file honest

When a dependency is added, vendored, updated or dropped, change this file in the
same commit, and re-check the About modal in `hosts/ps8bf/src/sf_gui_imgui.cpp`
(the host's `filterSelectorAbout` is deliberately just a pointer to it): the data
attribution in particular is a licence condition, not a courtesy. The same
applies to the provenance ledger in [`SOURCES.md`](SOURCES.md): when a phase
that uses external sources is complete, its entries in both files are updated in
the same commit, before the next phase starts.
