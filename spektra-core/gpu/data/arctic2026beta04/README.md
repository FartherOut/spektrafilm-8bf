# Arctic2026 beta04 spectral upsampling LUT

Reflectance-family spectral upsampling LUT for the Vulkan renderer's
`Arctic2026` RGB-to-raw method.

## Provenance

- Source: `andreavolpato/spektrafilm`, `experimental` branch,
  `src/spektrafilm/data/luts/spectral_upsampling/arctic2026beta04_reflectance_xy_tc.npy`
  (+ `.toml` sidecar manifest).
- Fetched 2026-12-09 from
  `https://raw.githubusercontent.com/andreavolpato/spektrafilm/experimental/...`.
- Upstream commit at fetch time: the `experimental` branch head
  ("feat: single lut bake with params", 2026-07-08).

## Licence

The data is (c) Andrea Volpato, licensed CC BY-SA 4.0 under the upstream
project's terms ("spektrafilm profiles, LUTs, and direct derivatives by
Andrea Volpato"). CC BY-SA 4.0 is compatible with this project's GPL-3.0-or-later
and is recorded in `THIRD-PARTY-NOTICES.md`.

## Format

- `arctic2026beta04_reflectance_xy_tc.npy`: NumPy v1.0, little-endian float16,
  shape (192, 192, 81). Unit-bright surface reflectance R(lambda) on a 192x192
  triangular chromaticity (tc) grid, 380-780 nm at 5 nm steps, CIE 1931 2-degree
  observer. Unbounded metamer: R may exceed 1 (peaks around 4).
- `arctic2026beta04_reflectance_xy_tc.toml`: descriptor manifest. Key fields:
  `kind = "reflectance"`, `scene_illuminant = "D65"`, `midgray = 0.184`,
  `bounded = false`.

## Build-time conversion

The shipping build converts the float16 payload to little-endian float32 at build
time (`generate_profile_curves.py --arctic-output`) and embeds the result as the
`SpektraArctic2026Spectra.f32` GPU asset. The float32 file is a build artefact
and is not committed.
