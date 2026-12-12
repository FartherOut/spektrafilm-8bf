/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_params.h — the parameter bridge from the .8bf's persisted parameter
 * block (sf_params_block, params.h) to the Vulkan renderer's RenderParams
 * (SpektraParameters.h).
 *
 * The host's flat block is the shared parameter surface; the Vulkan renderer
 * consumes spektrafilm::RenderParams. This is the only place the two surfaces
 * meet, so the field mappings, the sentinel conventions ("the stock's own") and
 * the (gamut, transfer) -> ColorSpace projection all live in sf_gpu_params.cpp.
 *
 * Film and paper indices are mapped by stock *name*, never by copying the
 * index: the host's list is alphabetical (stock_lists.h, generated from the
 * vendored data) while the renderer's is the OFX legacy order
 * (sf_ofx_stock_order.h). The two lists hold the same 20 films / 8 papers but
 * in different orders, so a name lookup is required; an out-of-range index
 * falls back to the renderer's default.
 *
 * C++ only: the target type is a C++ struct, so this header is included from
 * C++ translation units (the GPU render path), not from the C filter loop.
 */
#pragma once

#include "params.h"
#include "SpektraParameters.h"

/* Project the host's persisted parameter block onto the renderer's RenderParams.
 *
 * *out starts from the renderer's own defaults (RenderParams{}), so every field
 * the host does not expose keeps its renderer default. Fields the host exposes
 * with a "the stock's own" sentinel (dir gammas at 0, halation weights/radii
 * below 0, coupler diffusion below 0, grain blurs below 0, sub-layer count 0)
 * also keep the renderer default. The block is assumed to have passed
 * sf_params_validate(); out-of-range values are clamped defensively. */
void sf_gpu_params_from_block(const sf_params_block *b, spektrafilm::RenderParams *out);
