# Lens profiles

This directory contains the JSON source records for the plug-in's lens library.
Use one JSON file per single lens or per lens family. A family record contains
one or more discrete focal-length variants in its `variants` list, each with a
complete version 1 profile and exact aperture packages. Records use lenswright
schema `lenswright-profile` version 1 or `lenswright-family` version 1.

## Add a profile

1. Create a complete single-lens profile with a unique `id`, a display `name`,
   source metadata, measured charts, and a non-empty `apertures` object. Every
   aperture needs a complete `parameters` package. A family instead has a unique
   `id`, `name`, `manufacturer`, and a non-empty `variants` list. Each variant
   has an explicit `focal_length_mm` and a complete version 1 profile.
2. Copy the JSON into this directory without changing its filename or contents:

   ```sh
   cp profile.json spektra-core/gpu/data/lens_profiles/
   ```

3. Store only the source PDF basename in `sources[].filename`; never store local
   input paths.
4. Use only exact measured aperture stops and focal variants. Do not interpolate
   or extrapolate, and leave effects without sufficient calibrated data neutral.
   Continuous zoom ranges are not covered by the family schema.

   An optional `native_image` object can be placed on a single profile, a family,
   or an individual variant. It explicitly records the mapping (`frame` or
   `image_circle`), frame width and height in millimetres, their aspect ratio,
   and an optional image-circle radius. Image-circle mapping requires a radius.
   Native fits use the native diagonal or radius and do not infer a format from
   focal length. Records without this object use the legacy 35 mm mapping.

   An optional `metadata` object can retain descriptive datasheet information,
   including intended applications, mount, sensor or image-circle details,
   spectral range and transmission, coatings, magnification, working distance,
   numerical aperture, MTF information, and notes. Unknown fields are retained as
   extension data. The generator does not interpret this object or emit it into
   rendering tables, so spectral descriptions do not enable NIR or SWIR
   simulation. A single-lens record may also have a top-level `manufacturer`
   string for grouping; without one it falls back to `Other`.

## Build and use

The build runs `spektra-core/gpu/tools/gen_lens_profiles.py` and writes
`lens_profiles_generated.h` to the build directory. Do not edit or commit that
generated header. CMake and MinGW builds regenerate it when JSON files change.

The lens selector provides a searchable list grouped by manufacturer. A family
with multiple variants also has a focal-length dropdown. The aperture dropdown
lists only the exact stops available for the selected variant. Single-lens
records have one variant and do not need a focal-length dropdown. Selecting a
family, variant or aperture applies that complete lens-effect package without
changing film/paper, exposure, grain, film-gate, light-leak, or other non-lens
settings.

The generator validates schema fields, values, duplicate IDs/keys, focal lengths,
and aperture stops before emitting the header. Existing version 1 records remain
valid alongside family records.
