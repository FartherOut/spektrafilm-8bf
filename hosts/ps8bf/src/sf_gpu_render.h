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
 * The CPU render path is retired: the Vulkan renderer is the source of truth,
 * so this seam is the only render path and there is no CPU fallback (a non-zero
 * return means the host reports the error and does not render). */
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

/* Render the (win_x1, win_y1)-(win_x2, win_y2) window of the sw x sh
 * interleaved f32 RGB source in *src into the dw x dh interleaved f32 RGB
 * destination in *dst, using the settings in *pb. The window must be inside the
 * source and match the destination's size. The renderer's spatial effects
 * anchor to the full source frame, not to the window, so the crop pixels come
 * out identical to what sf_gpu_render_frame would put in the same pixels of a
 * full-frame render. Returns 0 on success; sf_gpu_render_error() then gives a
 * short reason. */
int sf_gpu_render_window(const float *src, int sw, int sh,
                         float *dst, int dw, int dh,
                         int win_x1, int win_y1, int win_x2, int win_y2,
                         const sf_params_block *pb);

/* A short, NUL-terminated reason for the most recent sf_gpu_render_frame
 * failure. Valid until the next call. */
const char *sf_gpu_render_error(void);

#ifdef __cplusplus
}
#endif
