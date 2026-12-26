#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# build-mingw.sh — cross-compile the spektrafilm .8bf from Linux/CachyOS with
# mingw-w64, as a *validation* build (the shipping build is MSVC + static CRT;
# see build.ps1 / CMakeLists.txt). The resulting DLL imports the mingw runtime
# instead of being CRT-static, but exercises the same sources, the same x64
# FilterRecord ABI and the same embedded PiPL/RCDATA resources.
#
# Requirements (Arch/CachyOS):
#   pacman -S mingw-w64-gcc
#   a Python 3 with numpy, scipy and colour-science for the build-time
#   profile-curve generation (see the generation step below; point
#   SPEKTRAFILM_GPU_PYTHON at a venv that has them if the default python3 does
#   not).
# Usage:
#   ./build-mingw.sh            -> build/spektrafilm.8bf
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
# Keep absolute checkout paths out of __FILE__ strings embedded by assertions.
PREFIX_MAP="-ffile-prefix-map=$repo=."
core="$repo/spektra-core"
gen="$here/build/gen"
out="$here/build"
mkdir -p "$out" "$gen"

CC=x86_64-w64-mingw32-gcc
RC=x86_64-w64-mingw32-windres

# --- generate host stock lists + PiPL ---------------------------------------
# The host's film/paper stock lists are generated from the vendored spektrafilm
# data (the same profiles the GPU profile-curve tables are built from), so the
# dropdown offers exactly the stocks the GPU renderer can render. Pure stdlib.
python3 "$core/gpu/tools/gen_stock_lists.py" "$gen/stock_lists.h"
# Lenswright's single-lens and discrete-family records become the host's compiled
# lens/family/aperture tables. Pure stdlib; the legacy built-in lens table is
# unchanged.
python3 "$core/gpu/tools/gen_lens_profiles.py" "$gen/lens_profiles_generated.h" \
  --data-dir "$core/gpu/data/lens_profiles"
python3 "$here/tools/gen_pipl.py" "$here/res/pipl.bin"
# The renderer's film/paper indexing order, from the same data-directory scan
# (data_stock_lists.py) as the host lists: the single source of truth for the
# parameter bridge's name-based stock mapping. Pure stdlib.
python3 "$core/gpu/tools/gen_ofx_stock_order.py" "$gen/sf_ofx_stock_order.h"
# The Vulkan renderer's profile-curve tables are generated at build time from
# the vendored spektrafilm data (phase 4 cutover), the same model the OFX
# build itself uses: there is no committed fallback. The generator needs numpy,
# scipy and colour-science; point SPEKTRAFILM_GPU_PYTHON at an interpreter that
# has them (e.g. a venv), the default is python3. The output-gamut LUT is
# committed under gpu/resources, so it is not regenerated. The generator also
# emits the three spectra LUTs as float32 files for gen_gpu_assets.py to embed
# below: the Arctic2026 and Athanor2027 reflectance LUTs from their vendored
# data, and the Hanatos spectra LUT from the vendored spectral LUT. (The Hanatos LUT was
# previously served from the data pack via decision D4; that mapping is retired
# as part of the CPU-path restructuring, item 16.) The counts header must sit on
# the include path for SpektraProfileCurves.h's __has_include to pick it up
# (added to INC).
gpu_gen="$gen/gpu"
ofx_data="$core/gpu/data/spektrafilm"
if [ ! -d "$ofx_data/profiles" ]; then
  echo "build-mingw: spektrafilm GPU data not found at:" >&2
  echo "  $ofx_data" >&2
  echo "The vendored profile/filter/LUT data under spektra-core/gpu/data/spektrafilm" >&2
  echo "is required for the profile-curve tables." >&2
  exit 1
fi
py="${SPEKTRAFILM_GPU_PYTHON:-python3}"
if ! "$py" -c "import numpy, scipy, colour" >/dev/null 2>&1; then
  echo "build-mingw: Python dependencies missing for $py." >&2
  echo "The profile-curve generator needs numpy, scipy and colour-science. Either:" >&2
  echo "  $py -m pip install numpy scipy colour-science" >&2
  echo "or point SPEKTRAFILM_GPU_PYTHON at a venv that has them, e.g.:" >&2
  echo "  SPEKTRAFILM_GPU_PYTHON=/path/to/venv/bin/python $0" >&2
  exit 1
fi
mkdir -p "$gpu_gen"
SPEKTRAFILM_DATA_DIR="$ofx_data" "$py" "$core/gpu/tools/generate_profile_curves.py" \
  --output "$gpu_gen/SpektraGeneratedProfileCurves.cpp" \
  --counts-output "$gpu_gen/SpektraGeneratedProfileCounts.h" \
  --arctic-output "$gpu_gen/SpektraArctic2026Spectra.f32" \
  --athanor-output "$gpu_gen/SpektraAthanor2027Spectra.f32" \
  --hanatos-output "$gpu_gen/SpektraHanatos2025Spectra.f32"
# The Vulkan renderer's embedded resources (the SPIR-V shader modules under
# resources/shaders, the output-gamut LUT and the three spectra LUTs). The
# shaders and gamut LUT are committed under spektra-core/gpu/resources
# (generated once on the Linux dev machine; see that directory's README); the
# Arctic, Athanor and Hanatos LUTs are generated above, so this step needs no shader
# compiler. gen_gpu_assets.py emits the resource-id table + the .rc; ids start
# at 4000 (the data pack's 3000-range table is retired with the CPU render path).
"$py" "$core/gpu/tools/gen_gpu_assets.py" \
  --shaders "$core/gpu/resources/shaders" \
  --gamut "$core/gpu/resources/SpektraOutputGamutCompression.f32" \
  --arctic "$gpu_gen/SpektraArctic2026Spectra.f32" \
  --athanor "$gpu_gen/SpektraAthanor2027Spectra.f32" \
  --hanatos "$gpu_gen/SpektraHanatos2025Spectra.f32" \
  "$gen"

INC="-I$here/pi -I$here/src -I$here/res -I$gen -I$gpu_gen
     -I$here/third_party/imgui -I$here/third_party/imgui/backends
     -I$core/sim_port -I$core/shims/portability
     -I$core/third_party/vulkan-headers/include -I$core/gpu"

# --- sources ----------------------------------------------------------------
# The CPU render path is retired and its engine TUs (spektra_core.c,
# spektra_sim.c, sp_chain.c, sp_params.c and the darktable shims) have been
# removed from the tree: the Vulkan GPU renderer is the source of truth. The
# one sim_port TU that stays is sp_color.c: host-side colour management (input
# transfer curves + primaries matrices), self-contained (only math.h).
SRC="
 $core/sim_port/sp_color.c
 $here/src/plugin_main.c
 $here/src/params.c
 $here/src/preset.c
 $here/src/icc_profile.c
 $here/src/pix_convert.c
 $here/src/filter_loop.c
 $here/src/sf_gui.c
 $here/src/sf_preview.c
 $here/src/assets_win.c
 $core/gpu/sf_vulkan.c
 $core/gpu/sf_vulkan_device.c
 $core/gpu/sf_vulkan_gui.c
"

# Dear ImGui (vendored) + the C++ adapter TUs. Compiled with g++.
IMGUI="$here/third_party/imgui"
CXX_SRC="
 $IMGUI/imgui.cpp
 $IMGUI/imgui_draw.cpp
 $IMGUI/imgui_tables.cpp
 $IMGUI/imgui_widgets.cpp
 $IMGUI/backends/imgui_impl_win32.cpp
 $IMGUI/backends/imgui_impl_vulkan.cpp
 $here/src/sf_gui_imgui.cpp
 $here/src/sf_gpu_params.cpp
 $here/src/sf_gpu_render.cpp
 $core/gpu/SpektraResourceProvider.cpp
 $core/gpu/SpektraVulkanRenderer.cpp
 $gpu_gen/SpektraGeneratedProfileCurves.cpp
 $here/src/sf_gpu_resources.cpp
 $here/src/sf_vulkan_imgui.cpp
 $here/src/sf_vulkan_win32.cpp
 $here/src/sf_vulkan_tex.cpp
"

# ImGui config: drop obsolete API + demo, disable the Win32 shell/IME helpers
# (which would otherwise statically import shell32/imm32), keep math operators,
# and compile the Vulkan backend without linked prototypes (it resolves its
# entry points through our dynamic loader; see sf_vulkan_imgui.cpp).
IMGUI_DEFS="-DIMGUI_DISABLE_OBSOLETE_FUNCTIONS -DIMGUI_DISABLE_DEMO_WINDOWS \
            -DIMGUI_DEFINE_MATH_OPERATORS -DIMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS \
            -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES \
            -DNOMINMAX"

# --- resources --------------------------------------------------------------
$RC "$here/res/resource.rc" -O coff -o "$out/resource.o" -I"$here/res"
$RC "$gen/gpu_assets.rc"    -O coff -o "$out/gpu_assets.o"

# --- compile + link ---------------------------------------------------------
# -municode not needed (ANSI Win32). kernel32 comes from the CRT; user32 (window
# APIs) and gdi32 (ImGui's Win32 backend queries the display DPI through a GDI
# DC) are linked. shell32 is deliberately not used by the slice. comdlg32 was
# only the retired native dialog's colour picker, so it is no longer imported.
# The Vulkan loader (vulkan-1.dll) is LoadLibrary()'d at runtime by sf_vulkan.c,
# so no Vulkan import lib is linked and the import-table invariant
# (kernel32/user32/gdi32) is preserved (decisions D5/D8).
# -static keeps the C++ runtime (libstdc++/libgcc/libwinpthread) out of the
# import table, matching the intent of the shipping /MT build.
CXX=x86_64-w64-mingw32-g++
# No suppressions: whatever -Wall reports is printed. The baseline is now zero:
# the -Wunknown-pragmas notices the vendored grain.h used to earn (one per TU
# that included it) went away with the CPU render path, which was the only thing
# that pulled in grain.h.
WARNFLAGS="-Wall"
CXXFLAGS="-m64 -O2 -std=gnu++17 $WARNFLAGS -fno-exceptions -fno-rtti $IMGUI_DEFS"

# A compile's diagnostics go to a log so they can be shown for failures *and*
# for warnings: printing them only when the compile fails lets a build quietly
# accumulate warnings. Nothing is filtered; the total and the per-option
# breakdown land in the report so a new class of diagnostic cannot hide.
warn_total=0
warn_codes="$out/warn-codes.txt"
: > "$warn_codes"
show_diagnostics() { # <source path> <diagnostics log>
  if [ -s "$2" ]; then
    echo "diagnostics from ${1#"$repo"/}:"
    cat "$2"
    warn_total=$((warn_total + $(grep -c "warning:" "$2" || true)))
    grep -o '\[-W[a-z0-9-]*\]' "$2" | sed 's/\[-\(.*\)\]/-\1/' >> "$warn_codes" || true
  fi
}

cc_obj=""
n_c=0
for f in $SRC; do
  o="$out/$(basename "${f%.c}").o"
  extra=""
  case "$f" in
    # GPU framework: the Vulkan loader backstop (sf_vulkan.h also defines it).
    "$core"/gpu/*) extra="-DVK_NO_PROTOTYPES" ;;
  esac
  if ! $CC -m64 -O2 -std=gnu11 $WARNFLAGS $extra $INC $PREFIX_MAP -c "$f" -o "$o" 2>"$out/compile.log"; then
    echo "FAILED: $f"; cat "$out/compile.log"; exit 1
  fi
  show_diagnostics "$f" "$out/compile.log"
  cc_obj="$cc_obj $o"
  n_c=$((n_c + 1))
done

cxx_obj=""
n_cxx=0
for f in $CXX_SRC; do
  o="$out/$(basename "${f%.cpp}").o"
  extra=""
  case "$f" in
    # GPU framework TUs (the renderer, the resource provider): the Vulkan loader
    # backstop. sf_vulkan.h also defines it, so this is belt-and-braces.
    "$core"/gpu/*) extra="-DVK_NO_PROTOTYPES" ;;
  esac
  if ! $CXX $CXXFLAGS $extra $INC $PREFIX_MAP -c "$f" -o "$o" 2>"$out/compile.log"; then
    echo "FAILED: $f"; cat "$out/compile.log"; exit 1
  fi
  show_diagnostics "$f" "$out/compile.log"
  cxx_obj="$cxx_obj $o"
  n_cxx=$((n_cxx + 1))
done

rm -f "$out/compile.log"
$CXX -m64 -shared -static -o "$out/spektrafilm.8bf" \
    $cc_obj $cxx_obj "$out/resource.o" "$out/gpu_assets.o" \
    "$here/res/plugin.def" \
    -luser32 -lgdi32

# --- report ------------------------------------------------------------------
# What went in and what came out, every build: the diagnostics count, and the
# artifact's identity. sha256 names *this file*, not this run: the linker stamps
# a TimeDateStamp into the PE header, so two builds of identical sources hash
# differently. Compare the counts and sizes between runs, and the hash between
# two copies of one artifact.
warn_by=""
if [ -s "$warn_codes" ]; then
  warn_by=$(sort "$warn_codes" | uniq -c |
           awk '{a[NR]=$2" x"$1} END {for (i=1;i<=NR;i++) printf "%s%s", (i>1?", ":""), a[i]}')
fi
echo
echo "== build report =="
printf "  %-12s %s\n" "compiler"   "$($CC --version | head -1)"
printf "  %-12s %s\n" "C++"        "$($CXX --version | head -1)"
printf "  %-12s %s\n" "sources"    "$n_c C, $n_cxx C++ (+ PiPL + GPU RCDATA)"
printf "  %-12s %s\n" "warnings"   "$warn_total${warn_by:+  ($warn_by)}"
printf "  %-12s %s (%s bytes)\n" "artifact" "$out/spektrafilm.8bf" \
       "$(stat -c%s "$out/spektrafilm.8bf")"
printf "  %-12s %s\n" "sha256 file" "$(sha256sum "$out/spektrafilm.8bf" | cut -d' ' -f1)"
printf "  %-12s %s\n" "imports"    "$(x86_64-w64-mingw32-objdump -p "$out/spektrafilm.8bf" \
                                    | awk '/DLL Name:/{printf "%s ", $3}')"
# The api-ms-win-crt-* entries above are expected here and only here: this route
# links the mingw runtime. The shipping MSVC build is /MT and imports nothing
# else, which build.ps1 enforces.
printf "  %-12s %s\n" "entry point" "$(x86_64-w64-mingw32-nm -g --defined-only "$out/spektrafilm.8bf" \
                                    | awk '$3=="PluginMain"{print $2" "$3; exit}')"
