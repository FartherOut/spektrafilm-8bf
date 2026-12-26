# Athanor 2027 reflectance LUT

Reflectance-family spectral upsampling data for the Vulkan renderer's
`Athanor2027` RGB-to-raw method.

## Provenance

- Author: **Paulo Cunha Martins — Alchemy Color**.
- Source: <https://github.com/alchemy-color/athanor>, Athanor 2027 version 1.0
  (released 2026-12-17).
- Vendored commit: `826272ba372b018f3051003bfff7f5e53a2feefe`.
- Source files: `tables/athanor2027_reflectance_xy_tc.npy` and its `.toml`
  descriptor, copied unmodified. The upstream data licence, third-party notices
  and credits are retained here as `LICENSE-DATA.md`, `NOTICE.md` and
  `CREDITS.md`. Paths in those upstream notices refer to the source repository;
  only the files listed above are vendored in this directory.

## Format and use

`athanor2027_reflectance_xy_tc.npy` is little-endian float16 with shape
`(192, 192, 81)`: 380–780 nm at 5 nm steps on the 192×192 triangular
chromaticity grid, using the CIE 1931 2-degree observer. The descriptor specifies
D65 scene illumination, `midgray = 0.184` and `bounded = false`. Reflectance is
not clipped to 1; values above 1 are intentional.

The renderer consumes this table through the same D65 reflectance path as
Arctic 2026: relight by each film's reference illuminant, integrate against its
sensitivity, and normalize by the table's D65 scene-white response. The runtime
uses D65-adapted input matrices. The process-negative paper response remains on
the Hanatos irradiance table because no Athanor printer-weight consume path is
defined.

## Licence and build-time conversion

The table is **CC BY-SA 4.0**, copyright © 2024–2026 Paulo Cunha Martins —
Alchemy Color. Attribution must name “Paulo Cunha Martins - Alchemy Color
(Athanor 2027)”, link the licence, identify changes, and preserve share-alike
terms. See `LICENSE-DATA.md` and `THIRD-PARTY-NOTICES.md`.

At build time, `generate_profile_curves.py --athanor-output` converts the
float16 payload to little-endian float32 without clipping and embeds it as
`SpektraAthanor2027Spectra.f32`. The generated float32 file is a build artefact
and is not committed.
