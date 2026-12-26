# Vulkan renderer resources (committed build artefacts)

The shipping `.8bf` serves the Vulkan renderer's resources from embedded
RCDATA (see `hosts/ps8bf/src/sf_gpu_resources.cpp` and the resource-provider
seam in `docs/VULKAN_GPU_PLAN.md`). This directory holds the artefacts that
get embedded, committed to the repository so the shipping build needs no
shader compiler and no scientific Python stack.

## What is here

| File | Renderer request | Source |
|------|------------------|--------|
| `shaders/<Name>.comp.spv` (ten) | `shaders/<Name>.comp.spv` | compiled from `spektra-core/gpu/shaders/<Name>.comp` (vendored from the OFX tree) |
| `shaders/SpektraEffects.comp.spv`, `shaders/SpektraDistortion.comp.spv`, `shaders/SpektraBokeh.comp.spv`, `shaders/SpektraChromaticAberration.comp.spv`, `shaders/SpektraComa.comp.spv`, `shaders/SpektraFilmBody.comp.spv` | `shaders/<Name>.comp.spv` | compiled from `spektra-core/gpu/shaders/<Name>.comp` (our own: the Effects family E1-E6 and the film-body family F1) |
| `SpektraOutputGamutCompression.f32` | `SpektraOutputGamutCompression.f32` | `spektra-core/gpu/tools/generate_profile_curves.py` |

The spectra LUTs (`SpektraArctic2026Spectra.f32`,
`SpektraAthanor2027Spectra.f32`, `SpektraHanatos2025Spectra.f32`) are deliberately **not** here: they are
generated at build time by `generate_profile_curves.py` from the vendored data
(into the build tree, never committed), and `gen_gpu_assets.py` embeds them
directly as their own assets. The earlier scheme that served the Hanatos LUT
from the data pack's `pack/spectra_lut.f32` asset (decision D4) is retired with
the data pack.

## Why these are committed

The shipping build (MSVC on Windows, and the mingw validation build) must keep
its prerequisite list short: Visual Studio, CMake and a plain Python 3. The
SPIR-V shader modules would otherwise need `glslc` at build time, and the
output-gamut LUT would otherwise need the full profile-curve generator
(numpy, scipy, colour-science) on the build machine. Both artefacts are
deterministic and derived from the vendored shader sources and the vendored
spektrafilm data, so they are generated once here and committed; the build
embeds them verbatim.

## Regeneration

Run these on a machine with the toolchain (the Linux development machine has
it). Regenerate whenever the vendored shader sources or the vendored generator
change, then commit the result.

Shaders (glslc, the same invocation the headless render test uses; all
sixteen GLSL sources - the ten vendored OFX shaders and our own six
effects and film-body shaders - live under `spektra-core/gpu/shaders/`):

```sh
for src in spektra-core/gpu/shaders/*.comp; do
  name="$(basename "$src" .comp)"
  glslc -fshader-stage=compute "$src" -o "spektra-core/gpu/resources/shaders/$name.comp.spv"
done
```

Output-gamut LUT (the vendored generator; needs numpy/scipy/colour-science):

Set `PYTHON` to an interpreter with the required Python packages, then run:

```sh
OUTPUT_DIR=build/gpu-regen
SPEKTRAFILM_GPU_PYTHON="$PYTHON" \
  spektra-core/gpu/tools/regenerate_profile_curves.sh "$OUTPUT_DIR"
cp "$OUTPUT_DIR/SpektraOutputGamutCompression.f32" \
   spektra-core/gpu/resources/SpektraOutputGamutCompression.f32
```

The headless render test (`spektra-core/gpu/test/run_render_test.sh`)
compiles the same GLSL with the same `glslc` invocation into `build/gpu/`;
the committed modules here are byte-identical to that output (glslc is
deterministic for a given version and input).

## Provenance and licence

The ten GLSL compute shaders are vendored at `spektra-core/gpu/shaders/` and
derived from `chaert-s/spektrafilm-ofx` (pinned at `86476afc`),
GPL-3.0-or-later; the compiled SPIR-V modules are derivative works under the
same licence. The output-gamut LUT is produced by the vendored generator
(`generate_profile_curves.py`, also derived from the OFX tree). See
`THIRD-PARTY-NOTICES.md` section 4 for the full attribution.
