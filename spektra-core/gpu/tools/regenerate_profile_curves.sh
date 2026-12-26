#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# regenerate_profile_curves.sh — regenerate the GPU path's profile-curve tables
# and LUTs from the vendored spektrafilm data.
#
# The Vulkan renderer (spektra-core/gpu/SpektraVulkanRenderer.cpp) does not read
# profile data from disk at render time: it calls ~17 functions declared in
# SpektraProfileCurves.h that the OFX build implements in a generated
# SpektraGeneratedProfileCurves.cpp, plus four float32 LUTs it loads as resources.
# This script runs the vendored generator (tools/generate_profile_curves.py,
# derived from chaert-s/spektrafilm-ofx) against the vendored spektrafilm data
# and writes the six artefacts to an output directory.
#
# Data source: the vendored spektrafilm data
# (spektra-core/gpu/data/spektrafilm), NOT our derived pack. The generator reads
# each profile's precomputed density_curves, and our pack's density curves differ
# from the vendored data's by 13-45% (a different
# derivation of the same stock set); decision D1 makes OFX output the GPU parity
# target, so the GPU path consumes the same profile data the OFX build does. The
# generator also needs the filter CSVs, profiles/archive bandpass and
# spectra-LUT .npy, none of which our pack carries. See docs/VULKAN_GPU_PLAN.md
# "Profile curves" (data-source correction, 2026-12-07).
#
# Python: the generator needs numpy, scipy and colour-science. Point
# SPEKTRAFILM_GPU_PYTHON at an interpreter that has them (e.g. a venv); the
# default is python3. The script checks the imports up front and fails with the
# same remedy the OFX CMake build prints, rather than a traceback mid-run.
#
# Usage:
#   regenerate_profile_curves.sh [OUTPUT_DIR]
#
# OUTPUT_DIR defaults to <repo>/build/gpu. The six artefacts:
#   SpektraGeneratedProfileCurves.cpp   compiled into the GPU path
#   SpektraGeneratedProfileCounts.h     conditionally included by the header
#   SpektraHanatos2025Spectra.f32       Hanatos spectra LUT resource (192x192x81 f32)
#   SpektraArctic2026Spectra.f32        Arctic reflectance LUT resource (192x192x81 f32)
#   SpektraAthanor2027Spectra.f32       Athanor reflectance LUT resource (192x192x81 f32)
#   SpektraOutputGamutCompression.f32   output-gamut LUT resource (26x18 f32)
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
ofx_data="$repo/spektra-core/gpu/data/spektrafilm"
out="${1:-$repo/build/gpu}"

if [ ! -d "$ofx_data/profiles" ]; then
  echo "regenerate_profile_curves: spektrafilm GPU data not found at:" >&2
  echo "  $ofx_data" >&2
  echo "The vendored profile/filter/LUT data under spektra-core/gpu/data/spektrafilm" >&2
  echo "is required for the profile-curve tables." >&2
  exit 1
fi

py="${SPEKTRAFILM_GPU_PYTHON:-python3}"

# Fail early with a clear remedy if the heavy dependencies are missing, the same
# contract as the OFX CMake build's Python3 dependency check.
if ! "$py" -c "import numpy, scipy, colour" >/dev/null 2>&1; then
  echo "regenerate_profile_curves: Python dependencies missing for $py." >&2
  echo "The generator needs numpy, scipy and colour-science. Either:" >&2
  echo "  $py -m pip install numpy scipy colour-science" >&2
  echo "or point SPEKTRAFILM_GPU_PYTHON at a venv that has them, e.g.:" >&2
  echo "  SPEKTRAFILM_GPU_PYTHON=/path/to/venv/bin/python $0" >&2
  exit 1
fi

mkdir -p "$out"

# The generator resolves its data root from SPEKTRAFILM_DATA_DIR (its own
# source of truth); we point it at the vendored spektrafilm data so the data
# location is an isolated build-side adaptation.
export SPEKTRAFILM_DATA_DIR="$ofx_data"

"$py" "$here/generate_profile_curves.py" \
  --output "$out/SpektraGeneratedProfileCurves.cpp" \
  --counts-output "$out/SpektraGeneratedProfileCounts.h" \
  --hanatos-output "$out/SpektraHanatos2025Spectra.f32" \
  --arctic-output "$out/SpektraArctic2026Spectra.f32" \
  --athanor-output "$out/SpektraAthanor2027Spectra.f32" \
  --output-gamut-compression-output "$out/SpektraOutputGamutCompression.f32"

echo "regenerate_profile_curves: wrote artefacts to $out"
