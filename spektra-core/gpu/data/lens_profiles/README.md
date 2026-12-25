# lenswright lens profiles

This directory is the source-data folder for the plug-in's JSON-driven lens
library. It is separate from `data/spektrafilm/profiles/`: that directory is the
upstream spektrafilm film/paper data pack, while these records are lenswright
profiles derived from manufacturer datasheets.

## Add a lens

Copy one complete lenswright `profile.json` into this directory, keeping its
filename and contents unchanged:

Set `LENSWRIGHT_PROFILE` to the desired profile file, then copy it without
changing its contents:

```sh
cp "$LENSWRIGHT_PROFILE" spektra-core/gpu/data/lens_profiles/
```

Source entries in the JSON use `filename` with only the PDF basename. Local
input directories and paths are not stored in profile metadata.

No second plugin-specific JSON file is needed. The build runs
`spektra-core/gpu/tools/gen_lens_profiles.py` and emits
`lens_profiles_generated.h` into the build directory. That generated header is a
build artefact; do not commit it or edit it by hand. Adding or editing a JSON
file triggers regeneration in both the CMake and `build-mingw.sh` builds.

Each file must use lenswright schema `lenswright-profile`, version 1, with a
unique lowercase `id`, a display `name`, source provenance, and a non-empty
`apertures` object. Every aperture needs a complete `parameters` package. The
build rejects missing or unknown fields, non-finite or out-of-range values,
duplicate lens ids, duplicate JSON keys, and numerically duplicate aperture
stops. Lenses and apertures are emitted in deterministic sorted order.

The selector offers only the stops present in `apertures`. There is no
interpolation or extrapolation: the Leica record offers exactly f/2, f/2.8 and
f/5.6. Selecting an aperture replaces the lens-effect values with that exact
package; it does not alter film/paper, exposure, grain, film gate, light leaks,
or other look settings. The film-gate keys in a lenswright package are accepted
for compatibility but are camera-body controls and are not applied here.
Unsupported optical phenomena remain neutral rather than being inferred from
lens metadata.

## Provenance and licensing

The current Leica record is a byte-for-byte copy of lenswright's
`leica_summicron_m_35mm_f2_asph.json`. Its raw traces, calibration, fit residuals
and source locators remain in lenswright; only the compiled parameter packages
are used by the plug-in.

- Leica Camera AG, *LEICA SUMMICRON-M 35 mm f/2 ASPH. Technical Data*, January
  2016. The manufacturer datasheet and its graphics remain Leica's property;
  the published measurements are cited for provenance.
- FartherOut / lenswright, 2026, is credited for the vector traces, fits and
  generated profile data. The lenswright profile data is offered under
  CC BY-SA 4.0; retain the notices in lenswright's `LICENSE-DATA.md` and
  `CREDITS.md` when redistributing it.
- FartherOut / stockwright is credited for the vector extraction and provenance
  approach adapted by lenswright; stockwright itself is not vendored. Its separate
  film/paper profile schema and Andrea Volpato's film/paper data notices are not
  reused by this lens profile schema.
- The preset compatibility contract was inspected from spektrafilm-8bf's C/C++
  sources at `a3c4890`; OFX/Aedan Diez is the parameter/GPU lineage where
  applicable. Andrea Volpato's spektrafilm credit in `THIRD-PARTY-NOTICES.md` §3
  concerns film/paper data and film modeling, not this lens profile schema.

This is a development integration, not a claim of measurement-grade optical
simulation or visual validation. The generated values are bounded approximations
to the plug-in's existing shader models.
