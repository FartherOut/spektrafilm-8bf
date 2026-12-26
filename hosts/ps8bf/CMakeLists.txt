# SPDX-License-Identifier: GPL-3.0-or-later
# CMakeLists.txt — spektrafilm-8bf (shipping build: MSVC /MT, x64).
#
# Canonical build for the Windows filter. The shipping target links the static
# CRT (/MT) and imports only the standard Win32 DLLs (kernel32/user32/gdi32 for
# the ImGui dialog's windowing + DPI); shell32 is not imported and nothing
# Adobe-related is linked. A cross-compiled *validation* build is available from
# Linux/CachyOS via hosts/ps8bf/build-mingw.sh.
#
# Configure + build (from a "x64 Native Tools Command Prompt" or after vcvars;
# build.ps1 auto-detects the newest installed VS 2022/2026 and does this for
# you):
#   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake -B build -G "Visual Studio 18 2026" -A x64   # needs CMake >= 4.2
#   cmake --build build
# Or just run build.ps1, which does the above and stages dist/spektrafilm.8bf.
#
# Requires Python 3 (generates the stock lists, lens profiles, profile-curve
# tables, embedded GPU resources and the PiPL).
cmake_minimum_required(VERSION 3.20)
# The project is spektrafilm-8bf (named after the repository, the way
# spektrafilm-ofx and spektrafilm-rs are named after theirs). The build *target*
# and the artifact keep the bare lowercase product name, so this still produces
# spektrafilm.8bf: a host loads "spektrafilm", not "spektrafilm-8bf".
project(spektrafilm-8bf C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(CORE     "${REPO}/spektra-core")
set(GEN      "${CMAKE_CURRENT_BINARY_DIR}/gen")

find_package(Python3 COMPONENTS Interpreter REQUIRED)

# The Vulkan renderer's profile-curve tables are generated at build time from
# the vendored spektrafilm data under spektra-core/gpu/data/spektrafilm (phase 4
# of docs/VULKAN_GPU_PLAN.md), the same model the OFX build itself uses: the
# generator needs numpy, scipy and colour-science, and there is no committed
# fallback. Check the imports up front and fail with the remedy, rather than a
# traceback mid-build. Point -DPython3_EXECUTABLE at a venv that has them if the
# default interpreter does not.
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c "import numpy, scipy, colour"
  RESULT_VARIABLE SF_GPU_PY_DEPS_RC
  OUTPUT_QUIET
  ERROR_VARIABLE SF_GPU_PY_DEPS_ERR)
if(NOT SF_GPU_PY_DEPS_RC EQUAL 0)
  message(FATAL_ERROR
    "spektrafilm build-time Python dependencies are missing for ${Python3_EXECUTABLE}.\n"
    "The Vulkan renderer's profile-curve tables need numpy, scipy and colour-science.\n"
    "Install them with:\n"
    "  ${Python3_EXECUTABLE} -m pip install numpy scipy colour-science\n"
    "or re-run CMake with -DPython3_EXECUTABLE pointing at a venv that has them.\n"
    "Python error:\n${SF_GPU_PY_DEPS_ERR}")
endif()

# --- generated: host film/paper stock lists ----------------------------------
# The host's parameter surface (params.c, preset.c), the GUI's stock combo boxes
# and the parameter bridge (sf_gpu_params.cpp) index the host's film and paper
# lists by integer. gen_stock_lists.py generates them from the vendored
# spektrafilm data via the shared data_stock_lists.py scan, so the dropdown
# offers exactly the stocks the GPU renderer can render (the same set the
# profile-curve tables are built from). Pure standard library, so it needs no
# numpy/scipy/colour-science.
file(GLOB SF_STOCK_PROFILE_DATA CONFIGURE_DEPENDS
     "${CORE}/gpu/data/spektrafilm/profiles/*.json")
add_custom_command(
  OUTPUT "${GEN}/stock_lists.h"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${GEN}"
  COMMAND ${Python3_EXECUTABLE} "${CORE}/gpu/tools/gen_stock_lists.py"
          "${GEN}/stock_lists.h"
  DEPENDS "${CORE}/gpu/tools/gen_stock_lists.py"
          "${CORE}/gpu/tools/data_stock_lists.py" ${SF_STOCK_PROFILE_DATA}
  COMMENT "gen_stock_lists: host film/paper stock lists")
add_custom_target(sf_stock_lists DEPENDS "${GEN}/stock_lists.h")

# --- generated: host lenswright lens/family/aperture profiles ----------------
# One JSON file is one single lens or one discrete focal-length family. Variant
# apertures objects contain the exact stops and complete lens-effect packages.
# The legacy built-in lens table stays separate until its migration is
# deliberately tested. This generator is pure stdlib, like the stock-list
# generator, and emits a header rather than a runtime loader.
file(GLOB SF_LENS_PROFILE_DATA CONFIGURE_DEPENDS
     "${CORE}/gpu/data/lens_profiles/*.json")
add_custom_command(
  OUTPUT "${GEN}/lens_profiles_generated.h"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${GEN}"
  COMMAND ${Python3_EXECUTABLE} "${CORE}/gpu/tools/gen_lens_profiles.py"
          "${GEN}/lens_profiles_generated.h"
          --data-dir "${CORE}/gpu/data/lens_profiles"
  DEPENDS "${CORE}/gpu/tools/gen_lens_profiles.py"
          "${CORE}/gpu/tools/data_lens_profiles.py" ${SF_LENS_PROFILE_DATA}
  COMMENT "gen_lens_profiles: host lenswright lens/family/aperture profiles")
add_custom_target(sf_lens_profiles DEPENDS "${GEN}/lens_profiles_generated.h")

add_custom_command(
  OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/res/pipl.bin"
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_pipl.py"
          "${CMAKE_CURRENT_SOURCE_DIR}/res/pipl.bin"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_pipl.py"
  COMMENT "gen_pipl: PiPL resource")
add_custom_target(sf_pipl DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/pipl.bin")

# --- generated: renderer stock indexing order (parameter bridge) --------------
# The Vulkan renderer indexes its generated profile tables by an integer film
# and paper; the host's parameter surface indexes the SF_FILMS / SF_PAPERS
# lists (stock_lists.h). Both are derived from the same data-directory scan
# (data_stock_lists.py), so they hold the same stocks in the same order. The
# parameter bridge (sf_gpu_params.cpp) maps a host index to a renderer index by
# stock *name*, and this header is its single source of truth for the
# renderer's order. Pure standard library, so it needs no
# numpy/scipy/colour-science (unlike the profile-curve generator).
add_custom_command(
  OUTPUT "${GEN}/sf_ofx_stock_order.h"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${GEN}"
  COMMAND ${Python3_EXECUTABLE} "${CORE}/gpu/tools/gen_ofx_stock_order.py"
          "${GEN}/sf_ofx_stock_order.h"
  DEPENDS "${CORE}/gpu/tools/gen_ofx_stock_order.py"
          "${CORE}/gpu/tools/data_stock_lists.py"
  COMMENT "gen_ofx_stock_order: renderer stock indexing order")
add_custom_target(sf_ofx_stock_order DEPENDS "${GEN}/sf_ofx_stock_order.h")

# --- generated: Vulkan renderer profile-curve tables (phase 4) ---------------
# The renderer calls filmProfileCurves()/paperProfileCurves() and the sibling
# accessors SpektraProfileCurves.h declares, implemented in a generated
# SpektraGeneratedProfileCurves.cpp. We generate it at build time from the
# vendored spektrafilm data (the tables are a build artefact, not vendored
# source). The output-gamut LUT is committed under gpu/resources, so it is not
# regenerated here. The generator also emits the three spectra LUTs as float32
# files for gen_gpu_assets.py to embed below: the Arctic2026 and Athanor2027
# reflectance LUTs from their vendored data, and the Hanatos spectra LUT from
# the vendored spectral LUT. (The Hanatos LUT was previously served from the data pack via
# decision D4; that mapping is retired as part of the CPU-path restructuring,
# item 16.) The counts header must sit on the include path for
# SpektraProfileCurves.h's __has_include to pick it up (added below).
set(SF_GPU_GEN "${GEN}/gpu")
set(OFX_DATA   "${CORE}/gpu/data/spektrafilm")
if(NOT EXISTS "${OFX_DATA}/profiles")
  message(FATAL_ERROR
    "spektrafilm GPU data not found at ${OFX_DATA}.\n"
    "The vendored profile/filter/LUT data under spektra-core/gpu/data/spektrafilm "
    "is required for the profile-curve tables.")
endif()
set(ARCTIC_DATA "${CORE}/gpu/data/arctic2026beta04/arctic2026beta04_reflectance_xy_tc.npy")
if(NOT EXISTS "${ARCTIC_DATA}")
  message(FATAL_ERROR
    "Arctic2026 beta04 data not found at ${ARCTIC_DATA}.\n"
    "The vendored LUT is required for the Arctic2026 spectral upsampler.")
endif()
set(ATHANOR_DATA "${CORE}/gpu/data/athanor2027/athanor2027_reflectance_xy_tc.npy")
if(NOT EXISTS "${ATHANOR_DATA}")
  message(FATAL_ERROR
    "Athanor 2027 data not found at ${ATHANOR_DATA}.\n"
    "The vendored LUT is required for the Athanor2027 spectral upsampler.")
endif()
file(GLOB_RECURSE SF_OFX_PROFILE_DATA CONFIGURE_DEPENDS "${OFX_DATA}/profiles/*.json")
file(GLOB_RECURSE SF_OFX_FILTER_DATA  CONFIGURE_DEPENDS "${OFX_DATA}/filters/*")
file(GLOB_RECURSE SF_OFX_STANDARD_DATA CONFIGURE_DEPENDS "${OFX_DATA}/standards/*")
file(GLOB_RECURSE SF_OFX_LUT_DATA     CONFIGURE_DEPENDS "${OFX_DATA}/luts/*")
add_custom_command(
  OUTPUT "${SF_GPU_GEN}/SpektraGeneratedProfileCurves.cpp"
         "${SF_GPU_GEN}/SpektraGeneratedProfileCounts.h"
         "${SF_GPU_GEN}/SpektraArctic2026Spectra.f32"
         "${SF_GPU_GEN}/SpektraAthanor2027Spectra.f32"
         "${SF_GPU_GEN}/SpektraHanatos2025Spectra.f32"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${SF_GPU_GEN}"
  COMMAND "${CMAKE_COMMAND}" -E env "SPEKTRAFILM_DATA_DIR=${OFX_DATA}"
          ${Python3_EXECUTABLE} "${CORE}/gpu/tools/generate_profile_curves.py"
          --output "${SF_GPU_GEN}/SpektraGeneratedProfileCurves.cpp"
          --counts-output "${SF_GPU_GEN}/SpektraGeneratedProfileCounts.h"
          --arctic-output "${SF_GPU_GEN}/SpektraArctic2026Spectra.f32"
          --athanor-output "${SF_GPU_GEN}/SpektraAthanor2027Spectra.f32"
          --hanatos-output "${SF_GPU_GEN}/SpektraHanatos2025Spectra.f32"
  DEPENDS "${CORE}/gpu/tools/generate_profile_curves.py"
          "${CORE}/gpu/tools/data_stock_lists.py"
          "${ARCTIC_DATA}"
          "${ATHANOR_DATA}"
          ${SF_OFX_PROFILE_DATA} ${SF_OFX_FILTER_DATA}
          ${SF_OFX_STANDARD_DATA} ${SF_OFX_LUT_DATA}
  COMMENT "generate_profile_curves: Vulkan renderer profile-curve tables")
add_custom_target(sf_gpu_profile_curves DEPENDS
  "${SF_GPU_GEN}/SpektraGeneratedProfileCurves.cpp"
  "${SF_GPU_GEN}/SpektraGeneratedProfileCounts.h"
  "${SF_GPU_GEN}/SpektraArctic2026Spectra.f32"
  "${SF_GPU_GEN}/SpektraAthanor2027Spectra.f32"
  "${SF_GPU_GEN}/SpektraHanatos2025Spectra.f32")

# --- generated: Vulkan renderer resource ids + RCDATA (embedded provider) ----
# The shipping .8bf serves the Vulkan renderer's SPIR-V shader modules, the
# output-gamut LUT and the three spectra LUTs from embedded RCDATA
# (hosts/ps8bf/src/sf_gpu_resources.cpp). The shaders and gamut LUT are
# committed under spektra-core/gpu/resources (generated once on the Linux dev
# machine with glslc + the profile-curve generator; see that directory's
# README), so this build needs no shader compiler. The Arctic, Athanor and
# Hanatos LUTs are generated by the profile-curve generator above from the
# vendored data.
# gen_gpu_assets.py emits the resource-id table and the .rc; the ids start at
# 4000 (the data pack's 3000-range table is retired with the CPU render path).
file(GLOB SF_GPU_SHADER_SPV "${CORE}/gpu/resources/shaders/*.comp.spv")
add_custom_command(
  OUTPUT "${GEN}/gpu_asset_ids.h" "${GEN}/gpu_assets.rc"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${GEN}"
  COMMAND ${Python3_EXECUTABLE} "${CORE}/gpu/tools/gen_gpu_assets.py"
          --shaders "${CORE}/gpu/resources/shaders"
          --gamut "${CORE}/gpu/resources/SpektraOutputGamutCompression.f32"
          --arctic "${SF_GPU_GEN}/SpektraArctic2026Spectra.f32"
          --athanor "${SF_GPU_GEN}/SpektraAthanor2027Spectra.f32"
          --hanatos "${SF_GPU_GEN}/SpektraHanatos2025Spectra.f32"
          "${GEN}"
  DEPENDS "${CORE}/gpu/tools/gen_gpu_assets.py"
          "${CORE}/gpu/resources/SpektraOutputGamutCompression.f32"
          "${SF_GPU_GEN}/SpektraArctic2026Spectra.f32"
          "${SF_GPU_GEN}/SpektraAthanor2027Spectra.f32"
          "${SF_GPU_GEN}/SpektraHanatos2025Spectra.f32"
          ${SF_GPU_SHADER_SPV}
  COMMENT "gen_gpu_assets: embedded Vulkan renderer resources")
add_custom_target(sf_gpu_assets DEPENDS "${GEN}/gpu_asset_ids.h" "${GEN}/gpu_assets.rc")

# --- sources ----------------------------------------------------------------
# The CPU render path is retired and its engine TUs (spektra_core.c,
# spektra_sim.c, sp_chain.c, sp_params.c and the darktable shims) have been
# removed from the tree: the Vulkan GPU renderer (SF_GPU below) is the source
# of truth. The one sim_port TU that stays is sp_color.c: host-side colour
# management (input transfer curves + primaries matrices), self-contained
# (only math.h), used by icc_profile.c and the GUI. It does no file I/O, so it
# needs no asset shim.

# Vulkan GPU framework (phase 1 of docs/VULKAN_GPU_PLAN.md): the dynamic loader
# and the device framework. Host-agnostic C; Vulkan is reached at runtime through
# the loader (LoadLibrary/GetProcAddress), so no Vulkan import library is linked
# and the import-table invariant (kernel32/user32/gdi32) is preserved (D5/D8).
# It reads no embedded pack, so it does not get the asset shim above; the
# VK_NO_PROTOTYPES define is the loader backstop (sf_vulkan.h also sets it).
set(SF_GPU
  "${CORE}/gpu/sf_vulkan.c"
  "${CORE}/gpu/sf_vulkan_device.c"
  # The windowed GUI framework (phase 3 of docs/VULKAN_GPU_PLAN.md): instance +
  # surface + swapchain + render pass + present loop, the counterpart of
  # sf_vulkan_device.c for the parameter dialog. Host-agnostic C; the platform
  # surface is created by a caller callback, so no platform header is pulled in.
  # Compiled but inert until the Vulkan GUI cuts over at phase 4 (D3).
  "${CORE}/gpu/sf_vulkan_gui.c"
  # The resource-provider global + setter (phase 2 seam). C++, host-agnostic;
  # split out of the renderer TU so the host's embedded provider links without
  # the renderer. It reads no Vulkan entry points, so the VK_NO_PROTOTYPES
  # define below is inert for it.
  "${CORE}/gpu/SpektraResourceProvider.cpp"
  # The ported OFX Vulkan renderer (phase 4 cutover). C++, host-agnostic; joins
  # the build now that the GPU render path is the default. It reaches Vulkan
  # only through the dynamic loader (sf_vulkan.h), so the VK_NO_PROTOTYPES
  # define below keeps the import-table invariant (D5/D8). Its profile-curve
  # tables are the generated TU below, and its SPIR-V shaders + output-gamut
  # LUT are served from embedded RCDATA by the host's sf_gpu_resources.cpp.
  "${CORE}/gpu/SpektraVulkanRenderer.cpp")
set_source_files_properties(${SF_GPU}
  PROPERTIES COMPILE_DEFINITIONS "VK_NO_PROTOTYPES")

set(SF_HOST
  src/plugin_main.c
  src/params.c
  src/preset.c
  src/icc_profile.c
  src/pix_convert.c
  src/filter_loop.c
  src/sf_gui.c
  # Host-side colour management (input transfer curves + primaries matrices),
  # the one sim_port TU that survives the CPU-path retirement. Self-contained
  # (only math.h); used by icc_profile.c and the GUI.
  "${CORE}/sim_port/sp_color.c"
  src/sf_preview.c
  src/assets_win.c
  src/sf_gui_imgui.cpp
  # GPU render seam: the C-callable bridge filter_loop.c uses to render through
  # the Vulkan renderer (expand RGB->RGBA, project params, render, collapse
  # back). Host-side C++; the GPU renderer is the source of truth.
  src/sf_gpu_render.cpp
  # GPU parameter bridge (phase 2 of docs/VULKAN_GPU_PLAN.md): projects the
  # persisted sf_params_block onto the Vulkan renderer's RenderParams. Host-side
  # C++ (it needs params.h and the generated pack/stock-order headers); nothing
  # calls it yet, so it is inert until the GPU render path is wired in.
  src/sf_gpu_params.cpp
  # Embedded Vulkan resource provider (phase 2 seam): serves the renderer's
  # SPIR-V shaders and output-gamut LUT from the embedded RCDATA via
  # sf_asset_lookup. Installed from DllMain; inert until the renderer joins at
  # the phase 4 cutover. Windows-only (sf_asset_lookup is the Win32 backend).
  src/sf_gpu_resources.cpp
  # Vulkan GUI glue (phase 3 of docs/VULKAN_GPU_PLAN.md): the ImGui Vulkan
  # backend integration (loader callback + init), the Win32 surface-creation
  # callback, and the preview texture. Compiled but inert until the Vulkan GUI
  # cuts over at phase 4 (D3); the dialog reaches them only behind
  # SPEKTRAFILM_GUI_VULKAN=1. Windows-only (Win32 surface + HWND preview).
  src/sf_vulkan_imgui.cpp
  src/sf_vulkan_win32.cpp
  src/sf_vulkan_tex.cpp)

# Dear ImGui (vendored, pinned, MIT) — core + the official Win32/Vulkan
# backends. The Vulkan GUI cut over at phase 4 (docs/VULKAN_GPU_PLAN.md, D3):
# the DX11 backend is gone. The Vulkan backend is compiled with
# IMGUI_IMPL_VULKAN_NO_PROTOTYPES so it resolves its entry points through our
# dynamic loader (see sf_vulkan_imgui.cpp), never through linked prototypes.
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
set(SF_IMGUI
  "${IMGUI_DIR}/imgui.cpp"
  "${IMGUI_DIR}/imgui_draw.cpp"
  "${IMGUI_DIR}/imgui_tables.cpp"
  "${IMGUI_DIR}/imgui_widgets.cpp"
  "${IMGUI_DIR}/backends/imgui_impl_win32.cpp"
  "${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp")
set(SF_RES
  res/resource.rc
  "${GEN}/gpu_assets.rc")

# A MODULE library with no prefix and a .8bf suffix => spektrafilm.8bf. The
# generated profile-curve tables (sf_gpu_profile_curves) join as a source; they
# are a build artefact, not vendored code, so they are not in any of the lists
# above. The counts header they need sits in ${SF_GPU_GEN}, on the include path
# below so SpektraProfileCurves.h's __has_include picks it up.
add_library(spektrafilm MODULE ${SF_HOST} ${SF_IMGUI} ${SF_GPU} ${SF_RES}
  "${SF_GPU_GEN}/SpektraGeneratedProfileCurves.cpp"
  "${GEN}/lens_profiles_generated.h" res/plugin.def)

target_include_directories(spektrafilm PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/pi"
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_SOURCE_DIR}/res"
  "${IMGUI_DIR}"
  "${IMGUI_DIR}/backends"
  "${GEN}"
  "${SF_GPU_GEN}"
  "${CORE}/sim_port"
  "${CORE}/shims/portability"
  "${CORE}/third_party/vulkan-headers/include"
  "${CORE}/gpu")

add_dependencies(spektrafilm sf_stock_lists sf_lens_profiles sf_pipl sf_ofx_stock_order
  sf_gpu_assets sf_gpu_profile_curves)

set_target_properties(spektrafilm PROPERTIES
  PREFIX "" SUFFIX ".8bf" OUTPUT_NAME "spektrafilm")

# MSVC's <math.h> hides M_PI / M_SQRT2 / M_SQRT1_2 / M_LOG2E unless this is
# defined *before* the header is first included. A command-line /D satisfies
# that; harmless on mingw/clang.
target_compile_definitions(spektrafilm PRIVATE _USE_MATH_DEFINES)

# ---------------------------------------------------------------------------
# Dear ImGui (vendored under third_party/imgui) is the only parameter-dialog
# backend; the original Win32 dialog was retired in phase B6 and the DX11
# backend at the phase 4 cutover. sf_gui.c runs it and reports if a Vulkan
# device cannot be created.
# ---------------------------------------------------------------------------
target_compile_definitions(spektrafilm PRIVATE
  IMGUI_DISABLE_OBSOLETE_FUNCTIONS
  IMGUI_DISABLE_DEMO_WINDOWS
  IMGUI_DEFINE_MATH_OPERATORS
  # Avoid static imm32.dll / shell32.dll imports pulled in by ImGui's default
  # Win32 shell + IME helpers (import-list invariant, D8).
  IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
  IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
  # The ImGui Vulkan backend resolves its entry points through our dynamic
  # loader (sf_vulkan_imgui.cpp supplies the loader callback), so it must be
  # compiled without linked Vulkan prototypes. Inert for TUs that do not
  # include the Vulkan headers.
  IMGUI_IMPL_VULKAN_NO_PROTOTYPES
  NOMINMAX)

# The parameter-dialog backend is Dear ImGui + Vulkan (no runtime switch; the
# Win32 dialog was retired in phase B6 and the DX11 backend at phase 4). If no
# Vulkan device can be created, sf_gui.c reports the failure and cancels.

# No warning suppressions on any route, and /W3 is MSVC's default level: whatever
# the compiler reports is printed and counted in the build report. The baseline is
# now zero: the five -Wunknown-pragmas / C4068 notices the vendored grain.h used
# to earn (one per TU that included it: spektra_core.c, spektra_sim.c, sp_chain.c,
# sf_parallel.c and the ImGui dialog) went away with the CPU render path, which
# was the only thing that pulled in grain.h. Nothing is expected in the report; a
# new code means new diagnostics, and build.ps1 breaks them out per code.
set(SF_GCC_WARN -Wall)

if(MSVC)
  # Static CRT; only kernel32/user32/gdi32 imported.
  set_property(TARGET spektrafilm PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
  target_compile_options(spektrafilm PRIVATE
    /W3 /O2
    /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE
    $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
  target_link_libraries(spektrafilm PRIVATE user32 gdi32)
elseif(MINGW)
  target_compile_options(spektrafilm PRIVATE -O2 ${SF_GCC_WARN}
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  # Keep the C++ runtime out of the validation build's import table.
  target_link_options(spektrafilm PRIVATE -static)
  target_link_libraries(spektrafilm PRIVATE user32 gdi32)
else()
  target_compile_options(spektrafilm PRIVATE -O2 ${SF_GCC_WARN}
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  target_link_libraries(spektrafilm PRIVATE user32 gdi32)
endif()
