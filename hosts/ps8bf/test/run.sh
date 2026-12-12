#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run.sh — build and run the ps8bf Linux Vulkan smoke tests.
#
# The CPU render path is retired, so the byte-parity harness and the refrender
# comparison are gone; what remains is the Vulkan smoke tests that exercise the
# GPU framework end to end against a real ICD. Each test skips (exit 0) when no
# Vulkan runtime or device is present, so the gate stays green on Vulkan-less
# machines; a genuine failure still fails the gate.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"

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

echo
echo "== Vulkan GUI smoke test (Phase 3 GUI framework) =="
# Windowed end-to-end check of the GUI framework: instance + X11 surface +
# swapchain + render pass + two presented frames. The test skips (exit 0) when
# no X display or Vulkan device is present, so the gate stays green on headless
# machines; a genuine failure still fails the gate.
make -C "$here" build/vk_gui_smoke
if ! "$here/build/vk_gui_smoke"; then
  echo "  FAIL: Vulkan GUI smoke test"
  exit 1
fi

echo
echo "== ImGui + Vulkan smoke test (Phase 3 ImGui backend) =="
# Windowed end-to-end check of the Dear ImGui Vulkan backend through the
# sf_vulkan_imgui integration module: ImGui context + backend init via the
# dynamic loader, then three frames of NewFrame -> build UI -> Render ->
# begin_frame -> RenderDrawData -> end_frame. The first frame uploads the font
# atlas through the backend's texture path. The test skips (exit 0) when no X
# display or Vulkan device is present, so the gate stays green on headless
# machines; a genuine failure still fails the gate.
make -C "$here" build/vk_imgui_smoke
if ! "$here/build/vk_imgui_smoke"; then
  echo "  FAIL: ImGui + Vulkan smoke test"
  exit 1
fi

echo
echo "== Vulkan preview-texture smoke test (Phase 3 preview upload) =="
# End-to-end check of the preview-texture upload path the dialog's Vulkan
# preview uses (hosts/ps8bf/src/sf_vulkan_tex.cpp): create, upload an RGBA
# image, register the descriptor set, draw it with ImGui::Image, then resize
# (reallocate the image and re-register the descriptor set). This is the path
# that failed in the 2026-12-08 in-host validation; it had never been
# runtime-tested. The test skips (exit 0) when no X display or Vulkan device is
# present, so the gate stays green on headless machines; a genuine failure still
# fails the gate.
make -C "$here" build/vk_tex_smoke
if ! "$here/build/vk_tex_smoke"; then
  echo "  FAIL: Vulkan preview-texture smoke test"
  exit 1
fi

echo
echo "all Vulkan smoke tests passed"
