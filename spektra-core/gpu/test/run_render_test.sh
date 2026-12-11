#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run_render_test.sh — build and run the headless Vulkan render test
# (vk_render_test) end to end, from a clean tree.
#
# This is the phase 2 validation harness for the ported OFX Vulkan renderer.
# It wires together every generated input the renderer needs and runs the test
# against a real Vulkan ICD:
#
#   1. regenerate the profile-curve tables and the two float32 LUTs from the
#      pinned OFX submodule's data (tools/regenerate_profile_curves.sh);
#   2. compile the GLSL 450 compute shaders to SPIR-V with glslc: the ten from
#      the submodule plus our own effects shader;
#   3. assemble the resource directory the renderer's findResourcePath expects
#      (shaders/*.comp.spv plus the two .f32 LUTs at the root);
#   4. compile the dynamic loader (C), the renderer, the generated profile
#      curves and the test (C++), and link;
#   5. run the test. "copy" exercises the copy/format-convert pipeline, "full"
#      the real renderCoreBootstrap pass sequence, "space" the space-preserving
#      output path (output colour space == input colour space), "effects" the
#      Effects family E1 pass (Film Gate + Vignette), "distortion" the E2 pass
#      (Lens Distortion), "bokeh" the E3 pass (Bokeh).
#
# The test skips (exit 0, "SKIP") when no Vulkan loader or physical device is
# present, so this stays green on Vulkan-less machines; a genuine render failure
# still fails. Mirrors the phase 1 vk_smoke contract.
#
# Python: step 1 needs numpy, scipy and colour-science. Point
# SPEKTRAFILM_GPU_PYTHON at an interpreter that has them (e.g. a venv); the
# default is python3. See regenerate_profile_curves.sh for the remedy message.
#
# Usage:
#   run_render_test.sh [copy|full|space|effects|distortion|bokeh]   (default: full)
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
gpu="$here/.."
repo="$(cd "$gpu/../.." && pwd)"
ofx="$repo/upstream/spektrafilm-ofx"
build="$repo/build/gpu"
obj="$build/obj"
mode="${1:-full}"

if [ ! -d "$ofx/shaders/vulkan" ] || [ ! -d "$ofx/Resources/data/profiles" ]; then
  echo "run_render_test: OFX submodule not found at $ofx" >&2
  echo "Run: git submodule update --init upstream/spektrafilm-ofx" >&2
  exit 1
fi

mkdir -p "$obj" "$build/shaders"

# 1. profile curves + LUTs (deterministic; see regenerate_profile_curves.sh).
"$gpu/tools/regenerate_profile_curves.sh" "$build" >/dev/null

# 2. compile the compute shaders to SPIR-V: the ten vendored OFX shaders plus
#    our own effects shader (spektra-core/gpu/shaders/).
for src in "$ofx"/shaders/vulkan/*.comp; do
  name="$(basename "$src" .comp)"
  glslc -fshader-stage=compute "$src" -o "$build/shaders/$name.comp.spv"
done
for src in "$gpu"/shaders/*.comp; do
  name="$(basename "$src" .comp)"
  glslc -fshader-stage=compute "$src" -o "$build/shaders/$name.comp.spv"
done

# 3. the resource directory is $build itself: shaders/ subdir + LUTs at root
#    (regenerate_profile_curves.sh already wrote the two .f32 files there).

# 4. compile + link. VK_NO_PROTOTYPES makes vulkan_core.h omit the vk*
#    prototypes so sf_vulkan.h's extern PFN globals are the only declarations;
#    the renderer calls vk* exactly as it would against a linked loader.
VKINC="-I$repo/spektra-core/third_party/vulkan-headers/include"
GPUINC="-I$gpu -I$build"   # $build holds the generated SpektraGeneratedProfileCounts.h
CXX="${CXX:-g++}"
CC="${CC:-gcc}"

"$CC" -std=gnu11 -Wall -Wextra -DVK_NO_PROTOTYPES $VKINC -I"$gpu" \
  -c "$gpu/sf_vulkan.c" -o "$obj/sf_vulkan.o"
"$CXX" -std=c++17 -Wall -Wextra -DVK_NO_PROTOTYPES $VKINC $GPUINC \
  -c "$gpu/SpektraVulkanRenderer.cpp" -o "$obj/renderer.o"
"$CXX" -std=c++17 -Wall -Wextra $GPUINC \
  -c "$gpu/SpektraResourceProvider.cpp" -o "$obj/resourceprovider.o"
"$CXX" -std=c++17 -Wall -Wextra $GPUINC \
  -c "$build/SpektraGeneratedProfileCurves.cpp" -o "$obj/profilecurves.o"
"$CXX" -std=c++17 -Wall -Wextra -DVK_NO_PROTOTYPES $VKINC $GPUINC \
  -c "$here/vk_render_test.cpp" -o "$obj/test.o"
"$CXX" -std=c++17 "$obj/sf_vulkan.o" "$obj/renderer.o" "$obj/resourceprovider.o" \
  "$obj/profilecurves.o" "$obj/test.o" -o "$build/vk_render_test" -ldl

# 5. run. SPEKTRAFILM_RESOURCE_DIR points the renderer at $build.
echo "== vk_render_test ($mode) =="
SPEKTRAFILM_RESOURCE_DIR="$build" "$build/vk_render_test" "$mode"
