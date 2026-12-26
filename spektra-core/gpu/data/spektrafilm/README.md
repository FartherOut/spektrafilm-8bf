# spektrafilm GPU data (profiles, filters, spectral upsampling LUT)

Film profiles, optical filter transmission data and the Hanatos 2025 spectral
upsampling LUT that the Vulkan renderer's film simulation consumes. The build
generates the GPU assets (`.f32` LUTs and the profile-curve tables) from this data
at configure time with `generate_profile_curves.py`; the generated files are build
artefacts and are not committed, so this tree is the single source of truth.

## Provenance

Every file here is Andrea Volpato's spektrafilm data. The 28 top-level profiles,
`filters/neutral_print_filters.json` and `license/SPEKTRAFILM_LICENSE.txt` were
re-vendored on 2026-12-16 byte-for-byte from Andrea Volpato's repository
(<https://github.com/andreavolpato/spektrafilm>) at commit `3bb2c2d`
(2026-06-07), the CC BY-SA 4.0 refit era. The rest of the tree predates that
re-vendoring: it was copied from the `Resources/data` tree of the spektrafilm OFX
plug-in (<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez),
which redistributes it, verified byte-for-byte against Andrea's repository at the
commits the OFX tree was snapshotted from:

| Component | Matches `andreavolpato/spektrafilm` at | Date |
|---|---|---|
| 28 top-level profiles (`profiles/*.json`) | `3bb2c2d` (CC BY-SA 4.0 refit, v0.3.2) | 2026-06-07 |
| `filters/neutral_print_filters.json` | `3bb2c2d` | 2026-06-07 |
| `license/SPEKTRAFILM_LICENSE.txt` | `3bb2c2d` | 2026-06-07 |
| 28 archive profiles (`profiles/archive/*.json`) | `26eabba` ("per stock spectral containment of hanatos2025") | 2026-04-29 |
| Remaining optical filters (`filters/`) | `c4f2d23` | 2026-05-15 |
| Spectral LUT (`luts/spectral_upsampling/irradiance_xy_tc.npy`) | `c4f2d23` | 2026-05-15 |

The re-vendored profiles are byte-identical to `3bb2c2d`, including their
`metadata` block (version 0.3.2, CC BY-SA 4.0 licence note) and the refit
`density_curves`, `density_curves_layers` and new `density_curves_model` data.
The archive profiles match `26eabba` in every `data` field (the OFX tree carries
them without the `metadata` block); they were not touched by the refit. The
spectral LUT is unchanged since `c4f2d23` and is additionally bit-identical to
the `spectra_lut.f32` payload of the CC BY-SA 4.0 darktable-spektrafilm pack.

## Licence era

The top-level profiles and the neutral print filter database are from the
CC BY-SA 4.0 era: their own `metadata` states "Licensed under CC BY-SA 4.0",
and `license/SPEKTRAFILM_LICENSE.txt` (Andrea's preamble, unmodified) covers
them and their direct derivatives, which includes the generated GPU curve
tables. The archive profiles and the spectral LUT pre-date the re-licensing;
the LUT's content is carried bit-identically by the CC BY-SA 4.0 darktable
pack, so it is consistent with that licence too.

All of the licences in play (CC BY-SA 4.0 for the refit profiles, neutral
filters and LUT content; GPL v3.0-era for the archive profiles) are compatible
with this project's GPL-3.0-or-later. The attribution obligations are recorded
in `THIRD-PARTY-NOTICES.md`; Andrea Volpato is credited as the author of all
of it.

## What is deliberately absent

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is **not** vendored here: those CSVs are licensed material,
and the Academy Printer Density feature that consumed them was removed from
this port on 2026-12-14 (superseding decision D7 in `docs/VULKAN_GPU_PLAN.md`),
so the generator no longer references them at all.

## Format

- `profiles/*.json`: 28 film/photo-paper profiles. Each carries `metadata`
  (version 0.3.2, copyright, creation date, CC BY-SA 4.0 licence note, citation,
  datasource), `info` (stock, type, stage, channel model, densitometer, etc.) and
  `data` (wavelengths, log sensitivity, Hanatos2025 adaptation parameters, channel
  densities, base/midscale densities, log exposure, density curves, layer density
  curves, fitted `density_curves_model`).
- `profiles/archive/*.json`: 28 archive profiles in an `info` + `data` layout (no
  `metadata` block). Their `data` carries the per-stock `bandpass_hanatos2025`
  that the generator folds into the film sensitivities.
- `filters/`: optical filter transmission data. `dichroics/` (Durst digital light,
  Edmund Optics, Thorlabs CMY dichroics), `heat_absorbing/` (Schott KG1/KG3/KG5),
  `lens_transmission/` (Canon 24 mm f/2.8 IS) and `neutral_print_filters.json`.
- `license/SPEKTRAFILM_LICENSE.txt`: Andrea Volpato's CC BY-SA 4.0 preamble for
  the profiles, LUTs and direct derivatives, kept unmodified.
- `luts/spectral_upsampling/irradiance_xy_tc.npy`: NumPy v1.0, little-endian
  float16, shape (192, 192, 81). The Hanatos 2025 spectral irradiation/upsampling
  LUT (380-780 nm at 5 nm steps).

## Build-time use

`generate_profile_curves.py` reads this tree through `SPEKTRAFILM_DATA_DIR` and
emits the GPU assets (`SpektraGeneratedProfileCurves.cpp`,
`SpektraGeneratedProfileCounts.h`, `SpektraArctic2026Spectra.f32`,
`SpektraAthanor2027Spectra.f32`, and the Hanatos spectra LUT via
`--hanatos-output`). The generated `.f32` files are build artefacts
and are not committed, so a stale LUT cannot drift from the data.