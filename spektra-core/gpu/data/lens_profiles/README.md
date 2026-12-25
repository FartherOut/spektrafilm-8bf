# Lens profiles

This directory contains the JSON source records for the plug-in's lens library.
Use one JSON file per lens. Records use lenswright schema `lenswright-profile`,
version 1.

## Add a profile

1. Create a complete profile with a unique `id`, a display `name`, source
   metadata, measured charts, and a non-empty `apertures` object. Every aperture
   needs a complete `parameters` package.
2. Copy the JSON into this directory without changing its filename or contents:

   ```sh
   cp profile.json spektra-core/gpu/data/lens_profiles/
   ```

3. Store only the source PDF basename in `sources[].filename`; never store local
   input paths.
4. Use only exact measured aperture stops. Do not interpolate or extrapolate,
   and leave effects without sufficient calibrated data neutral.

## Build and use

The build runs `spektra-core/gpu/tools/gen_lens_profiles.py` and writes
`lens_profiles_generated.h` to the build directory. Do not edit or commit that
generated header. CMake and MinGW builds regenerate it when JSON files change.

The lens selector offers only the apertures present in each JSON. Selecting an
aperture applies that profile's lens-effect package without changing film/paper,
exposure, grain, film-gate, light-leak, or other non-lens settings.

The generator validates schema fields, values, duplicate IDs/keys, and aperture
stops before emitting the header.
