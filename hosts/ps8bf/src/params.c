/* SPDX-License-Identifier: GPL-3.0-or-later */
/* params.c — implementation (see params.h). */
#include <math.h>
#include <string.h>

#include "params.h"

#include "stock_lists.h"
#include "sp_color.h"

static int sf_params_find(const char *const *list, int n, const char *stem)
{
  int i;
  if(!stem) return -1;
  for(i = 0; i < n; i++)
    if(strcmp(list[i], stem) == 0) return i;
  return -1;
}

/* --- host-side gauge and sigma helpers (see params.h) ---------------------
 * The GUI and the validator need a few numbers the Vulkan renderer computes
 * internally. These are the host's own copies so the host does not depend on
 * the retired CPU engine's headers. The renderer keeps its own copies for
 * rendering; the values are identical (the mirror comments name the renderer
 * source for each). */

/* The OFX FilmFormat surface, in mm (SpektraFilmPlugin.cpp filmFormatMm, and
 * the renderer's filmFormatLongEdgeMm in SpektraVulkanRenderer.cpp): each entry
 * is the physical long edge of that format's frame. Index 0 is the host's own
 * "Custom": its manual pixel_um value remains host-only in the GPU bridge.
 * Mirrors the renderer's FilmFormat enum (SpektraParameters.h), whose indices
 * 0..7 are the eight non-Custom gauges. */
typedef struct
{
  const char *label;
  double mm;
} sf_film_format_t;

static const sf_film_format_t SF_FILM_FORMATS[] = {
    {"Custom", 0.0},   {"8mm", 4.8},          {"Super 8", 5.79},
    {"16mm", 10.26},   {"Super 16", 12.52},   {"35mm (stills)", 35.0},
    {"Super 35", 24.89}, {"65mm", 52.48},     {"70mm / IMAX", 70.41},
};
#define SF_FILM_FORMAT_COUNT ((int)(sizeof SF_FILM_FORMATS / sizeof SF_FILM_FORMATS[0]))

int sf_film_format_count(void)
{
  return SF_FILM_FORMAT_COUNT;
}

const char *sf_film_format_label(int index)
{
  if(index < 0 || index >= SF_FILM_FORMAT_COUNT) return "";
  return SF_FILM_FORMATS[index].label;
}

double sf_film_format_mm(int index)
{
  if(index < 0 || index >= SF_FILM_FORMAT_COUNT) return 0.0;
  return SF_FILM_FORMATS[index].mm;
}

double sf_pixel_um_for_format(double format_mm, double long_edge_px)
{
  if(format_mm <= 0.0 || long_edge_px <= 0.0) return 0.0;
  return format_mm * 1000.0 / long_edge_px;
}

/* The widest Gaussian either diffusion path will build for a family, in um.
 * Mirrors the renderer's diffusionShape() in SpektraVulkanRenderer.cpp: the
 * halo and bloom lambda/spread per family, times sqrt(3) for the third
 * recursive pass. Only the halo/bloom lambda+spread matter here (the core group
 * is never the widest); the values are identical to the renderer's. */
typedef struct
{
  double halo_lambda_um;
  double halo_spread;
  double bloom_lambda_um;
  double bloom_spread;
} sf_diffusion_shape_t;

static const sf_diffusion_shape_t SF_DIFFUSION_SHAPES[] = {
    {  50.0, 2.0,  260.0, 2.5 }, /* 0 Glimmerglass */
    {  95.0, 2.0,  380.0, 2.5 }, /* 1 Black Pro-Mist (the app default) */
    { 150.0, 2.0,  650.0, 2.5 }, /* 2 Pro-Mist */
    { 200.0, 2.0, 1000.0, 2.5 }, /* 3 CineBloom */
};
#define SF_DIFFUSION_SHAPE_COUNT ((int)(sizeof SF_DIFFUSION_SHAPES / sizeof SF_DIFFUSION_SHAPES[0]))

double sf_diffusion_widest_sigma_um(int family)
{
  const sf_diffusion_shape_t *s;
  double widest;
  if(family < 0 || family >= SF_DIFFUSION_SHAPE_COUNT) family = 1; /* Black Pro-Mist */
  s = &SF_DIFFUSION_SHAPES[family];
  widest = s->halo_lambda_um * (s->halo_spread > 1.0 ? s->halo_spread : 1.0);
  {
    double b = s->bloom_lambda_um * (s->bloom_spread > 1.0 ? s->bloom_spread : 1.0);
    if(b > widest) widest = b;
  }
  return widest * 1.7320508075688772; /* sqrt(3) */
}

void sf_params_init(sf_params_block *b)
{
  if(!b) return;
  memset(b, 0, sizeof *b);
  b->magic = SF_PARAMS_BLOCK_MAGIC;
  b->version = SF_PARAMS_BLOCK_VERSION;

  /* The factory look: Kodak Ektar 100 on Kodak Ektacolor Edge. */
  b->film_index = sf_params_find(SF_FILMS, SF_FILMS_COUNT, "kodak_ektar_100");
  if(b->film_index < 0) b->film_index = 0;
  b->paper_index = sf_params_find(SF_PAPERS, SF_PAPERS_COUNT,
                                  "kodak_ektacolor_edge");
  if(b->paper_index < 0) b->paper_index = 0;

  /* Inlined defaults (were sp_params_defaults in the retired CPU engine). The
   * stage enablers default off so an unedited block renders the Phase-1 slice;
   * the sub-parameters carry the reference's own values so flipping one on lands
   * at the reference look. */
  b->scan_film = 0;
  b->process_mode = 0;
  b->scan_negative_invert = 0;
  b->camera_uv_filter_enabled = 0;
  b->camera_uv_cut_nm = 410.0f;
  b->camera_uv_amplitude = 1.0f;
  b->camera_ir_filter_enabled = 0;
  b->camera_ir_cut_nm = 675.0f;
  b->camera_ir_amplitude = 1.0f;
  b->exposure_ev = 0.0;
  b->print_exposure = 1.0;
  b->print_auto_exposure = 1;
  b->couplers_active = 1;
  b->coupler_diffusion_um = -1.0; /* from pack */
  b->coupler_amount = 1.0;
  b->coupler_inhibition_samelayer = 1.0;
  b->coupler_inhibition_interlayer = 1.0;
  b->lut_steps = 17;
  b->pixel_um = 4.0;
  b->film_format = 0; /* Custom: manual pixel_um stays host-only in the GPU bridge */
  b->input_space = 0;
  b->input_transfer = SP_TRANSFER_SRGB;
  /* On by default. Assuming sRGB for a document that carries another profile is
   * the commonest way the input gets misread, and the fallback is safe: with no
   * usable profile the two manual menus above stay in force, so this can only
   * improve the answer, never break one. */
  b->input_profile_auto = 1;
  b->input_custom_xyz_valid = 0;
  for(int i=0;i<9;i++) b->input_custom_rgb_to_xyz[i]= (i%4==0)?1.0:0.0; // identity-ish
  b->input_custom_white_xy[0]=0.3127;
  b->input_custom_white_xy[1]=0.3290;
  b->scan_mtf50_lpmm = 0.0;
  b->scan_usm_radius_um = 0.0;
  b->auto_exposure = 0;
  b->auto_exposure_method = 0;
  b->auto_exposure_ev = 0.0;

  b->boost_ev = 0.0f;
  b->boost_range = 0.0f;
  b->protect_ev = 0.0f;
  b->diffusion_on = 0;
  b->diffusion_family = 1; /* Black Pro-Mist */
  b->diffusion_strength = 1.0f;
  b->diffusion_scale = 1.0f;
  b->diffusion_warmth = 0.0f;
  b->diffusion_core_intensity = 1.0f; b->diffusion_core_size = 1.0f;
  b->diffusion_halo_intensity = 1.0f; b->diffusion_halo_size = 1.0f;
  b->diffusion_bloom_intensity = 1.0f; b->diffusion_bloom_size = 1.0f;
  b->halation_on = 0;
  b->scatter_amount = 1.0f;
  b->scatter_scale = 1.0f;
  b->halation_amount = 1.0f;
  b->halation_scale = 1.0f;
  b->grain_on = 0;
  b->grain_amount = 1.0f;
  b->grain_saturation = 1.0f;
  b->grain_seed = 0;
  b->grain_micro_structure_scale = 0.2f; /* the reference clump cell, um */
  b->grain_micro_structure_sigma_nm = 30.0f;
  b->grain_blur = 1.0f;
  b->grain_granularity = 1.0f;
  b->grain_uniformity = 1.0f;
  b->grain_sublayer_scale = 1.0f;
  b->grain_density_min = 1.0f;
  b->grain_dye_cloud = 1.0f;
  b->grain_usm_sigma = 0.7f;
  b->grain_usm_amount = 1.5f;
  b->grain_model = 1; /* production */
  b->grain_sublayers_enabled = 1; /* layered */
  b->grain_sublayer_count = 0; /* stock */
  /* The grain structure defaults are the Python reference's schema values
   * (GrainParams in the reference repo), which take precedence over the
   * engine's own figures: the per-channel and per-layer scales are absolute
   * particle-area scales, not multipliers, so a flat 1 here would erase the
   * colour and layer structure and weaken the grain. Density min stays a
   * multiplier on the engine floor. */
  {
    static const float kParticleScale[3] = { 1.6f, 1.6f, 3.2f };
    static const float kParticleScaleLayer[3] = { 2.0f, 1.0f, 0.5f };
    static const float kUniformity[3] = { 0.97f, 0.99f, 0.97f };
    int i;
    for(i = 0; i < 3; i++)
    {
      b->grain_particle_scale[i] = kParticleScale[i];
      b->grain_particle_scale_layer[i] = kParticleScaleLayer[i];
      b->grain_uniformity_rgb[i] = kUniformity[i];
      b->grain_density_min_rgb[i] = 1.0f;
    }
  }
  b->grain_final_blur_um = -1.0f;
  b->grain_dye_cloud_um = -1.0f;
  b->print_diffusion_on = 0;
  b->print_diffusion_family = 1; /* Black Pro-Mist */
  b->print_diffusion_strength = 1.0f;
  b->print_diffusion_scale = 1.0f;
  b->print_diffusion_warmth = 0.0f;
  b->print_diffusion_core_intensity = 1.0f; b->print_diffusion_core_size = 1.0f;
  b->print_diffusion_halo_intensity = 1.0f; b->print_diffusion_halo_size = 1.0f;
  b->print_diffusion_bloom_intensity = 1.0f; b->print_diffusion_bloom_size = 1.0f;
  b->scan_blur = 0.0f;
  b->scan_usm_sigma = 0.0f;
  b->scan_usm_amount = 0.0f;
  b->glare_percent = 0.0f;
  b->scan_glare_roughness = 0.7f;
  b->scan_glare_blur = 0.5f;

  /* DIR chroma gammas are 0 = "renderer default" (which now carries the
   * reference DirCouplersParams values); the print filtration and preflash
   * are neutral at 0; the halation weights are -1 = "keep the stock's own";
   * the scanner black/white corrections default off, matching the reference
   * ScannerParams (levels 0.01/0.98 are only used when enabled). */
  b->dir_gamma_same[0] = b->dir_gamma_same[1] = b->dir_gamma_same[2] = 0.0;
  b->dir_gamma_r_gb[0] = b->dir_gamma_r_gb[1] = 0.0;
  b->dir_gamma_g_rb[0] = b->dir_gamma_g_rb[1] = 0.0;
  b->dir_gamma_b_rg[0] = b->dir_gamma_b_rg[1] = 0.0;
  b->filter_m_shift = 0.0;
  b->filter_y_shift = 0.0;
  b->filter_c_shift = 0.0;
  b->preflash_exposure = 0.0;
  b->preflash_m_shift = 0.0;
  b->preflash_y_shift = 0.0;
  b->halation_strength[0] = b->halation_strength[1] = b->halation_strength[2] = -1.0;
  b->halation_first_sigma_um[0] = b->halation_first_sigma_um[1] =
      b->halation_first_sigma_um[2] = -1.0;
  b->halation_sigma_max_um = -1.0;
  b->scan_black_correction = 0;
  b->scan_white_correction = 0;
  b->scan_black_level = 0.01;
  b->scan_white_level = 0.98;
  b->film_push_pull_stops = 0.0;
  b->film_push_pull_mode = 0;
  b->negative_bleach_bypass_amount = 0.0f;
  b->negative_leuco_cyan_coupling = 0.0f;
  b->print_bleach_bypass_amount = 0.0f;
  b->film_gamma = 1.0;
  b->print_gamma = 1.0;
  b->print_push_pull_stops = 0.0;
  b->print_shadow_shape = 0.0;
  b->print_highlight_shape = 0.0;
  b->rgb_to_raw_method = 2; /* Hanatos2026, the reference default */
  /* Film plane enlarger: 1.0 scale and 0.0 offset are the no-ops. */
  b->enlarger_scale = 1.0f;
  b->enlarger_offset_x_pct = 0.0f;
  b->enlarger_offset_y_pct = 0.0f;
  /* DIR coupler diffusion tail: renderer defaults are 200 um and 0.06 weight. */
  b->dir_couplers_diffusion_tail_um = 200.0f;
  b->dir_couplers_diffusion_tail_weight = 0.06f;
  /* Grain particle area: renderer default is 0.1 um^2. */
  b->grain_particle_area_um2 = 0.2f;
  /* Colour adaptation: off by default, sub-flags on by default (matching the
   * renderer's RenderParams defaults). */
  b->color_adaptation = 0;
  b->color_adaptation_input_compression = 1;
  b->color_adaptation_curve_smoothing = 1;
  b->color_adaptation_output_lightness_compression = 1;
  b->color_adaptation_output_chroma_compression = 1;
  /* Effects family (E1): both off by default, so an unedited block renders
   * exactly as before. The gate's "black outside" and the four affect flags
   * default on (matching the renderer's RenderParams defaults); light-leak
   * following also defaults on. The vignette carries a moderate default
   * shape for when it is switched on. */
  b->film_gate_on = 0;
  b->film_gate_ratio = 0;
  b->film_gate_orientation = 0;
  b->film_gate_corner_radius = 0.0f;
  b->film_gate_softness = 0.0f;
  b->film_gate_padding = 0.0f;
  b->film_gate_black_outside = 1;
  b->film_gate_affect_distortion = 1;
  b->film_gate_affect_vignette = 1;
  b->film_gate_affect_bokeh = 1;
  b->film_gate_affect_coma = 1;
  b->film_gate_leaks_full_frame = 0; /* legacy/default: follow and clip to the gate */
  b->vignette_on = 0;
  b->vignette_amount = 0.5f;
  b->vignette_roundness = 1.0f;
  b->vignette_midpoint = 0.5f;
  b->vignette_softness = 0.5f;
  b->vignette_fstop = 0.0f;
  b->vignette_focal_length = 0.0f;
  b->vignette_mechanical = 0.0f;
  b->vignette_cat_eye = 0.0f;
  b->vignette_edge_darkening = 0.0f;
  /* Effects family (E2): off by default, so an unedited block renders exactly
   * as before. The neutral defaults match the renderer's RenderParams: no
   * radial distortion, centred, no squeeze/twist/scale/asymmetry. */
  b->distortion_on = 0;
  b->distortion_k1 = 0.0f;
  b->distortion_k2 = 0.0f;
  b->distortion_k3 = 0.0f;
  b->distortion_cx = 0.0f;
  b->distortion_cy = 0.0f;
  b->distortion_squeeze = 1.0f;
  b->distortion_twist = 0.0f;
  b->distortion_scale_x = 1.0f;
  b->distortion_scale_y = 1.0f;
  b->distortion_ax = 0.0f;
  b->distortion_ay = 0.0f;
  /* Effects family (E3): off by default, so an unedited block renders exactly
   * as before. The neutral defaults match the renderer's RenderParams: a modest
   * peak radius, a linear radial defocus profile (sharp centre, gently
   * dissolving corners), a circular aperture with no cat's-eye, rim bias,
   * highlight response or obstruction, and a soft aperture edge. */
  b->bokeh_on = 0;
  b->bokeh_radius = 100.0f;
  b->bokeh_field_power = 1.0f;
  b->bokeh_blades = 0;
  b->bokeh_curvature = 0.0f;
  b->bokeh_rotation = 0.0f;
  b->bokeh_cat_eye = 0.0f;
  b->bokeh_rim_bias = 0.0f;
  b->bokeh_highlight_response = 0.0f;
  b->bokeh_obstruction = 0.0f;
  b->bokeh_softness = 0.1f;

  /* Effects family (E4): off by default, so an unedited block renders exactly
   * as before. The neutral defaults match the renderer's RenderParams: no
   * lateral split, a quadratic radial profile, no tangential shear, no axial
   * defocus, no purple fringe or colour blur, and a full mix. */
  b->chromatic_aberration_on = 0;
  b->chromatic_aberration_lateral_amount_r = 0.0f;
  b->chromatic_aberration_lateral_amount_b = 0.0f;
  b->chromatic_aberration_edge_bias = 2.0f;
  b->chromatic_aberration_tangential = 0.0f;
  b->chromatic_aberration_axial_amount = 0.0f;
  b->chromatic_aberration_axial_radius = 0.0f;
  b->chromatic_aberration_axial_field_power = 2.0f;
  b->chromatic_aberration_purple_fringe = 0.0f;
  b->chromatic_aberration_colour_blur = 0.0f;
  b->chromatic_aberration_mix = 1.0f;

  /* Effects family (E5): off by default, so an unedited block renders exactly
   * as before. The neutral defaults match the renderer's RenderParams: no coma,
   * a linear radial profile starting at the centre, no orientation offset, a
   * neutral tangential spread, no chromatic difference of coma, a shared pupil,
   * and a full mix. */
  b->coma_on = 0;
  b->coma_amount = 0.0f;
  b->coma_field_power = 1.0f;
  b->coma_onset = 0.0f;
  b->coma_orientation = 0.0f;
  b->coma_tangential_spread = 1.0f;
  b->coma_rgb_scale = 0.0f;
  b->coma_shared_pupil = 1;
  b->coma_radius = 0.0f;
  b->coma_mix = 1.0f;

  /* Effects family (E6): off by default, so an unedited block renders exactly
   * as before. The neutral defaults match the renderer's RenderParams: no
   * swirl. The swirl extends the E3 bokeh pass, so it only has an effect while
   * the bokeh pass runs. */
  b->swirl_on = 0;
  b->swirl_strength = 0.0f;
  b->astig_strength = 0.0f;

  /* Film-body effects family (F1: Light Leaks): off by default, so an
   * unedited block renders exactly as before. The neutral default matches the
   * renderer's RenderParams: no leaks. The leak colour defaults to the warm
   * tungsten tone a seal leak through the camera back usually carries. */
  b->film_leaks_on = 0;
  b->film_leak_amount = 0.0f;
  b->film_leak_type = 0;
  b->film_leak_seed = 1;
  b->film_leak_color_r = 1.0f;
  b->film_leak_color_g = 0.85f;
  b->film_leak_color_b = 0.6f;

  /* Legacy lens coordinates remain the default. Native profiles replace the
   * complete optional group when they are selected or loaded from a preset. */
  b->lens_native_image_on = 0;
  b->lens_native_frame_width_mm = 36.0f;
  b->lens_native_frame_height_mm = 24.0f;
  b->lens_native_image_circle_radius_mm = 0.0f;
  b->lens_native_image_mapping = 0;
}

int sf_params_validate(const sf_params_block *b)
{
  if(!b) return 1;
  if(b->magic != SF_PARAMS_BLOCK_MAGIC) return 2;
  if(b->version != SF_PARAMS_BLOCK_VERSION) return 3;
  if(b->film_index < 0 || b->film_index >= SF_FILMS_COUNT) return 4;
  if(!b->scan_film && (b->paper_index < 0 || b->paper_index >= SF_PAPERS_COUNT))
    return 5;
  if(!(b->print_exposure >= 0.0 && b->print_exposure <= 10.0) ||
     !isfinite(b->print_exposure)) return 6;
  if(!(b->exposure_ev >= -8.0 && b->exposure_ev <= 8.0) ||
     !isfinite(b->exposure_ev)) return 7;
  if(!isfinite(b->auto_exposure_ev)) return 42;
  /* The runtime LUT table is 0 (exact) or 2..33 steps; 1 is meaningless. */
  if(b->lut_steps < 0 || b->lut_steps == 1 || b->lut_steps > 33) return 8;
  if(!(b->pixel_um >= 0.5 && b->pixel_um <= 40.0) || !isfinite(b->pixel_um))
    return 9;
  if(b->film_format < 0 || b->film_format >= sf_film_format_count()) return 16;
  if(b->input_space < 0 || b->input_space >= sp_color_space_count()) return 10;
  if(b->input_transfer < SP_TRANSFER_SRGB || b->input_transfer >= SP_TRANSFER_COUNT)
    return 15;
  /* output_space is legacy and unused: the render now preserves the input
   * colour space (see sf_gpu_params.cpp). The range check is kept so old
   * parameter blocks and presets still validate cleanly. */
  if(b->output_space < 0 || b->output_space > 8) return 40;
  /* Film plane enlarger: scale 0.1..4.0, offsets -50..50, all finite. */
  if(!(b->enlarger_scale >= 0.1f && b->enlarger_scale <= 4.0f) ||
     !isfinite(b->enlarger_scale)) return 41;
  if(!(b->enlarger_offset_x_pct >= -50.0f && b->enlarger_offset_x_pct <= 50.0f) ||
     !isfinite(b->enlarger_offset_x_pct)) return 42;
  if(!(b->enlarger_offset_y_pct >= -50.0f && b->enlarger_offset_y_pct <= 50.0f) ||
     !isfinite(b->enlarger_offset_y_pct)) return 43;
  /* RGB -> raw method enum (0 Hanatos2025, 1 Mallett2019, 2 Hanatos2026,
   * 3 Arctic2026, 4 Athanor2027). */
  if(b->rgb_to_raw_method < 0 || b->rgb_to_raw_method > 4) return 17;
  /* -1.0 is the "use the stock's own diffusion" sentinel; anything else must be > 0. */
  if(b->coupler_diffusion_um != -1.0 &&
     !(b->coupler_diffusion_um > 0.0 && isfinite(b->coupler_diffusion_um)))
    return 11;
  /* DIR coupler matrix controls: 0..2 inclusive, finite. */
  if(!(b->coupler_amount >= 0.0 && b->coupler_amount <= 2.0) ||
     !isfinite(b->coupler_amount)) return 12;
  if(!(b->coupler_inhibition_samelayer >= 0.0 &&
       b->coupler_inhibition_samelayer <= 2.0) ||
     !isfinite(b->coupler_inhibition_samelayer)) return 13;
  if(!(b->coupler_inhibition_interlayer >= 0.0 &&
       b->coupler_inhibition_interlayer <= 2.0) ||
     !isfinite(b->coupler_inhibition_interlayer)) return 14;
  /* Phase 2 spatial look: flags must be 0/1, families in range, strengths and
   * radii finite and non-negative. A block from an older build is re-inited
   * (see the version check above), so this only rejects corrupted data. */
  if(b->diffusion_on < 0 || b->diffusion_on > 1) return 16;
  if(b->diffusion_family < 0 || b->diffusion_family > 3) return 17;
  if(b->halation_on < 0 || b->halation_on > 1) return 18;
  if(b->process_mode < 0 || b->process_mode > 2) return 18;
  if(b->scan_negative_invert < 0 || b->scan_negative_invert > 1) return 18;
  if(b->camera_uv_filter_enabled < 0 || b->camera_uv_filter_enabled > 1) return 18;
  if(b->camera_ir_filter_enabled < 0 || b->camera_ir_filter_enabled > 1) return 18;
  if(!isfinite(b->camera_uv_cut_nm) ||
     !isfinite(b->camera_ir_cut_nm)) return 18;
  if(b->camera_uv_cut_nm < 280.0 || b->camera_uv_cut_nm > 460.0) return 18;
  if(b->camera_ir_cut_nm < 600.0 || b->camera_ir_cut_nm > 760.0) return 18;
  if(!isfinite(b->camera_uv_amplitude) ||
     !isfinite(b->camera_ir_amplitude)) return 18;
  if(b->camera_uv_amplitude < 0.0 || b->camera_uv_amplitude > 1.0) return 18;
  if(b->camera_ir_amplitude < 0.0 || b->camera_ir_amplitude > 1.0) return 18;
  if(b->grain_on < 0 || b->grain_on > 1) return 19;
  if(b->grain_model < 0 || b->grain_model > 1) return 36;
  if(b->grain_sublayers_enabled < 0 || b->grain_sublayers_enabled > 1) return 37;
  if(b->grain_sublayer_count < 0 || b->grain_sublayer_count > 8) return 38;
  if(b->print_diffusion_on < 0 || b->print_diffusion_on > 1) return 20;
  if(b->print_diffusion_family < 0 || b->print_diffusion_family > 3) return 21;
  if(!isfinite(b->boost_ev) || !isfinite(b->boost_range) || !isfinite(b->protect_ev) ||
     !isfinite(b->diffusion_strength) || !isfinite(b->diffusion_scale) ||
     !isfinite(b->diffusion_warmth) || !isfinite(b->diffusion_core_intensity) ||
     !isfinite(b->diffusion_core_size) || !isfinite(b->diffusion_halo_intensity) ||
     !isfinite(b->diffusion_halo_size) || !isfinite(b->diffusion_bloom_intensity) ||
     !isfinite(b->diffusion_bloom_size) || !isfinite(b->scatter_amount) ||
     !isfinite(b->scatter_scale) || !isfinite(b->halation_amount) ||
     !isfinite(b->halation_scale) || !isfinite(b->grain_amount) ||
     !isfinite(b->grain_blur) || !isfinite(b->grain_granularity) ||
     !isfinite(b->grain_uniformity) || !isfinite(b->grain_sublayer_scale) ||
     !isfinite(b->grain_density_min) || !isfinite(b->grain_dye_cloud) ||
     !isfinite(b->grain_usm_sigma) || !isfinite(b->grain_usm_amount) ||
     !isfinite(b->print_diffusion_strength) || !isfinite(b->print_diffusion_scale) ||
     !isfinite(b->print_diffusion_warmth) || !isfinite(b->print_diffusion_core_intensity) ||
     !isfinite(b->print_diffusion_core_size) || !isfinite(b->print_diffusion_halo_intensity) ||
     !isfinite(b->print_diffusion_halo_size) || !isfinite(b->print_diffusion_bloom_intensity) ||
     !isfinite(b->print_diffusion_bloom_size) || !isfinite(b->scan_blur) ||
     !isfinite(b->scan_usm_sigma) || !isfinite(b->scan_usm_amount) ||
     !isfinite(b->glare_percent) ||
     !isfinite(b->scan_glare_roughness) || !isfinite(b->scan_glare_blur))
    return 22;
  /* Grain surface extras: every scale finite, the absolute um overrides finite
   * (negative is the "use the stock-scaled path" sentinel). */
  {
    int k;
    for(k = 0; k < 3; k++)
      if(!isfinite(b->grain_particle_scale[k]) ||
         !isfinite(b->grain_particle_scale_layer[k]) ||
         !isfinite(b->grain_uniformity_rgb[k]) ||
         !isfinite(b->grain_density_min_rgb[k]))
        return 39;
  }
  if(!isfinite(b->grain_final_blur_um) || !isfinite(b->grain_dye_cloud_um)) return 39;
  /* Locked v1 scope extras: flags 0/1, every value finite. */
  if(b->scan_black_correction < 0 || b->scan_black_correction > 1) return 23;
  if(b->scan_white_correction < 0 || b->scan_white_correction > 1) return 24;
  {
    int k;
    for(k = 0; k < 3; k++)
      if(!isfinite(b->dir_gamma_same[k]) || !isfinite(b->halation_strength[k]) ||
         !isfinite(b->halation_first_sigma_um[k]) || !isfinite(b->halation_sigma_max_um))
        return 25;
    for(k = 0; k < 2; k++)
      if(!isfinite(b->dir_gamma_r_gb[k]) || !isfinite(b->dir_gamma_g_rb[k]) ||
         !isfinite(b->dir_gamma_b_rg[k]))
        return 25;
    if(!isfinite(b->filter_m_shift) || !isfinite(b->filter_y_shift) ||
       !isfinite(b->filter_c_shift) ||
       !isfinite(b->preflash_exposure) || !isfinite(b->preflash_m_shift) ||
       !isfinite(b->preflash_y_shift) || !isfinite(b->scan_black_level) ||
       !isfinite(b->scan_white_level))
      return 25;
  }
  /* halation Sigma Max: < 0 = the stock ceiling, else positive finite and no
   * higher than the surface's own cap. */
  if(b->halation_sigma_max_um >= 0.0 &&
     !(b->halation_sigma_max_um > 0.0 &&
       b->halation_sigma_max_um <= SF_HALATION_SIGMA_MAX_CAP_UM))
    return 41;
  /* Per-channel halation first-bounce radius: < 0 = "the stock's own", else a
   * radius the renderer can clamp to (the independent ceiling). */
  {
    int k;
    double cap = (b->halation_sigma_max_um >= 0.0) ? b->halation_sigma_max_um
                                                   : SF_HALATION_FIRST_SIGMA_UM;
    for(k = 0; k < 3; k++)
      if(b->halation_first_sigma_um[k] >= 0.0 && b->halation_first_sigma_um[k] > cap)
        return 40;
  }
  /* Spatial radius multipliers: the sliders' own range (params.h). Each one
   * multiplies a radius in micrometres, so an out-of-range multiplier is an
   * out-of-range blur, and the finiteness test above is not enough: a preset
   * read from disk or the clipboard never passes a slider, and halation runs
   * (sigma_px / 150)^2 recursive passes. */
  if(!(b->scatter_scale >= SF_BLUR_SCALE_MIN && b->scatter_scale <= SF_BLUR_SCALE_MAX) ||
     !(b->halation_scale >= SF_BLUR_SCALE_MIN && b->halation_scale <= SF_BLUR_SCALE_MAX) ||
     !(b->diffusion_scale >= SF_BLUR_SCALE_MIN && b->diffusion_scale <= SF_BLUR_SCALE_MAX) ||
     !(b->print_diffusion_scale >= SF_BLUR_SCALE_MIN &&
       b->print_diffusion_scale <= SF_BLUR_SCALE_MAX))
    return 43;
  /* Film/print curve chemistry: development stops in +-4, gammas 0.25..4. */
  if(!(b->film_push_pull_stops >= -4.0 && b->film_push_pull_stops <= 4.0) ||
     !isfinite(b->film_push_pull_stops)) return 26;
  if(!(b->film_gamma >= 0.25 && b->film_gamma <= 4.0) || !isfinite(b->film_gamma))
    return 27;
  if(!(b->print_gamma >= 0.25 && b->print_gamma <= 4.0) || !isfinite(b->print_gamma))
    return 28;
  /* OFX ranges: filterC in 0..120 CC; print push/pull in +-2 stops; the print
   * toe/shoulder shaping in +-1. */
  if(!(b->filter_c_shift >= 0.0 && b->filter_c_shift <= 120.0)) return 29;
  if(!(b->print_push_pull_stops >= -2.0 && b->print_push_pull_stops <= 2.0) ||
     !isfinite(b->print_push_pull_stops)) return 30;
  if(!(b->print_shadow_shape >= -1.0 && b->print_shadow_shape <= 1.0) ||
     !(b->print_highlight_shape >= -1.0 && b->print_highlight_shape <= 1.0) ||
     !isfinite(b->print_shadow_shape) || !isfinite(b->print_highlight_shape))
    return 31;
  /* Bleach bypass (OFX ranges): bypass amounts 0..1, leuco cyan coupling 0..2. */
  if(!isfinite(b->negative_bleach_bypass_amount) ||
     !isfinite(b->negative_leuco_cyan_coupling) ||
     !isfinite(b->print_bleach_bypass_amount))
    return 32;
  if(!(b->negative_bleach_bypass_amount >= 0.0 &&
       b->negative_bleach_bypass_amount <= 1.0)) return 33;
  if(!(b->negative_leuco_cyan_coupling >= 0.0 &&
       b->negative_leuco_cyan_coupling <= 2.0)) return 34;
  if(!(b->print_bleach_bypass_amount >= 0.0 &&
       b->print_bleach_bypass_amount <= 1.0)) return 35;
  /* DIR coupler diffusion tail: positive finite, weight 0..1. */
  if(!(b->dir_couplers_diffusion_tail_um > 0.0 &&
       isfinite(b->dir_couplers_diffusion_tail_um))) return 44;
  if(!(b->dir_couplers_diffusion_tail_weight >= 0.0 &&
       b->dir_couplers_diffusion_tail_weight <= 1.0) ||
     !isfinite(b->dir_couplers_diffusion_tail_weight)) return 45;
  /* Grain particle area: positive finite. */
  if(!(b->grain_particle_area_um2 > 0.0 &&
       isfinite(b->grain_particle_area_um2))) return 46;
  /* Colour adaptation: flags must be 0/1. */
  if(b->color_adaptation < 0 || b->color_adaptation > 1) return 47;
  if(b->color_adaptation_input_compression < 0 ||
     b->color_adaptation_input_compression > 1) return 48;
  if(b->color_adaptation_curve_smoothing < 0 ||
     b->color_adaptation_curve_smoothing > 1) return 49;
  if(b->color_adaptation_output_lightness_compression < 0 ||
     b->color_adaptation_output_lightness_compression > 1) return 50;
  if(b->color_adaptation_output_chroma_compression < 0 ||
     b->color_adaptation_output_chroma_compression > 1) return 51;
  /* Effects family (E1): flags 0/1, ratio/orientation in range, every value
   * finite and within its slider range. A block from an older build is
   * re-inited (see the version check above), so this only rejects corrupted
   * data or a preset written by a newer build. */
  if(b->film_gate_on < 0 || b->film_gate_on > 1) return 52;
  if(b->film_gate_ratio < 0 || b->film_gate_ratio > 9) return 53;
  if(b->film_gate_orientation < 0 || b->film_gate_orientation > 1) return 54;
  if(b->film_gate_black_outside < 0 || b->film_gate_black_outside > 1) return 55;
  if(b->film_gate_affect_distortion < 0 || b->film_gate_affect_distortion > 1) return 56;
  if(b->film_gate_affect_vignette < 0 || b->film_gate_affect_vignette > 1) return 57;
  if(b->film_gate_affect_bokeh < 0 || b->film_gate_affect_bokeh > 1) return 58;
  if(b->film_gate_affect_coma < 0 || b->film_gate_affect_coma > 1) return 59;
  if(!(b->film_gate_corner_radius >= 0.0f && b->film_gate_corner_radius <= 1.0f) ||
     !isfinite(b->film_gate_corner_radius)) return 60;
  if(!(b->film_gate_softness >= 0.0f && b->film_gate_softness <= 1.0f) ||
     !isfinite(b->film_gate_softness)) return 61;
  if(!(b->film_gate_padding >= 0.0f && b->film_gate_padding <= 0.95f) ||
     !isfinite(b->film_gate_padding)) return 62;
  /* Zero is the legacy/default follow-gate state, so old blocks need no migration. */
  if(b->film_gate_leaks_full_frame < 0 || b->film_gate_leaks_full_frame > 1) return 145;
  if(b->vignette_on < 0 || b->vignette_on > 1) return 63;
  if(!(b->vignette_amount >= 0.0f && b->vignette_amount <= 1.0f) ||
     !isfinite(b->vignette_amount)) return 64;
  if(!(b->vignette_roundness >= 0.0f && b->vignette_roundness <= 1.0f) ||
     !isfinite(b->vignette_roundness)) return 65;
  if(!(b->vignette_midpoint >= 0.0f && b->vignette_midpoint <= 1.0f) ||
     !isfinite(b->vignette_midpoint)) return 66;
  if(!(b->vignette_softness >= 0.0f && b->vignette_softness <= 1.0f) ||
     !isfinite(b->vignette_softness)) return 67;
  if(!(b->vignette_fstop >= 0.0f) || !isfinite(b->vignette_fstop)) return 68;
  if(!(b->vignette_focal_length >= 0.0f) || !isfinite(b->vignette_focal_length)) return 69;
  if(!(b->vignette_mechanical >= 0.0f && b->vignette_mechanical <= 1.0f) ||
     !isfinite(b->vignette_mechanical)) return 70;
  if(!(b->vignette_cat_eye >= 0.0f && b->vignette_cat_eye <= 1.0f) ||
     !isfinite(b->vignette_cat_eye)) return 71;
  if(!(b->vignette_edge_darkening >= 0.0f && b->vignette_edge_darkening <= 1.0f) ||
     !isfinite(b->vignette_edge_darkening)) return 72;
  /* Effects family (E2): flags 0/1, every value finite and within its slider
   * range. The squeeze lower bound matches the shader's domain guard
   * (max(squeeze, 0.001)); the centre is normalised [-1, 1]. */
  if(b->distortion_on < 0 || b->distortion_on > 1) return 73;
  if(!(b->distortion_k1 >= -10.0f && b->distortion_k1 <= 10.0f) ||
     !isfinite(b->distortion_k1)) return 75;
  if(!(b->distortion_k2 >= -10.0f && b->distortion_k2 <= 10.0f) ||
     !isfinite(b->distortion_k2)) return 76;
  if(!(b->distortion_cx >= -1.0f && b->distortion_cx <= 1.0f) ||
     !isfinite(b->distortion_cx)) return 77;
  if(!(b->distortion_cy >= -1.0f && b->distortion_cy <= 1.0f) ||
     !isfinite(b->distortion_cy)) return 78;
  if(!(b->distortion_squeeze >= 0.001f && b->distortion_squeeze <= 100.0f) ||
     !isfinite(b->distortion_squeeze)) return 79;
  if(!(b->distortion_twist >= -360.0f && b->distortion_twist <= 360.0f) ||
     !isfinite(b->distortion_twist)) return 80;
  if(!(b->distortion_scale_x >= 0.01f && b->distortion_scale_x <= 100.0f) ||
     !isfinite(b->distortion_scale_x)) return 81;
  if(!(b->distortion_scale_y >= 0.01f && b->distortion_scale_y <= 100.0f) ||
     !isfinite(b->distortion_scale_y)) return 82;
  if(!(b->distortion_ax >= -10.0f && b->distortion_ax <= 10.0f) ||
     !isfinite(b->distortion_ax)) return 83;
  if(!(b->distortion_ay >= -10.0f && b->distortion_ay <= 10.0f) ||
     !isfinite(b->distortion_ay)) return 84;
  /* Effects family (E3): flags 0/1, every value finite and within its slider
   * range. The radius ceiling matches the renderer's kVulkanBokehRadiusPx tile
   * overlap, so the gather radius and the reserved overlap cannot drift apart;
   * the field power matches the shader's clamp (0..4); the blade count is 0
   * (circular) or a polygon of up to 20 blades. */
  if(b->bokeh_on < 0 || b->bokeh_on > 1) return 86;
  if(!(b->bokeh_radius >= 0.0f && b->bokeh_radius <= 2400.0f) ||
     !isfinite(b->bokeh_radius)) return 87;
  if(!(b->bokeh_field_power >= 0.0f && b->bokeh_field_power <= 4.0f) ||
     !isfinite(b->bokeh_field_power)) return 88;
  if(b->bokeh_blades < 0 || b->bokeh_blades > 20) return 89;
  if(!(b->bokeh_curvature >= 0.0f && b->bokeh_curvature <= 1.0f) ||
     !isfinite(b->bokeh_curvature)) return 90;
  if(!(b->bokeh_rotation >= -360.0f && b->bokeh_rotation <= 360.0f) ||
     !isfinite(b->bokeh_rotation)) return 91;
  if(!(b->bokeh_cat_eye >= 0.0f && b->bokeh_cat_eye <= 1.0f) ||
     !isfinite(b->bokeh_cat_eye)) return 92;
  if(!(b->bokeh_rim_bias >= 0.0f && b->bokeh_rim_bias <= 1.0f) ||
     !isfinite(b->bokeh_rim_bias)) return 93;
  if(!(b->bokeh_highlight_response >= 0.0f && b->bokeh_highlight_response <= 1.0f) ||
     !isfinite(b->bokeh_highlight_response)) return 94;
  if(!(b->bokeh_obstruction >= 0.0f && b->bokeh_obstruction <= 1.0f) ||
     !isfinite(b->bokeh_obstruction)) return 95;
  if(!(b->bokeh_softness >= 0.0f && b->bokeh_softness <= 1.0f) ||
     !isfinite(b->bokeh_softness)) return 96;

  /* Effects family (E4): the on/off flag is 0 or 1; the lateral split amounts
   * are the per-channel radial scale deviations about the frame centre (the
   * lensfun LINEAR/POLY3 kr/kb and vr/vb spirit, where a real lens sits within
   * about +/-0.01 and 0.1 is an extreme); the edge bias matches the shader's
   * clamp and the purzos reference range (0.5..4); the tangential shear is the
   * ACM-style alpha4/alpha5 range (+/-0.01); the axial amount is 0..1; the
   * axial radius ceiling matches the renderer's kVulkanChromaticAberrationRadiusPx
   * tile overlap, so the gather radius and the reserved overlap cannot drift
   * apart; the axial field power matches the shader's clamp (0..4); the purple
   * fringe, colour blur and mix are 0..1. */
  if(b->chromatic_aberration_on < 0 || b->chromatic_aberration_on > 1) return 97;
  if(!(b->chromatic_aberration_lateral_amount_r >= -0.1f && b->chromatic_aberration_lateral_amount_r <= 0.1f) ||
     !isfinite(b->chromatic_aberration_lateral_amount_r)) return 98;
  if(!(b->chromatic_aberration_lateral_amount_b >= -0.1f && b->chromatic_aberration_lateral_amount_b <= 0.1f) ||
     !isfinite(b->chromatic_aberration_lateral_amount_b)) return 99;
  if(!(b->chromatic_aberration_edge_bias >= 0.5f && b->chromatic_aberration_edge_bias <= 4.0f) ||
     !isfinite(b->chromatic_aberration_edge_bias)) return 100;
  if(!(b->chromatic_aberration_tangential >= -0.01f && b->chromatic_aberration_tangential <= 0.01f) ||
     !isfinite(b->chromatic_aberration_tangential)) return 101;
  if(!(b->chromatic_aberration_axial_amount >= 0.0f && b->chromatic_aberration_axial_amount <= 1.0f) ||
     !isfinite(b->chromatic_aberration_axial_amount)) return 102;
  if(!(b->chromatic_aberration_axial_radius >= 0.0f && b->chromatic_aberration_axial_radius <= 1200.0f) ||
     !isfinite(b->chromatic_aberration_axial_radius)) return 103;
  if(!(b->chromatic_aberration_axial_field_power >= 0.0f && b->chromatic_aberration_axial_field_power <= 4.0f) ||
     !isfinite(b->chromatic_aberration_axial_field_power)) return 104;
  if(!(b->chromatic_aberration_purple_fringe >= 0.0f && b->chromatic_aberration_purple_fringe <= 1.0f) ||
     !isfinite(b->chromatic_aberration_purple_fringe)) return 105;
  if(!(b->chromatic_aberration_colour_blur >= 0.0f && b->chromatic_aberration_colour_blur <= 1.0f) ||
     !isfinite(b->chromatic_aberration_colour_blur)) return 106;
  if(!(b->chromatic_aberration_mix >= 0.0f && b->chromatic_aberration_mix <= 1.0f) ||
     !isfinite(b->chromatic_aberration_mix)) return 107;

  /* Effects family (E5): the on/off and shared-pupil flags are 0 or 1; the
   * amount is 0..1; the field power matches the shader's clamp (0..4); the
   * onset is 0..1; the orientation is degrees (-180..180); the tangential
   * spread scales the TA_y component (0..2, where 1 is the physical Seidel
   * law and the peak displacement stays within the radius ceiling); the RGB
   * scale is the chromatic difference of coma (-1..1, normalised by maxK in
   * the shader); the radius ceiling matches the renderer's kVulkanComaRadiusPx
   * tile overlap, so the gather radius and the reserved overlap cannot drift
   * apart; the mix is 0..1. */
  if(b->coma_on < 0 || b->coma_on > 1) return 108;
  if(!(b->coma_amount >= 0.0f && b->coma_amount <= 1.0f) ||
     !isfinite(b->coma_amount)) return 109;
  if(!(b->coma_field_power >= 0.0f && b->coma_field_power <= 4.0f) ||
     !isfinite(b->coma_field_power)) return 110;
  if(!(b->coma_onset >= 0.0f && b->coma_onset <= 1.0f) ||
     !isfinite(b->coma_onset)) return 111;
  if(!(b->coma_orientation >= -180.0f && b->coma_orientation <= 180.0f) ||
     !isfinite(b->coma_orientation)) return 112;
  if(!(b->coma_tangential_spread >= 0.0f && b->coma_tangential_spread <= 2.0f) ||
     !isfinite(b->coma_tangential_spread)) return 113;
  if(!(b->coma_rgb_scale >= -1.0f && b->coma_rgb_scale <= 1.0f) ||
     !isfinite(b->coma_rgb_scale)) return 114;
  if(b->coma_shared_pupil < 0 || b->coma_shared_pupil > 1) return 115;
  if(!(b->coma_radius >= 0.0f && b->coma_radius <= 1200.0f) ||
     !isfinite(b->coma_radius)) return 116;
  if(!(b->coma_mix >= 0.0f && b->coma_mix <= 1.0f) ||
     !isfinite(b->coma_mix)) return 117;

  /* Effects family (E6): the swirl flag is 0 or 1; the strength is the
   * rotation at the field edge in degrees (-180..180), one full half-turn
   * either way. The swirl extends the E3 bokeh pass, so it shares the bokeh
   * radius ceiling and needs no radius of its own. */
  if(b->swirl_on < 0 || b->swirl_on > 1) return 118;
  if(!(b->swirl_strength >= -180.0f && b->swirl_strength <= 180.0f) ||
     !isfinite(b->swirl_strength)) return 119;
  /* The astigmatic stretch is a 0..1 amount: 0 is the round kernel, 1 the
   * full tangential ellipse at the field edge. */
  if(!(b->astig_strength >= 0.0f && b->astig_strength <= 1.0f) ||
     !isfinite(b->astig_strength)) return 138;

  /* Film-body effects family (F1: Light Leaks): the flag is 0 or 1; the leak
   * amount is 0..1; the leak type is 0..6 (the seven archetypes); the colour
   * channels are 0..1; the seed is arbitrary. */
  if(b->film_leaks_on < 0 || b->film_leaks_on > 1) return 120;
  if(!(b->film_leak_amount >= 0.0f && b->film_leak_amount <= 1.0f) ||
     !isfinite(b->film_leak_amount)) return 121;
  if(b->film_leak_type < 0 || b->film_leak_type > 6) return 122;
  if(!(b->film_leak_color_r >= 0.0f && b->film_leak_color_r <= 1.0f) ||
     !isfinite(b->film_leak_color_r)) return 123;
  if(!(b->film_leak_color_g >= 0.0f && b->film_leak_color_g <= 1.0f) ||
     !isfinite(b->film_leak_color_g)) return 124;
  if(!(b->film_leak_color_b >= 0.0f && b->film_leak_color_b <= 1.0f) ||
     !isfinite(b->film_leak_color_b)) return 125;
  /* Radial distortion 3, the r^6 term that completes the fit to the measured
   * lensfun profiles; the same +/-10 envelope as k1 and k2. */
  if(!(b->distortion_k3 >= -10.0f && b->distortion_k3 <= 10.0f) ||
     !isfinite(b->distortion_k3)) return 137;
  /* Optional native-image mapping. The complete group is present in every
   * block, with 35 mm defaults for old records and presets. A version-36 block
   * written before this group existed has a zeroed reserved tail; it is still
   * a valid legacy block when native mapping is off. */
  if(b->lens_native_image_on == 0 && b->lens_native_frame_width_mm == 0.0f &&
     b->lens_native_frame_height_mm == 0.0f &&
     b->lens_native_image_circle_radius_mm == 0.0f &&
     b->lens_native_image_mapping == 0) return 0;
  if(b->lens_native_image_on < 0 || b->lens_native_image_on > 1) return 139;
  if(b->lens_native_image_mapping < 0 || b->lens_native_image_mapping > 1) return 140;
  if(!(b->lens_native_frame_width_mm > 0.0f) ||
     !isfinite(b->lens_native_frame_width_mm)) return 141;
  if(!(b->lens_native_frame_height_mm > 0.0f) ||
     !isfinite(b->lens_native_frame_height_mm)) return 142;
  if(!(b->lens_native_image_circle_radius_mm >= 0.0f) ||
     !isfinite(b->lens_native_image_circle_radius_mm)) return 143;
  if(b->lens_native_image_on && b->lens_native_image_mapping == 1 &&
     !(b->lens_native_image_circle_radius_mm > 0.0f)) return 144;
  return 0;
}
