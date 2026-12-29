#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run_render_test.sh — build and run the headless Vulkan render test
# (vk_render_test) end to end, from a clean tree.
#
# This is the phase 2 validation harness for the ported OFX Vulkan renderer.
# It wires together every generated input the renderer needs and runs the test
# against a real Vulkan ICD:
#
#   1. regenerate the profile-curve tables and the four float32 LUTs from the
#      vendored spektrafilm data (tools/regenerate_profile_curves.sh);
#   2. compile the GLSL 450 compute shaders to SPIR-V with glslc: the sixteen
#      under spektra-core/gpu/shaders/ (the ten vendored OFX shaders plus our
#      own six effects and film-body shaders);
#   3. assemble the resource directory the renderer's findResourcePath expects
#      (shaders/*.comp.spv plus the four .f32 LUTs at the root);
#   4. compile the dynamic loader (C), the renderer, the generated profile
#      curves and the test (C++), and link;
#   5. run the test against every usable GPU the machine exposes, in turn.
#      "copy" exercises the copy/format-convert pipeline, "full" the real
#      renderCoreBootstrap pass sequence, "space" the space-preserving output
#      path (output colour space == input colour space), "effects" the Effects
#      family E1 pass (Film Gate + Vignette), "distortion" the E2 pass (Lens
#      Distortion), "bokeh" the E3 pass (Bokeh), "pitch" the Custom and gauge
#      film-pitch paths, "chromatic" the E4 pass
#      (Chromatic Aberration), "coma" the E5 pass (Coma), "swirl" the E6 pass
#      (Petzval swirl, which extends the E3 Bokeh pass), "film" the film-body
#      effects family (F1 light leaks), "filmgate" gate-relative leak edges,
#      "tiling" the tiled planner's consistency against
#      the full-frame path on a large frame, and "lenscrop" the lens-package
#      parity of host-style crop windows with legacy and native-image mapping,
#      and "overscan" the shared uniform zoom against a CPU reference.
#      Each mode is run once per
#      compute-capable device,
#      so the GPU path is validated across vendors
#      and driver implementations rather than against a single highest-scoring card.
#
# The test skips (exit 0, "SKIP") when no Vulkan loader or usable compute device
# is present, so this stays green on Vulkan-less machines; a genuine render
# failure still fails. Mirrors the phase 1 vk_smoke contract.
#
# Python: step 1 needs numpy, scipy and colour-science. Point
# SPEKTRAFILM_GPU_PYTHON at an interpreter that has them (e.g. a venv); the
# default is python3. See regenerate_profile_curves.sh for the remedy message.
#
# Usage:
#   run_render_test.sh [copy|full|athanor|athanorscanneg|space|effects|distortion|bokeh|pitch|chromatic|coma|swirl|tiling|lenscrop|overscan|film|filmgate|softgate|processneg|athanorprocessneg]   (default: full)
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
gpu="$here/.."
repo="$(cd "$gpu/../.." && pwd)"
build="$repo/build/gpu"
obj="$build/obj"
mode="${1:-full}"

mkdir -p "$obj" "$build/shaders"

# 1. profile curves + LUTs (deterministic; see regenerate_profile_curves.sh).
"$gpu/tools/regenerate_profile_curves.sh" "$build" >/dev/null

# 2. compile the compute shaders to SPIR-V: all sixteen live under
#    spektra-core/gpu/shaders/ (the ten vendored OFX shaders plus our own six
#    effects and film-body shaders), so one loop covers them.
for src in "$gpu"/shaders/*.comp; do
  name="$(basename "$src" .comp)"
  glslc -fshader-stage=compute "$src" -o "$build/shaders/$name.comp.spv"
done

# 3. the resource directory is $build itself: shaders/ subdir + LUTs at root
#    (regenerate_profile_curves.sh already wrote the four .f32 files there).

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

# 5. run against every usable GPU in turn. The GPU path must be validated on
#    each compute-capable device the machine exposes, not just the
#    highest-scoring one: different vendors ship different Vulkan implementations,
#    and driver-specific bugs are exactly what a single-GPU gate misses. The
#    devices mode reports the usable devices and their indices in the renderer's
#    enumeration order; the loop below targets each in turn via
#    SPEKTRAFILM_VULKAN_DEVICE_INDEX. A machine with no loader or no usable GPU
#    skips, mirroring the single-device contract.
echo "== enumerating Vulkan devices =="
device_probe="$("$build/vk_render_test" devices)"
printf '%s\n' "$device_probe"
device_count="$(printf '%s\n' "$device_probe" | head -n 1 | tr -d '[:space:]')"
case "$device_count" in
  ''|*[!0-9]*)
    echo "SKIP: Vulkan device enumeration unavailable"
    exit 0
    ;;
esac
if [ "$device_count" -eq 0 ]; then
  echo "SKIP: no usable Vulkan compute device on this machine"
  exit 0
fi

# Target each reported device index, not a fixed 0..N range, so a machine whose
# usable GPUs are not the first N devices is still covered.
device_indices="$(printf '%s\n' "$device_probe" | tail -n +2 | awk '{print $1}')"
for device in $device_indices; do
  echo
  echo "== vk_render_test ($mode) on device $device =="
  SPEKTRAFILM_RESOURCE_DIR="$build" SPEKTRAFILM_VULKAN_DEVICE_INDEX="$device" \
    "$build/vk_render_test" "$mode"
done
