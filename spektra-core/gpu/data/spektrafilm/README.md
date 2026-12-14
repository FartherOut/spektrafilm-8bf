# spektrafilm GPU data (profiles, filters, spectral upsampling LUT)

Film profiles, optical filter transmission data and the Hanatos 2025 spectral
upsampling LUT that the Vulkan renderer's film simulation consumes. The build
generates the GPU assets (`.f32` LUTs and the profile-curve tables) from this data
at configure time with `generate_profile_curves.py`; the generated files are build
artefacts and are not committed, so this tree is the single source of truth.

## Provenance

Every file here is Andrea Volpato's spektrafilm data, copied from the
`Resources/data` tree of the spektrafilm OFX plug-in
(<https://github.com/chaert-s/spektrafilm-ofx>, GPL-3.0, Aedan Diez), which
redistributes it. The copy was verified byte-for-byte against Andrea Volpato's own
repository (<https://github.com/andreavolpato/spektrafilm>) at the commits the OFX
tree was snapshotted from:

| Component | Matches `andreavolpato/spektrafilm` at | Date |
|---|---|---|
| 28 top-level profiles (`profiles/*.json`) | `c4f2d23` ("hanatos2025 adaptation poly4 prototype") | 2026-05-15 |
| 28 archive profiles (`profiles/archive/*.json`) | `26eabba` ("per stock spectral containment of hanatos2025") | 2026-04-29 |
| 17 optical filters (`filters/`) | `c4f2d23` | 2026-05-15 |
| Spectral LUT (`luts/spectral_upsampling/irradiance_xy_tc.npy`) | `c4f2d23` | 2026-05-15 |

The top-level profiles, filters and spectral LUT are byte-identical to `c4f2d23`,
including the profiles' `metadata` block. The archive profiles match `26eabba` in
every `data` field (the OFX tree carries them without the `metadata` block). The
spectral LUT is additionally bit-identical to the `spectra_lut.f32` payload of the
CC BY-SA 4.0 darktable-spektrafilm pack.

## Licence era

These files are a snapshot taken **before** Andrea Volpato re-licensed his profile
data. The top-level profiles' own `metadata` states "licensed under GNU GPL v3.0",
and that is accurate for the version they are: Andrea's re-licensing to CC BY-SA
4.0 (commit `ad5c8d2`, 2026-05-28, "refit and update license of profiles")
post-dates the OFX snapshot (initial commit 2026-05-18; archive profiles added
2026-05-22) and also refit the curve data, so it does not cover these earlier
files. The spectral LUT's content is, however, also carried bit-identically by the
CC BY-SA 4.0 darktable pack, so it is consistent with that licence too.

All of the licences in play (GPL v3.0 for the profiles, GPL-3.0 for the OFX
redistribution, CC BY-SA 4.0 for the spectral LUT's pack content) are compatible
with this project's GPL-3.0-or-later. The attribution obligations are recorded in
`THIRD-PARTY-NOTICES.md`; Andrea Volpato is credited as the author of all of it.

## What is deliberately absent

The `standards/` folder (SMPTE ST 2065-2 APD printer-timing CSVs) that the OFX
tree also carries is **not** vendored here: those CSVs are licensed material,
and the Academy Printer Density feature that consumed them was removed from
this port on 2026-12-14 (superseding decision D7 in `docs/VULKAN_GPU_PLAN.md`),
so the generator no longer references them at all.

## Format

- `profiles/*.json`: 28 film/photo-paper profiles. Each carries `metadata`
  (version 0.3.2, copyright, creation date, GPL v3.0 licence note, citation,
  datasource), `info` (stock, type, stage, channel model, densitometer, etc.) and
  `data` (wavelengths, log sensitivity, Hanatos2025 adaptation parameters, channel
  densities, base/midscale densities, log exposure, density curves).
- `profiles/archive/*.json`: 28 archive profiles in an `info` + `data` layout (no
  `metadata` block). Their `data` carries the per-stock `bandpass_hanatos2025`
  that the generator folds into the film sensitivities.
- `filters/`: optical filter transmission data. `dichroics/` (Durst digital light,
  Edmund Optics, Thorlabs CMY dichroics), `heat_absorbing/` (Schott KG1/KG3/KG5),
  `lens_transmission/` (Canon 24 mm f/2.8 IS) and `neutral_print_filters.json`.
- `luts/spectral_upsampling/irradiance_xy_tc.npy`: NumPy v1.0, little-endian
  float16, shape (192, 192, 81). The Hanatos 2025 spectral irradiation/upsampling
  LUT (380-780 nm at 5 nm steps).

## Build-time use

`generate_profile_curves.py` reads this tree through `SPEKTRAFILM_DATA_DIR` and
emits the GPU assets (`SpektraGeneratedProfileCurves.cpp`,
`SpektraGeneratedProfileCounts.h`, `SpektraArctic2026Spectra.f32`, and the Hanatos
spectra LUT via `--hanatos-output`). The generated `.f32` files are build artefacts
and are not committed, so a stale LUT cannot drift from the data.