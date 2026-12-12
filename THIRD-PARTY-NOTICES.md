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

- **darktable's GPL-3.0-or-later** for the engine: notices stay attached to the
  files, and the whole work stays under the same licence.
- **CC BY-SA 4.0** for the film/paper data pack: attribution must travel with
  every copy and every derivative, in any format, and the licence names "an app's
  About screen" as a place it belongs. Our pack is a *modified* derivative, so
  the modification note travels too.

Everything else is permissive (MIT, BSD-2-Clause, Apache-2.0, public domain) or
consulted at maintenance time without being compiled or shipped.

## What ships inside `spektrafilm.8bf`

| Component | Licence | Where it lives | What it requires, and where it is satisfied |
|---|---|---|---|
| darktable `spektra` stage and support code | GPL-3.0-or-later | `spektra-core/third_party/darktable/` | Own notices kept verbatim in each file; this file names the tree. [§1](#1-darktable-the-spektra-stage--gpl-30-or-later) |
| spektrafilm film/paper data pack | CC BY-SA 4.0 + author's preamble | derived into `spektra-core/data/pack`, embedded as resources | Author, source URL, licence and modification note on both About surfaces. [§2](#2-the-data-pack--cc-by-sa-40--authors-preamble) |
| Dear ImGui 1.93 (full release tree vendored, two backend files patched; built from core + Win32 / DX11 backends) | MIT | `hosts/ps8bf/third_party/imgui/` | `LICENSE.txt` kept unmodified; full text reproduced here. [§6](#6-dear-imgui-193--mit) |
| `imstb_rectpack.h`, `imstb_textedit.h`, `imstb_truetype.h` (inside ImGui) | public domain / MIT, dual | same tree | Header of each file states both grants; nothing further required. [§6](#6-dear-imgui-193--mit) |
| Mallett 2019 sRGB reflectance basis table | numbers are published data; the header we ship is GPL-3.0-or-later | `spektra-core/third_party/darktable/spektra_mallett_basis.h` | Banner records where the table was taken from. [§5](#5-spektrafilm-rs--gpl-30-reference-only) |
| Khronos Vulkan-Headers (C headers only, v1.4.370) | Apache-2.0 OR MIT; this project uses the Apache-2.0 option | `spektra-core/third_party/vulkan-headers/` | `LICENSE.md` and both full texts kept unmodified in `LICENSES/`; headers byte-for-byte upstream. [§9](#9-khronos-vulkan-headers--apache-20-or-mit) |
| `.8bf` interface declarations | ours; no Adobe licence involved | `hosts/ps8bf/pi/` | Nothing to pass on — no Adobe file is in the tree. [§7](#7-the-8bf-interface-no-adobe-code) |

Not in the binary, but in the repository: the pinned submodule
[`upstream/spektrafilm-ofx`](https://github.com/chaert-s/spektrafilm-ofx)
(GPL-3.0), read at pack-derivation time for its archived bandpass [§4](#4-spektrafilm-ofx--gpl-30),
and the git-ignored reference clones fetched by `tools/fetch-sources.sh` [§3](#3-spektrafilm-andrea-volpato--gpl-30),
[§5](#5-spektrafilm-rs--gpl-30-reference-only), [§8](#8-vkdt--johannes-hanika--bsd-2-clause-reference-only).
The Effects-family references [§11](#11-effects-family-references-consulted-not-shipped)
are consulted at research time and are in neither the repository nor the binary.

## 1. darktable: the `spektra` stage — GPL-3.0-or-later

The engine is the `spektra` spectral film-simulation stage from
[darktable](https://github.com/darktable-org/darktable), ported file-by-file into
`spektra-core/third_party/darktable/` (`spektrafilm.c`, `spektra_core.{c,h}`,
`spektra_sim.{c,h}`, `grain.h`, `imagebuf.c`, `gaussian.{c,h}`), plus the small
shims under `spektra-core/shims/` that replace darktable's host coupling.

Each vendored file keeps darktable's own notice verbatim (only the copyright
years differ from file to file — 2012-2026, 2016-2025, 2026):

> This file is part of darktable,
> Copyright (C) 2026 darktable developers.
>
> darktable is free software: you can redistribute it and/or modify
> it under the terms of the GNU General Public License as published by
> the Free Software Foundation, either version 3 of the License, or
> (at your option) any later version.

That "or any later version" is why this project may grant GPL-3.0-or-later rather
than GPL-3.0-only.

`spektra-core/shims/dt_stubs.c` additionally holds `dt_gaussian_kernel_1d` and
`dt_gaussian_yvv_coeffs` copied **verbatim** from darktable's
`src/common/gaussian.c` (master @ `8c64bf7ca9a8`) so the CPU blur stays
bit-identical to darktable's; those two functions remain © the darktable
developers, and the file's header says so.

## 2. The data pack — CC BY-SA 4.0 + author's preamble

The film and paper profiles embedded in the binary come from
[darktable-org/darktable-spektrafilm](https://github.com/darktable-org/darktable-spektrafilm)
(pinned submodule, `packs/0.3.3`), which repackages Andrea Volpato's spektrafilm
profiles unmodified. The licence text is kept byte-for-byte at
`spektra-core/third_party/darktable-spektrafilm/LICENSE` — its author asks that
the file not be changed — and it requires that every copy and derivative preserve
the author's name, the canonical source URL, the licence notice, and a note of
what was modified and by whom.

The attribution, in the form the licence suggests:

```
Derived from spektrafilm by Andrea Volpato
https://github.com/andreavolpato/spektrafilm
Licensed CC BY-SA 4.0
Modified by this project: the archived Hanatos2025 bandpass carried by the
spektrafilm OFX plug-in's profile archive is folded into the film
sensitivities of 20 profiles (tools/merge_bandpass_hanatos2025.py, run by
tools/sync_pack.py). Everything else is the unmodified 0.3.3 pack.
```

Both About surfaces show this: the dialog's License section (reached from its
About button), and the host-invoked About, which is the plug-in's answer to
`filterSelectorAbout` for hosts that ask a plug-in about itself instead of opening
its dialog.
The share-alike condition is satisfied by the same grant — the pack stays
CC BY-SA 4.0 and the plug-in that embeds it is GPL-3.0-or-later, which the pack's
preamble anticipates for tools built on top of it.

The author's preamble also asks, beyond the legal floor, that the name
"spektrafilm" not be used as branding for a derived product. This project is named
after the engine it implements and says so on the About screen; the plug-in is not
presented as an official spektrafilm product.

### 2a. The Arctic2026 spectral upsampling LUT — CC BY-SA 4.0

The Vulkan renderer's `Arctic2026` RGB-to-raw method consumes a reflectance-family
spectral upsampling LUT (beta04) from the `experimental` branch of
[andreavolpato/spektrafilm](https://github.com/andreavolpato/spektrafilm)
(`src/spektrafilm/data/luts/spectral_upsampling/arctic2026beta04_reflectance_xy_tc.npy`
and its `.toml` manifest). The data is (c) Andrea Volpato, licensed CC BY-SA 4.0
under the upstream project's terms ("spektrafilm profiles, LUTs, and direct
derivatives by Andrea Volpato"), the same licence as the data pack above. It is
vendored unmodified at `spektra-core/gpu/data/arctic2026beta04/` (with a
provenance README) and converted to float32 at build time; the conversion is a
format change, not a derivative work in the licence sense, and the share-alike
condition is satisfied by the same GPL-3.0-or-later grant as the pack.

### 2b. The vendored GPU data — Andrea Volpato's spektrafilm data

The Vulkan renderer's film simulation consumes Andrea Volpato's spektrafilm data,
vendored at `spektra-core/gpu/data/spektrafilm/` (with a provenance README): 28
film/photo-paper profiles, 28 archive profiles carrying the per-stock
`bandpass_hanatos2025`, 17 optical filter transmission sets and the Hanatos 2025
spectral upsampling LUT. The build generates the GPU assets from this data at
configure time; the generated `.f32` LUTs are embedded in the binary.

Provenance, verified byte-for-byte against
[andreavolpato/spektrafilm](https://github.com/andreavolpato/spektrafilm): the 28
top-level profiles, the 17 filters and the spectral LUT match commit `c4f2d23`
(2026-05-15), including the profiles' `metadata` block; the 28 archive profiles
match commit `26eabba` (2026-04-29) in every `data` field. The data was copied
from the spektrafilm OFX plug-in's `Resources/data` tree
([chaert-s/spektrafilm-ofx](https://github.com/chaert-s/spektrafilm-ofx),
GPL-3.0, Aedan Diez), which redistributes it.

The licence situation, stated plainly because it is easy to get wrong: these files
are a snapshot taken **before** Andrea Volpato re-licensed his profile data to
CC BY-SA 4.0. His re-licensing (commit `ad5c8d2`, 2026-05-28, "refit and update
license of profiles") both changed the licence and refit the curve data, so it
does not cover these earlier files. The top-level profiles' own metadata states
"licensed under GNU GPL v3.0", which is accurate for the version they are. The
spectral LUT's content is additionally carried bit-identically by the CC BY-SA 4.0
darktable pack ([§2](#2-the-data-pack--cc-by-sa-40--authors-preamble)), so it is
consistent with that licence too.

The attribution obligation is the same under any of these licences: Andrea Volpato
is the author, and his name, the canonical source URL and the licence notice
travel with the data. The profiles carry his copyright notice in their metadata,
and the vendored tree's README records the provenance and the licence era. This
project is GPL-3.0-or-later, which is compatible with GPL v3.0, GPL-3.0 and
CC BY-SA 4.0, so the combined work stays under this project's grant.

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is deliberately not vendored (decision D7): those CSVs are
licensed material. The generator degrades gracefully without them.

One boundary worth spelling out, because the vendored tree contains a file with
"LUT" in its name: the OFX repo's `SPEKTRAFILM_OFX_LUT_LICENSE.txt`
([§4](#4-spektrafilm-ofx--gpl-30)) governs LUT files *exported by* the plug-in.
The vendored `irradiance_xy_tc.npy` is an *input* resource (Andrea Volpato's
data), not an exported LUT, so that licence does not reach it.

## 3. spektrafilm (Andrea Volpato) — GPL-3.0

<https://github.com/andreavolpato/spektrafilm> — the original Python research
implementation and the profile-generation foundation the data pack descends from.
Consulted as a reference implementation (git-ignored clone,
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
modelling powered by spektrafilm." — with the repository URL under it.

`CITATION.cff` also records the author's affiliation as KTH Royal Institute of
Technology, Sweden. That is bibliographic metadata for academic citation: the
`preferred-citation` entry omits it and the requested credit line does not include
it, so it is recorded here rather than taking a line in the dialog. See
[`SOURCES.md`](SOURCES.md) for the same note in context.

## 4. spektrafilm OFX — GPL-3.0

<https://github.com/chaert-s/spektrafilm-ofx>, pinned as a submodule at
`upstream/spektrafilm-ofx` (`86476afc`). We read its
`Resources/data/profiles/archive` at pack-derivation time to fold the archived
`bandpass_hanatos2025` into the pack, and use its parameter surface and tooltips
as the reference for our own dialog. The GPU simulation path (phase 2 of
`docs/VULKAN_GPU_PLAN.md`) is derived from it as well: the parameter bridge
(`hosts/ps8bf/src/sf_gpu_params.cpp`) follows its `RenderParams` field set,
`ColorSpace` enumeration and sentinel conventions, and the Vulkan renderer
(`spektra-core/gpu/SpektraVulkanRenderer.cpp` and its headers) is a
near-verbatim port of its compute renderer. The bridge is compiled into the
`.8bf`; the renderer joins it when the GPU render path is wired in (phase 4
cutover). Both are GPL-3.0-or-later derivative works of this section's
upstream.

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
GPL-3.0. It is consulted at maintenance time, not compiled or shipped. One thing
it does supply is provenance: `crates/spektrafilm-core/src/mallett.rs`
(`MALLETT2019_BASIS`) is the table `tools/gen_mallett_basis.py` bakes into
`spektra-core/third_party/darktable/spektra_mallett_basis.h`, which *is* compiled
in. The generated header's banner records that chain, and the underlying numbers
are the published Mallett (2019) sRGB reflectance basis.

## 6. Dear ImGui 1.93 — MIT

The parameter dialog is [Dear ImGui](https://github.com/ocornut/imgui) with the
Win32 and Direct3D 11 backends, vendored under `hosts/ps8bf/third_party/imgui/`
and compiled into the plug-in (`imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`,
`imgui_widgets.cpp`, `backends/imgui_impl_win32.cpp`,
`backends/imgui_impl_dx11.cpp`). Those six are what the plug-in is built from:
the preprocessor opens fourteen files in that tree and nothing else in it is
compiled or linked. What is *vendored* is wider — the complete v1.93.0 release
tree, 304 files at upstream commit `c1aaac65`, kept whole so it can be diffed
against an upstream release and upgraded by copying a tree rather than
reconstructing a file list (`SOURCES.md` splits which files are which). Two of
those files are modified here, both backends and both to keep GPU and desktop
composition DLLs out of the static import table; they carry a
`[SPEKTRAFILM PATCH]` comment at the change and `SOURCES.md` gives each reason.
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

The film sensitivities in the data pack follow the Hanatos 2025 spectral
irradiation model from [Johannes Hanika's vkdt](https://github.com/hanatos/vkdt)
(`src/pipe/modules/filmsim/`), which is BSD-2-Clause,
"copyright 2019 johannes hanika". We consult that tree at maintenance time
(`tools/fetch-sources.sh`) and compile nothing from it, so its redistribution
condition is not triggered; the model is acknowledged here and in the data pack's
own provenance because the look depends on it.

Worth spelling out, because vkdt's own readme warns that parts of it are GPL-3
and that its LGPL and public-domain parts should be handled with care: the
repository ships both `LICENCE.bsd2` and `LICENCE.gpl3`, and its rule is that the
BSD grant covers a file "if not clearly marked otherwise in the respective source
files". No file under `src/pipe/modules/filmsim/` carries a per-file notice, so
the BSD default covers the whole module we read; the only licence wording inside
it is in `readme.md` and `mklut-profiles.py`, and both concern the CC BY-SA 4.0
spektrafilm profile data that [§2](#2-the-data-pack--cc-by-sa-40--authors-preamble)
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
- **No OFX host layer, no OpenCL.** The `.8bf` still renders on the CPU engine;
  the Vulkan framework (dynamic loader + device, phase 1 of
  `docs/VULKAN_GPU_PLAN.md`) is compiled in but not yet on the render path.
  Direct3D 11 is used only to draw the dialog, and it is loaded at runtime rather
  than linked.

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
document.

E1 (Film Gate + Vignette), E2 (Lens Distortion), E3 (Bokeh) and E4 (Chromatic
Aberration) are implemented; the exact formulae E2 uses, the resolution of the
"circular fisheye" preset name, the E3 aperture model (openfx-misc DiscBlades
signed-distance aperture, LensStyle donut obstruction and energy-conserving
kernel normalisation, with the radial field-curvature CoC profile standing in
for the depth-driven opendefocus formula), and the E4 lateral/axial CA model
(lensfun TCA radial scale plus an ACM-style tangential shear, with the
per-channel axial defocus reusing the E3 Vogel-spiral gather; the darktable
iterative raw-sensel correction and the purzos radial split are reference-only)
are recorded in the Lens Distortion, Bokeh and Chromatic Aberration sections of
the references document.

## Keeping this file honest

When a dependency is added, vendored, updated or dropped, change this file in the
same commit, and re-check the two About surfaces in
`hosts/ps8bf/src/sf_gui_imgui.cpp` and `hosts/ps8bf/src/plugin_main.c`: the pack
attribution in particular is a licence condition, not a courtesy. The same
applies to the provenance ledger in [`SOURCES.md`](SOURCES.md): when a phase
that uses external sources is complete, its entries in both files are updated in
the same commit, before the next phase starts.
