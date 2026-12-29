/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_params.cpp — the parameter bridge implementation. See sf_gpu_params.h.
 *
 * Derived from chaert-s/spektrafilm-ofx (GPL-3.0-or-later), pinned at
 * upstream/spektrafilm-ofx (86476afc): the RenderParams field set, the
 * ColorSpace enumeration and the sentinel conventions follow the OFX plugin's
 * own parameter surface. THIRD-PARTY-NOTICES.md section 4.
 */

#include "sf_gpu_params.h"

#include <cmath>
#include <cstring>

/* The host's stock lists (SF_FILMS / SF_PAPERS) and the renderer's stock
 * lists (kSpektraOfxFilmStocks / kSpektraOfxPaperStocks). Both are generated
 * from the same data-directory scan (spektra-core/gpu/tools/
 * data_stock_lists.py), so they hold the same stocks in the same order; the
 * bridge still maps a host index to a renderer index by stock name, and
 * neither table is a hardcoded copy that could drift. */
#include "stock_lists.h"
#include "sf_ofx_stock_order.h"

namespace {

using namespace spektrafilm;

/* ------------------------------------------------------------------ colour --
 * The renderer's 26 ColorSpace entries are fixed (primaries, transfer) pairs
 * driven by the generated profile curves; the host splits the two into
 * independent axes (input_space x input_transfer, 19 x 17). Only the 26
 * combinations below have an exact renderer counterpart. Anything else falls
 * back to Srgb: the renderer cannot represent it, and the limitation is
 * documented in docs/VULKAN_GPU_PLAN.md. The default host selection (sRGB
 * primaries, sRGB curve) maps exactly.
 *
 * Host gamut indices (sp_color.c SP_COLOR_SPACES): 0 sRGB, 1 Display P3,
 * 2 DCI-P3, 3 P3-D65, 4 Rec.709, 5 Rec.2020, 6 Adobe RGB (1998), 7 ProPhoto
 * RGB, 8 ACES2065-1, 9 ACEScg, 10 ARRI WG4, 11 ARRI WG3, 12 Blackmagic WG,
 * 13 DaVinci WG, 14 RED WG, 15 S-Gamut3, 16 S-Gamut3.Cine, 17 Cinema Gamut,
 * 18 V-Gamut.
 * Host transfer indices (sp_color.h sp_input_transfer_t): 0 sRGB, 1 Linear,
 * 2 G2.2, 3 ProPhoto, 4 G2.4, 5 G2.6, 6 LogC4, 7 LogC3, 8 BMDFilm, 9 DaVinci,
 * 10 Log3G10, 11 S-Log3, 12 CanonLog2, 13 CanonLog3, 14 V-Log, 15 ACEScct,
 * 16 ACEScc. */
struct ColorSpacePair
{
  int gamut;
  int transfer;
  ColorSpace space;
};

const ColorSpacePair kColorSpacePairs[] = {
  {10,  6, ColorSpace::ArriLogC4},
  {11,  7, ColorSpace::ArriLogC3Ei800},
  {12,  8, ColorSpace::BmdFilmWideGamutGen5},
  {13,  9, ColorSpace::DavinciIntermediateWideGamut},
  {14, 10, ColorSpace::RedLog3G10RedWideGamutRgb},
  {15, 11, ColorSpace::SonySLog3SGamut3},
  {16, 11, ColorSpace::SonySLog3SGamut3Cine},
  {17, 12, ColorSpace::CanonLog2CinemaGamutD55},
  {17, 13, ColorSpace::CanonLog3CinemaGamutD55},
  {18, 14, ColorSpace::PanasonicVLogVGamut},
  { 8,  1, ColorSpace::Aces2065_1},
  { 9,  1, ColorSpace::AcesCg},
  { 9, 15, ColorSpace::AcesCct},
  { 9, 16, ColorSpace::AcesCc},
  { 5,  1, ColorSpace::LinearRec2020},
  { 4,  1, ColorSpace::LinearRec709},
  { 3,  1, ColorSpace::LinearP3D65},
  { 0,  0, ColorSpace::Srgb},
  { 1,  0, ColorSpace::DisplayP3},
  { 7,  3, ColorSpace::ProPhotoRgb},
  /* The renderer's Adobe RGB (1998) entry uses gamma 2.19921875, the host's
   * G2.2 is 2.2: the closest available pair, not an exact match. */
  { 6,  2, ColorSpace::AdobeRgb1998},
  { 2,  5, ColorSpace::DciP3},
  { 3,  2, ColorSpace::P3D65Gamma22},
  { 3,  5, ColorSpace::P3D65Gamma26},
  { 4,  2, ColorSpace::Rec709Gamma22},
  { 4,  4, ColorSpace::Rec709Gamma24},
};

ColorSpace sf_gpu_color_space(int gamut, int transfer)
{
  for(const ColorSpacePair &p : kColorSpacePairs)
    if(p.gamut == gamut && p.transfer == transfer)
      return p.space;
  return ColorSpace::Srgb; /* the renderer cannot represent this pair exactly */
}

/* Map a host stock index to the renderer's index by stock name. Returns
 * *fallback* (the caller's current value) when the index is out of range or
 * the name is not found. The host and renderer lists hold the same stocks, so
 * a name miss only happens for a stale index or a list that has drifted; the
 * fallback keeps the render safe. */
int sf_gpu_stock_index(int host_index, int host_count,
                       const char *const *host_stocks,
                       const char *const *ofx_stocks, int ofx_count,
                       int fallback)
{
  if(host_index < 0 || host_index >= host_count)
    return fallback;
  const char *name = host_stocks[host_index];
  for(int i = 0; i < ofx_count; i++)
    if(std::strcmp(name, ofx_stocks[i]) == 0)
      return i;
  return fallback; /* name not in the renderer list: stale index or drift */
}

/* The sRGB transfer's inverse (the decoding half of colour.RGB_to_RGB with
 * apply_cctf_decoding, which the reference applies to the scanner black/white
 * levels). Values outside [0, 1] are clamped by the host's range check. */
double srgbDisplayToLinear(double x)
{
  if(x <= 0.04045)
    return x / 12.92;
  return std::pow((x + 0.055) / 1.055, 2.4);
}

} // namespace

void sf_gpu_params_from_block(const sf_params_block *b, RenderParams *out)
{
  if(!b || !out)
    return;
  *out = RenderParams{}; /* start from the renderer's own defaults */

  /* --- tiling --------------------------------------------------------------- */
  /* The renderer's default is LegacyFullFrame, which allocates every scratch
   * buffer at full image resolution and keeps them all alive at once: at 48 MP
   * that is ~23 GB of VRAM, which spills to system RAM on a 12 GB card and
   * makes the render PCIe-bound. The tiled path processes the image in
   * 512x256 tiles and reuses the scratch buffers across tiles, so the same
   * render needs ~800 MB. When the enabled effect stack grows the tile overlap
   * (and with it the working window), the renderer's budget-aware planner
   * shrinks the tiles so the working set stays within a VRAM budget derived
   * from the card's device memory; the shrink only changes where the frame is
   * cut, never the pixels. The host never selects Grain Synthesis (its grain
   * model is 0 or 1 only), so the tiled path's one unsupported feature does
   * not apply here. */
  out->gpuRenderTiling = GpuRenderTilingMode::Tiled;

  /* --- process and stock -------------------------------------------------- */
  /* The host's "Scan negative" checkbox only applies when the processing mode
   * is "Print simulation" (0): it skips the print stage. The renderer's
   * ProcessMode::ScanNegative does the same, so map the checkbox to that mode
   * when it is checked and the mode is Print simulation. */
  if(b->process_mode == 0 && b->scan_film)
    out->process = ProcessMode::ScanNegative;
  else
    out->process = static_cast<ProcessMode>(b->process_mode);
  out->scanNegativeInvert = b->scan_negative_invert != 0;
  /* Map by stock name; an out-of-range index keeps the caller's current value
   * (the RenderParams default), so the render stays safe. */
  out->film = sf_gpu_stock_index(b->film_index, SF_FILMS_COUNT, SF_FILMS,
                                 kSpektraOfxFilmStocks, kSpektraOfxFilmStockCount,
                                 out->film);
  out->paper = sf_gpu_stock_index(b->paper_index, SF_PAPERS_COUNT, SF_PAPERS,
                                  kSpektraOfxPaperStocks, kSpektraOfxPaperStockCount,
                                  out->paper);

  /* --- exposure ----------------------------------------------------------- */
  /* The renderer measures its own auto-exposure EV and adds it internally
   * (filmExposureEv + autoExposureEv), so the host's auto_exposure_ev must NOT
   * be added here: that would double-correct. Only the user's exposure_ev is
   * projected. */
  out->filmExposureEv = static_cast<float>(b->exposure_ev);
  out->autoExposure = b->auto_exposure != 0;
  out->autoExposureMethod = static_cast<AutoExposureMethod>(b->auto_exposure_method);
  /* The host's print_exposure is a multiplier (default 1.0, range 0..10); the
   * renderer's printExposureEv is an EV the shader applies as exp2(). A
   * non-positive multiplier is degenerate (log2 undefined); it maps to 0. */
  out->printExposureEv = (b->print_exposure > 0.0)
                           ? static_cast<float>(std::log2(b->print_exposure))
                           : 0.0f;
  out->printAutoExposure = (b->print_auto_exposure != 0) ? 1.0f : 0.0f;

  /* --- camera filters ----------------------------------------------------- */
  out->cameraUvFilterEnabled = b->camera_uv_filter_enabled != 0;
  out->cameraUvCutNm = b->camera_uv_cut_nm;
  out->cameraUvAmplitude = b->camera_uv_amplitude;
  out->cameraIrFilterEnabled = b->camera_ir_filter_enabled != 0;
  out->cameraIrCutNm = b->camera_ir_cut_nm;
  out->cameraIrAmplitude = b->camera_ir_amplitude;

  /* --- input colour space ------------------------------------------------- */
  out->inputColorSpace = sf_gpu_color_space(b->input_space, b->input_transfer);

  /* --- output colour space ------------------------------------------------
   * Space-preserving: a .8bf filter works on the host's pixel layer, which
   * keeps its own colour space, so the render is encoded back into the same
   * space the input was decoded from. An independent output selection would
   * mislabel the returned pixels for the layer. The host's output_space field
   * is legacy and is no longer consulted. */
  out->outputColorSpace = out->inputColorSpace;
  out->outputRole = OutputRole::DisplaySdr; /* .8bf is SDR-only */

  /* --- colour adaptation -------------------------------------------------- */
  out->colorAdaptation = b->color_adaptation != 0;
  out->colorAdaptationInputCompression = b->color_adaptation_input_compression != 0;
  out->colorAdaptationCurveSmoothing = b->color_adaptation_curve_smoothing != 0;
  out->colorAdaptationOutputLightnessCompression =
      b->color_adaptation_output_lightness_compression != 0;
  out->colorAdaptationOutputChromaCompression =
      b->color_adaptation_output_chroma_compression != 0;

  /* --- film plane enlarger ------------------------------------------------ */
  out->enlargerScale = b->enlarger_scale;
  out->enlargerOffsetXPercent = b->enlarger_offset_x_pct;
  out->enlargerOffsetYPercent = b->enlarger_offset_y_pct;

  /* --- RGB -> film raw ---------------------------------------------------- */
  out->rgbToRawMethod = static_cast<RgbToRawMethod>(b->rgb_to_raw_method);

  /* --- film format -------------------------------------------------------- */
  /* Host index 0 is "Custom". Its pixel_um value is host-only in this legacy
   * bridge. Do not project it into the renderer implicitly: the committed
   * lens-radius calibration uses the renderer's gauge pitch. Renderer callers
   * can still set filmPixelSizeUm explicitly. Host indices 1..8 map to
   * FilmFormat 0..7 with identical mm values. */
  if(b->film_format > 0 && b->film_format <= 8)
    out->filmFormat = static_cast<FilmFormat>(b->film_format - 1);

  /* --- film / print curve chemistry --------------------------------------- */
  out->filmPushPullStops = static_cast<float>(b->film_push_pull_stops);
  out->filmPushPullMode = static_cast<PushPullMode>(b->film_push_pull_mode);
  out->printPushPullStops = static_cast<float>(b->print_push_pull_stops);
  out->negativeBleachBypassAmount = static_cast<float>(b->negative_bleach_bypass_amount);
  out->negativeLeucoCyanCoupling = static_cast<float>(b->negative_leuco_cyan_coupling);
  out->printBleachBypassAmount = static_cast<float>(b->print_bleach_bypass_amount);
  out->filmGamma = static_cast<float>(b->film_gamma);
  out->printGamma = static_cast<float>(b->print_gamma);
  out->printShadowShape = static_cast<float>(b->print_shadow_shape);
  out->printHighlightShape = static_cast<float>(b->print_highlight_shape);

  /* --- enlarger filters and preflash -------------------------------------- */
  out->filterC = static_cast<float>(b->filter_c_shift);
  out->filterMShift = static_cast<float>(b->filter_m_shift);
  out->filterYShift = static_cast<float>(b->filter_y_shift);
  out->preflashExposure = static_cast<float>(b->preflash_exposure);
  out->preflashMFilterShift = static_cast<float>(b->preflash_m_shift);
  out->preflashYFilterShift = static_cast<float>(b->preflash_y_shift);

  /* --- DIR couplers ------------------------------------------------------- */
  /* The renderer gates DIR on dirCouplersAmount > 0; the host gates it with
   * couplers_active. */
  out->dirCouplersAmount = b->couplers_active ? static_cast<float>(b->coupler_amount) : 0.0f;
  /* coupler_diffusion_um < 0 is the "take the stock's own core size"
   * sentinel; keep the renderer default (20 um). */
  if(b->coupler_diffusion_um >= 0.0)
    out->dirCouplersDiffusionUm = static_cast<float>(b->coupler_diffusion_um);
  out->dirCouplersDiffusionTailUm = b->dir_couplers_diffusion_tail_um;
  out->dirCouplersDiffusionTailWeight = b->dir_couplers_diffusion_tail_weight;
  out->dirCouplersInhibitionSameLayer = static_cast<float>(b->coupler_inhibition_samelayer);
  out->dirCouplersInhibitionInterlayer = static_cast<float>(b->coupler_inhibition_interlayer);
  /* A dir gamma of 0 is the "the stock's own fitted coefficients" sentinel;
   * keep the renderer default for that channel. */
  if(b->dir_gamma_same[0] != 0.0) out->dirCouplersGammaSameLayerR = static_cast<float>(b->dir_gamma_same[0]);
  if(b->dir_gamma_same[1] != 0.0) out->dirCouplersGammaSameLayerG = static_cast<float>(b->dir_gamma_same[1]);
  if(b->dir_gamma_same[2] != 0.0) out->dirCouplersGammaSameLayerB = static_cast<float>(b->dir_gamma_same[2]);
  if(b->dir_gamma_r_gb[0] != 0.0) out->dirCouplersGammaRToG = static_cast<float>(b->dir_gamma_r_gb[0]);
  if(b->dir_gamma_r_gb[1] != 0.0) out->dirCouplersGammaRToB = static_cast<float>(b->dir_gamma_r_gb[1]);
  if(b->dir_gamma_g_rb[0] != 0.0) out->dirCouplersGammaGToR = static_cast<float>(b->dir_gamma_g_rb[0]);
  if(b->dir_gamma_g_rb[1] != 0.0) out->dirCouplersGammaGToB = static_cast<float>(b->dir_gamma_g_rb[1]);
  if(b->dir_gamma_b_rg[0] != 0.0) out->dirCouplersGammaBToR = static_cast<float>(b->dir_gamma_b_rg[0]);
  if(b->dir_gamma_b_rg[1] != 0.0) out->dirCouplersGammaBToG = static_cast<float>(b->dir_gamma_b_rg[1]);

  /* --- halation and scatter ----------------------------------------------- */
  out->halationEnabled = b->halation_on != 0;
  out->scatterAmount = b->scatter_amount;
  out->scatterScale = b->scatter_scale;
  out->halationAmount = b->halation_amount;
  out->halationScale = b->halation_scale;
  out->halationBoostEv = b->boost_ev;
  out->halationBoostRange = b->boost_range;
  out->halationProtectEv = b->protect_ev;
  /* A halation weight below 0 is the "the stock's own" sentinel; keep the
   * renderer default for that channel. */
  if(b->halation_strength[0] >= 0.0) out->halationStrengthR = static_cast<float>(b->halation_strength[0]);
  if(b->halation_strength[1] >= 0.0) out->halationStrengthG = static_cast<float>(b->halation_strength[1]);
  if(b->halation_strength[2] >= 0.0) out->halationStrengthB = static_cast<float>(b->halation_strength[2]);
  /* A first-bounce radius below 0 is the "the stock's own" sentinel; keep the
   * renderer default (65 um). */
  if(b->halation_first_sigma_um[0] >= 0.0) out->halationFirstSigmaUmR = static_cast<float>(b->halation_first_sigma_um[0]);
  if(b->halation_first_sigma_um[1] >= 0.0) out->halationFirstSigmaUmG = static_cast<float>(b->halation_first_sigma_um[1]);
  if(b->halation_first_sigma_um[2] >= 0.0) out->halationFirstSigmaUmB = static_cast<float>(b->halation_first_sigma_um[2]);

  /* --- camera diffusion --------------------------------------------------- */
  out->cameraDiffusionEnabled = b->diffusion_on != 0;
  out->cameraDiffusionFamily = static_cast<DiffusionFilterFamily>(b->diffusion_family);
  out->cameraDiffusionStrength = b->diffusion_strength;
  out->cameraDiffusionSpatialScale = b->diffusion_scale;
  out->cameraDiffusionHaloWarmth = b->diffusion_warmth;
  out->cameraDiffusionCoreIntensity = b->diffusion_core_intensity;
  out->cameraDiffusionCoreSize = b->diffusion_core_size;
  out->cameraDiffusionHaloIntensity = b->diffusion_halo_intensity;
  out->cameraDiffusionHaloSize = b->diffusion_halo_size;
  out->cameraDiffusionBloomIntensity = b->diffusion_bloom_intensity;
  out->cameraDiffusionBloomSize = b->diffusion_bloom_size;

  /* --- print diffusion ---------------------------------------------------- */
  out->printDiffusionEnabled = b->print_diffusion_on != 0;
  out->printDiffusionFamily = static_cast<DiffusionFilterFamily>(b->print_diffusion_family);
  out->printDiffusionStrength = b->print_diffusion_strength;
  out->printDiffusionSpatialScale = b->print_diffusion_scale;
  out->printDiffusionHaloWarmth = b->print_diffusion_warmth;
  out->printDiffusionCoreIntensity = b->print_diffusion_core_intensity;
  out->printDiffusionCoreSize = b->print_diffusion_core_size;
  out->printDiffusionHaloIntensity = b->print_diffusion_halo_intensity;
  out->printDiffusionHaloSize = b->print_diffusion_halo_size;
  out->printDiffusionBloomIntensity = b->print_diffusion_bloom_intensity;
  out->printDiffusionBloomSize = b->print_diffusion_bloom_size;

  /* --- grain -------------------------------------------------------------- */
  out->grainEnabled = b->grain_on != 0;
  out->grainModel = static_cast<GrainModel>(b->grain_model);
  out->grainAmount = b->grain_amount;
  out->grainSaturation = b->grain_saturation;
  out->grainSeed = static_cast<uint32_t>(b->grain_seed);
  out->grainMicroStructureScale = b->grain_micro_structure_scale;
  out->grainMicroStructureSigmaNm = b->grain_micro_structure_sigma_nm;
  out->grainSublayersEnabled = b->grain_sublayers_enabled != 0;
  /* grain_sublayer_count 0 is the "the stock's own" sentinel; the renderer
   * clamps to a minimum of 1, so map it to the renderer default (1). */
  if(b->grain_sublayer_count > 0)
    out->grainSubLayerCount = b->grain_sublayer_count;
  out->grainParticleScaleR = b->grain_particle_scale[0];
  out->grainParticleScaleG = b->grain_particle_scale[1];
  out->grainParticleScaleB = b->grain_particle_scale[2];
  out->grainParticleScaleLayer0 = b->grain_particle_scale_layer[0];
  out->grainParticleScaleLayer1 = b->grain_particle_scale_layer[1];
  out->grainParticleScaleLayer2 = b->grain_particle_scale_layer[2];
  out->grainUniformityR = b->grain_uniformity_rgb[0];
  out->grainUniformityG = b->grain_uniformity_rgb[1];
  out->grainUniformityB = b->grain_uniformity_rgb[2];
  /* The GUI and every stored preset hold these as multipliers on the stock's
   * grain density floor (the dialog tooltip says "multiplier ... Default 1"),
   * but the renderer consumes absolute densities. Passing 1.0 through as an
   * absolute floor shifts the particle model onto its clamp boundary, where
   * the shader's zero clamp rectifies the noise into bright mottling in the
   * shadows. Scale by the renderer's stock-agnostic default so the multiplier
   * means what the dialog says it means. */
  const RenderParams grainDefaults{};
  out->grainDensityMinR = b->grain_density_min_rgb[0] * grainDefaults.grainDensityMinR;
  out->grainDensityMinG = b->grain_density_min_rgb[1] * grainDefaults.grainDensityMinG;
  out->grainDensityMinB = b->grain_density_min_rgb[2] * grainDefaults.grainDensityMinB;
  /* A blur below 0 is the "the stock's own" sentinel; keep the renderer
   * default (final blur 11.8 um, dye cloud 1.0 um). */
  if(b->grain_final_blur_um > 0.0) out->grainFinalBlurUm = b->grain_final_blur_um;
  if(b->grain_dye_cloud_um > 0.0) out->grainBlurDyeCloudsUm = b->grain_dye_cloud_um;
  out->grainParticleAreaUm2 = b->grain_particle_area_um2;

  /* --- scanner ------------------------------------------------------------ */
  /* The host has no scanner on/off switch (the CPU chain always runs the
   * scanner stage), so enable it: at the host's defaults every scanner look
   * parameter is 0, so the stage is a no-op, matching the CPU. The black/white
   * correction flags and levels are passed independently of scannerEnabled.
   * The reference stores the correction levels in display units and decodes
   * them from the output transfer before use (ColorReferenceService,
   * _remove_sRGB_cctf); the dialog's defaults 0.01/0.98 are display-referred,
   * so decode them here with the sRGB inverse. Passing them raw linear put
   * the black target 13x too high (0.01 linear instead of 0.00077) and the
   * correction lifted the blacks and washed the image out. */
  out->scannerEnabled = true;
  out->scannerBlackCorrection = b->scan_black_correction != 0;
  out->scannerWhiteCorrection = b->scan_white_correction != 0;
  out->scannerBlackLevel = static_cast<float>(srgbDisplayToLinear(b->scan_black_level));
  out->scannerWhiteLevel = static_cast<float>(srgbDisplayToLinear(b->scan_white_level));
  out->scannerMtf50LpMm = static_cast<float>(b->scan_mtf50_lpmm);
  out->scannerLensBlurPx = static_cast<float>(b->scan_blur);
  out->scannerUnsharpRadiusUm = static_cast<float>(b->scan_usm_radius_um);
  out->scannerUnsharpRadiusPx = static_cast<float>(b->scan_usm_sigma);
  out->scannerUnsharpAmount = b->scan_usm_amount;
  out->glarePercent = b->glare_percent;
  out->glareRoughness = b->scan_glare_roughness;
  out->glareBlur = b->scan_glare_blur;

  /* --- effects family (E1: film gate + vignette) ---------------------------
   * Both default off, so an unedited block renders exactly as before. The
   * gate's ratio/orientation indices and the vignette's physical controls are
   * passed straight through; sf_params_validate() has already bounded them. */
  out->filmGateEnabled = b->film_gate_on != 0;
  out->filmGateRatio = b->film_gate_ratio;
  out->filmGateOrientation = b->film_gate_orientation;
  out->filmGateCornerRadius = b->film_gate_corner_radius;
  out->filmGateSoftness = b->film_gate_softness;
  out->filmGatePadding = b->film_gate_padding;
  out->filmGateBlackOutside = b->film_gate_black_outside != 0;
  out->filmGateAffectDistortion = b->film_gate_affect_distortion != 0;
  out->filmGateAffectVignette = b->film_gate_affect_vignette != 0;
  out->filmGateAffectBokeh = b->film_gate_affect_bokeh != 0;
  out->filmGateAffectComa = b->film_gate_affect_coma != 0;
  /* Zero is the legacy/default clipped state; one allows full-frame leaks. */
  out->filmGateAffectLightLeaks = b->film_gate_leaks_full_frame == 0;

  out->vignetteEnabled = b->vignette_on != 0;
  out->vignetteAmount = b->vignette_amount;
  out->vignetteRoundness = b->vignette_roundness;
  out->vignetteMidpoint = b->vignette_midpoint;
  out->vignetteSoftness = b->vignette_softness;
  out->vignetteFstop = b->vignette_fstop;
  out->vignetteFocalLength = b->vignette_focal_length;
  out->vignetteMechanical = b->vignette_mechanical;
  out->vignetteCatEye = b->vignette_cat_eye;
  out->vignetteEdgeDarkening = b->vignette_edge_darkening;

  out->lensNativeImageEnabled = b->lens_native_image_on != 0;
  out->lensNativeFrameWidthMm = b->lens_native_frame_width_mm;
  out->lensNativeFrameHeightMm = b->lens_native_frame_height_mm;
  out->lensNativeImageCircleRadiusMm = b->lens_native_image_circle_radius_mm;
  out->lensNativeImageMapping = b->lens_native_image_mapping;

  /* --- effects family (E2: lens distortion) --------------------------------
   * Defaults off, so an unedited block renders exactly as before. The warp
   * runs before the E1 pass; the model fields are passed straight through,
   * sf_params_validate() has already bounded them. */
  out->distortionEnabled = b->distortion_on != 0;
  out->distortionK1 = b->distortion_k1;
  out->distortionK2 = b->distortion_k2;
  out->distortionK3 = b->distortion_k3;
  out->distortionCx = b->distortion_cx;
  out->distortionCy = b->distortion_cy;
  out->distortionSqueeze = b->distortion_squeeze;
  out->distortionTwist = b->distortion_twist;
  out->distortionScaleX = b->distortion_scale_x;
  out->distortionScaleY = b->distortion_scale_y;
  out->distortionAx = b->distortion_ax;
  out->distortionAy = b->distortion_ay;

  /* --- effects family (E3: bokeh) ------------------------------------------
   * Defaults off, so an unedited block renders exactly as before. The defocus
   * runs after the E2 warp and before the E1 pass; the model fields are passed
   * straight through, sf_params_validate() has already bounded them. */
  out->bokehEnabled = b->bokeh_on != 0;
  out->bokehRadius = b->bokeh_radius;
  out->bokehFieldPower = b->bokeh_field_power;
  out->bokehBlades = b->bokeh_blades;
  out->bokehCurvature = b->bokeh_curvature;
  out->bokehRotation = b->bokeh_rotation;
  out->bokehCatEye = b->bokeh_cat_eye;
  out->bokehRimBias = b->bokeh_rim_bias;
  out->bokehHighlightResponse = b->bokeh_highlight_response;
  out->bokehObstruction = b->bokeh_obstruction;
  out->bokehSoftness = b->bokeh_softness;

  /* --- effects family (E4: chromatic aberration) ----------------------------
   * Defaults off, so an unedited block renders exactly as before. The pass
   * runs after the E3 bokeh defocus and before the E1 pass; the model fields
   * are passed straight through, sf_params_validate() has already bounded
   * them. */
  out->chromaticAberrationEnabled = b->chromatic_aberration_on != 0;
  out->chromaticAberrationLateralAmountR = b->chromatic_aberration_lateral_amount_r;
  out->chromaticAberrationLateralAmountB = b->chromatic_aberration_lateral_amount_b;
  out->chromaticAberrationEdgeBias = b->chromatic_aberration_edge_bias;
  out->chromaticAberrationTangential = b->chromatic_aberration_tangential;
  out->chromaticAberrationAxialAmount = b->chromatic_aberration_axial_amount;
  out->chromaticAberrationAxialRadius = b->chromatic_aberration_axial_radius;
  out->chromaticAberrationAxialFieldPower = b->chromatic_aberration_axial_field_power;
  out->chromaticAberrationPurpleFringe = b->chromatic_aberration_purple_fringe;
  out->chromaticAberrationColourBlur = b->chromatic_aberration_colour_blur;
  out->chromaticAberrationMix = b->chromatic_aberration_mix;

  /* --- effects family (E5: coma, the Seidel/Zernike engine's first member) --
   * Defaults off, so an unedited block renders exactly as before. The pass
   * runs after the E4 chromatic aberration pass and before the E1 pass; the
   * model fields are passed straight through, sf_params_validate() has already
   * bounded them. */
  out->comaEnabled = b->coma_on != 0;
  out->comaAmount = b->coma_amount;
  out->comaFieldPower = b->coma_field_power;
  out->comaOnset = b->coma_onset;
  out->comaOrientation = b->coma_orientation;
  out->comaTangentialSpread = b->coma_tangential_spread;
  out->comaRgbScale = b->coma_rgb_scale;
  out->comaSharedPupil = b->coma_shared_pupil != 0;
  out->comaRadius = b->coma_radius;
  out->comaMix = b->coma_mix;

  /* --- effects family (E6: Petzval swirl) ----------------------------------
   * Defaults off, so an unedited block renders exactly as before. The swirl
   * extends the E3 bokeh pass (it is not a new pass), so the fields are passed
   * straight through; sf_params_validate() has already bounded them. */
  out->swirlEnabled = b->swirl_on != 0;
  out->swirlStrength = b->swirl_strength;
  out->astigStrength = b->astig_strength;

  /* --- film-body effects family (F1 light leaks) ----------------------------
   * Defaults off, so an unedited block renders exactly as before. The leak
   * acts in the exposure domain, before the tone response. The fields are
   * passed straight through; sf_params_validate() has already bounded them. */
  out->filmLeaksEnabled = b->film_leaks_on != 0;
  out->filmLeakAmount = b->film_leak_amount;
  out->filmLeakType = b->film_leak_type;
  out->filmLeakSeed = b->film_leak_seed;
  out->filmLeakColorR = b->film_leak_color_r;
  out->filmLeakColorG = b->film_leak_color_g;
  out->filmLeakColorB = b->film_leak_color_b;

  /* Fields the host does not expose keep their RenderParams{} defaults:
   * renderOutput, the hdr_* family, grainAnimate, the grainSynthesis_* family.
   * The host's legacy sim-build grain scales (grain_blur, grain_granularity,
   * grain_uniformity, grain_sublayer_scale, grain_density_min, grain_dye_cloud,
   * grain_usm_*) and the host-only fields (scan_film, lut_steps, pixel_um,
   * input_profile_auto, input_custom_*, halation_sigma_max_um,
   * auto_exposure_ev) are not projected by this legacy host bridge. In
   * particular, Custom pixel_um remains host-only so existing lens presets
   * retain their committed gauge-pitch appearance. */
}
