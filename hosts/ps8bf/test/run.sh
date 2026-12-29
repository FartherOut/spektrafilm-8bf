#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run.sh - build and run the ps8bf Linux smoke tests.
#
# The CPU render path is retired, so the byte-parity harness and the refrender
# comparison are gone. The remaining tests are host-side lens profile and ImGui
# interaction checks plus Vulkan smoke tests that exercise the GPU framework end
# to end against a real ICD. Each Vulkan test skips (exit 0) when no Vulkan
# runtime or device is present, so the gate stays green on Vulkan-less machines;
# a genuine failure still fails the gate.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"

echo
echo "== JSON lens-profile generation and application =="
# This is a host-side, no-Vulkan test: it checks the generated table, exact
# aperture selection and that no non-lens parameter bytes are changed.
make -C "$here" build/lens_profile_smoke
"$here/build/lens_profile_smoke"

echo
echo "== GPU parameter projection regression test =="
# Host-side, no-Vulkan test: Custom pixel_um remains host-only in the legacy
# bridge, while every gauge format keeps the renderer's derived pitch.
make -C "$here" build/gpu_params_smoke
"$here/build/gpu_params_smoke"

echo
echo "== ImGui disabled-control regression test =="
# Host-side interaction test: no Vulkan device or window system is required.
make -C "$here" build/gui_controls_smoke
"$here/build/gui_controls_smoke"

echo
echo "== Vulkan compute smoke test (Phase 1 GPU framework) =="
# Headless end-to-end check of the dynamic loader, device selection, compute
# pipeline and dispatch against a real ICD. The test skips (exit 0) when no
# Vulkan runtime or compute device is present, so the gate stays green on
# Vulkan-less machines; a genuine failure still fails the gate.
make -C "$here" build/vk_smoke
if ! "$here/build/vk_smoke"; then
  echo "  FAIL: Vulkan smoke test"
  exit 1
fi

# The windowed smokes are Wayland clients now (the X11 path went through
# XWayland and was fragile in real sessions). The Makefile builds them only
# when wayland-scanner, wayland-client and a protocol XML are present; this
# mirrors that check so the gate skips them on tooling-less machines, as it
# skips the Vulkan-less compute smoke. When the tooling IS present a build or
# run failure fails the gate.

wl_tooling() {
  command -v wayland-scanner >/dev/null 2>&1 || return 1
  pkg-config --cflags wayland-client >/dev/null 2>&1 || return 1
  for f in /usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml \
           /usr/share/qt6/wayland/protocols/xdg-shell/xdg-shell.xml; do
    [ -f "$f" ] && return 0
  done
  return 1
}

run_windowed() {
  local target="$1" label="$2"
  if ! wl_tooling; then
    echo "  SKIP: $label not built (no wayland-scanner / wayland-client / xdg-shell.xml)"
    return 0
  fi
  make -C "$here" "build/$target"
  if ! "$here/build/$target"; then
    echo "  FAIL: $label"
    exit 1
  fi
}

echo
echo "== Vulkan GUI smoke test (Phase 3 GUI framework) =="
# Windowed end-to-end check of the GUI framework: instance + Wayland surface +
# swapchain + render pass + two presented frames, plus the swapchain-recreation
# path (grow, present, shrink, present). The test skips (exit 0) when no Wayland
# session or Vulkan device is present, so the gate stays green on headless
# machines; a genuine failure still fails the gate.
run_windowed vk_gui_smoke "Vulkan GUI smoke test"

echo
echo "== ImGui + Vulkan smoke test (Phase 3 ImGui backend) =="
# Windowed end-to-end check of the Dear ImGui Vulkan backend through the
# sf_vulkan_imgui integration module: ImGui context + backend init via the
# dynamic loader, then three frames of NewFrame -> build UI -> Render ->
# begin_frame -> RenderDrawData -> end_frame. The first frame uploads the font
# atlas through the backend's texture path. The test skips (exit 0) when no
# Wayland session or Vulkan device is present, so the gate stays green on
# headless machines; a genuine failure still fails the gate.
run_windowed vk_imgui_smoke "ImGui + Vulkan smoke test"

echo
echo "== Vulkan preview-texture smoke test (Phase 3 preview upload) =="
# End-to-end check of the preview-texture upload path the dialog's Vulkan
# preview uses (hosts/ps8bf/src/sf_vulkan_tex.cpp): create, upload an RGBA
# image, register the descriptor set, draw it with ImGui::Image, then resize
# (reallocate the image and re-register the descriptor set). This is the path
# that failed in the 2026-12-08 in-host validation; it had never been
# runtime-tested. The test skips (exit 0) when no Wayland session or Vulkan
# device is present, so the gate stays green on headless machines; a genuine
# failure still fails the gate.
run_windowed vk_tex_smoke "Vulkan preview-texture smoke test"

echo
echo "all host-side and Vulkan smoke tests passed"
