/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_render.h — the C-callable seam from the .8bf's filter loop to the
 * Vulkan renderer (phase 4 of docs/VULKAN_GPU_PLAN.md).
 *
 * filter_loop.c is C and the renderer is C++, so this is the one place the two
 * meet. The filter loop hands over its interleaved f32 RGB tile (0..1, the
 * input transfer not yet applied) and the persisted parameter block; the seam
 * expands the tile to the RGBA float32 the renderer requires, projects the
 * block onto RenderParams (sf_gpu_params), renders, and collapses the result
 * back to RGB in place.
 *
 * The seam is compiled and called only by the shipping builds, which define
 * SPEKTRAFILM_GPU_RENDER. The Linux byte-parity harness compiles filter_loop.c
 * without the macro and stays on the CPU chain, so the refrender contract is
 * untouched (decision D2: the CPU engine is the oracle, not a shipping render
 * path). */
#pragma once

#include "params.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Render the w x h interleaved f32 RGB tile in *rgb in place through the
 * Vulkan renderer, using the settings in *pb. Returns 0 on success and a
 * non-zero code on failure; sf_gpu_render_error() then returns a short reason.
 * Per D2 there is no CPU fallback: a non-zero return means the host should
 * report the error and not render. */
int sf_gpu_render_frame(float *rgb, int w, int h, const sf_params_block *pb);

/* A short, NUL-terminated reason for the most recent sf_gpu_render_frame
 * failure. Valid until the next call. */
const char *sf_gpu_render_error(void);

#ifdef __cplusplus
}
#endif
