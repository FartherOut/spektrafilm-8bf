/* SPDX-License-Identifier: GPL-3.0-or-later */
/* params.h — the .8bf's persisted parameter block.
 *
 * The block lives in the host's parameters Handle (FilterRecord::parameters)
 * so Photoshop/Affinity can remember settings between invocations and across
 * sessions. Its flat key set is the shared parameter surface; the dialog edits
 * it, and the filter loop projects it onto the Vulkan renderer's RenderParams
 * (sf_gpu_params.cpp).
 *
 * Do not add fields to the middle of the struct: bump
 * SF_PARAMS_BLOCK_VERSION instead and keep the read path compatible with
 * older blocks (init defaults for missing fields — the vertical slice just
 * resets when the version differs).
 *
 * A field that is part of a *look* must also be added to the field table in
 * preset.c (and named in its header comment if it is not): presets are written
 * field-by-field, so one left out keeps the engine default when a preset is
 * loaded.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Four-char tag: 'SFP1'. */
#define SF_PARAMS_BLOCK_MAGIC 0x31504653u
#define SF_PARAMS_BLOCK_VERSION 36

/* Highest halation ceiling the surface accepts, um. The GUI's "Sigma max um"
 * slider stops here and sf_params_validate() rejects anything above it, so the
 * two cannot drift apart: the ceiling is what bounds the halation stage's cost
 * (see SF_HALATION_FIRST_SIGMA_UM below), and 1000 um is already far
 * past any film's own first-bounce radius. */
#define SF_HALATION_SIGMA_MAX_CAP_UM 1000.0

/* The stock's own first-bounce halation radius, um. The GUI's halation cap and
 * sf_params_validate() both fall back to this when the user's "Sigma max um"
 * carries its -1 sentinel, so the two cannot drift apart. Mirrors the Vulkan
 * renderer's own default (halationFirstSigmaUmR/G/B in RenderParams). */
#define SF_HALATION_FIRST_SIGMA_UM 65.0

/* The spatial-stage radius multipliers (scatter, halation, camera and print
 * diffusion) all take this range: 0 turns the stage off, 1 is the film's own
 * scale, 4 is as wide as the surface goes. They are multipliers on a radius, so
 * an unbounded one is unbounded cost: halation's run time grows with the square
 * of the resulting sigma, and a pasted preset is not stopped by a slider. The
 * sliders stop at 4 and sf_params_validate() rejects anything outside this
 * range, so a hand-edited preset cannot ask for a blur the render cannot
 * finish. */
#define SF_BLUR_SCALE_MIN 0.0
#define SF_BLUR_SCALE_MAX 4.0

/* A blur wide enough that a preview of it stops feeling instant, in pixels.
 * The spatial stages run as a cascade of recursive Gaussian passes whose count
 * is (sigma_px / 150)^2, so cost per channel goes as the square of the width:
 * at 1200 px that is 64 passes, and halation runs three bounces of it per
 * channel while diffusion runs one per bank component. On a pane-sized preview
 * that is the point where the dialog pauses long enough to look stuck rather
 * than busy -- which is why the settings pane warns about it before you ask
 * for the update, rather than reporting a duration during it (the render runs
 * inside the frame, so nothing repaints while it does).
 *
 * Deliberately above anything a real look reaches: the widest radius any stage
 * physically models is cinebloom's bloom at 4,330 um, which is 1,083 px at a
 * 4 um pitch and so stays quiet at a normal one. */
#define SF_PREVIEW_SLOW_SIGMA_PX 1200.0

typedef struct sf_params_block
{
  uint32_t magic;           /* SF_PARAMS_BLOCK_MAGIC */
  int32_t version;          /* SF_PARAMS_BLOCK_VERSION */

  int16_t film_index;       /* index into SF_FILMS[] (stock_lists.h) */
  int16_t paper_index;      /* index into SF_PAPERS[] */
  int32_t scan_film;        /* 0 negative process, 1 scan (develop only) */
  int32_t process_mode;     /* 0 PrintSimulation, 1 ScanNegative, 2 ProcessNegative */
  int32_t scan_negative_invert; /* invert the developed negative on scan */
  int32_t camera_uv_filter_enabled;
  float camera_uv_cut_nm;
  float camera_uv_amplitude;
  int32_t camera_ir_filter_enabled;
  float camera_ir_cut_nm;
  float camera_ir_amplitude;
  double exposure_ev;       /* exposure_comp_ev */
  double print_exposure;    /* print stage exposure multiplier */
  int32_t print_auto_exposure; /* 1 = re-normalise mid-grey (subtle exposure,
                                  default); 0 = full uncompensated exposure */
  int32_t couplers_active;  /* 1 = DIR coupler diffusion on */
  double coupler_diffusion_um; /* < 0 = take the stock's own core size */
  int32_t lut_steps;        /* 0 = exact spectral; >=2 = runtime 3D tables */
  double pixel_um;          /* image pixel size on film (blur scale) */
  int32_t input_space;      /* input gamut index (sp_color.h; 0 = sRGB) */
  int32_t input_transfer;   /* sp_input_transfer_t: how samples map to linear */
  int32_t output_space;     /* legacy, unused: the render now preserves the input
                               colour space (see sf_gpu_params.cpp). Kept so old
                               parameter blocks and presets still load. */
  int32_t color_adaptation;                    /* 0 = off, 1 = on */
  int32_t color_adaptation_input_compression;  /* visible-locus-compressed Hanatos response */
  int32_t color_adaptation_curve_smoothing;    /* smooth density-curve interpolation */
  int32_t color_adaptation_output_lightness_compression;  /* OKLch output lightness knee */
  int32_t color_adaptation_output_chroma_compression;     /* OKLch output chroma compression */
  int32_t input_profile_auto; /* auto document ICC */
  int32_t input_custom_xyz_valid; /* derived from document ICC */
  double input_custom_rgb_to_xyz[9];
  double input_custom_white_xy[2];
  int32_t auto_exposure;          /* auto exposure enable */
  int32_t auto_exposure_method;    /* 0 centre weighted, 1 median */

  /* DIR coupler matrix controls (the spatial diffusion above is the caller's
   * blur; these scale/inhibit the engine's coupler matrix). Engine defaults
   * are 1.0 across the board, so a block with the defaults renders exactly as
   * before. 0 disables the effect without switching couplers off entirely. */
  double coupler_amount;               /* 0..2, OFX dirAmount */
  double coupler_inhibition_samelayer; /* 0..2, OFX dirInhibitionSameLayer */
  double coupler_inhibition_interlayer;/* 0..2, OFX dirInhibitionInterlayer */
  float dir_couplers_diffusion_tail_um;     /* long exponential-tail diffusion distance, um */
  float dir_couplers_diffusion_tail_weight; /* blend from Gaussian toward exponential-tail model */

  /* Phase 2 spatial look stages (mirror sp_chain_params_t). The on/off flags
   * default to 0 so an unedited block renders exactly the Phase-1 slice. */
  float boost_ev, boost_range, protect_ev;
  int32_t diffusion_on, diffusion_family;
  float diffusion_strength, diffusion_scale, diffusion_warmth;
  float diffusion_core_intensity, diffusion_core_size, diffusion_halo_intensity,
    diffusion_halo_size, diffusion_bloom_intensity, diffusion_bloom_size;
  int32_t halation_on;
  float scatter_amount, scatter_scale, halation_amount, halation_scale;
  int32_t grain_on;
  float grain_amount, grain_saturation, grain_blur, grain_granularity, grain_uniformity;
  int grain_seed;
  float grain_micro_structure_scale;
  float grain_micro_structure_sigma_nm;
  float grain_sublayer_scale, grain_density_min, grain_dye_cloud;
  float grain_usm_sigma, grain_usm_amount;
  /* Grain surface (OFX GrainParams): model + sub-layer split and the
   * per-channel/per-layer overrides. Every default reproduces the stock's own
   * figures, so an unedited block is a no-op. */
  int32_t grain_model;                 /* 0 = preview, 1 = production */
  int32_t grain_sublayers_enabled;     /* 0 = single layer, 1 = layered */
  int32_t grain_sublayer_count;        /* 0 = stock, else 1..8 */
  float grain_particle_scale[3];       /* per-channel particle-area scale (1 = stock) */
  float grain_particle_scale_layer[3]; /* per-layer particle-area scale (1 = stock) */
  float grain_uniformity_rgb[3];       /* per-channel uniformity scale (1 = stock) */
  float grain_density_min_rgb[3];      /* per-channel density-floor scale (1 = stock) */
  float grain_final_blur_um;           /* > 0 = absolute clump blur um; < 0 = stock */
  float grain_dye_cloud_um;            /* > 0 = absolute dye-cloud blur um; < 0 = stock */
  float grain_particle_area_um2;       /* mean silver-halide particle area before scaling, um^2 */
  int32_t print_diffusion_on, print_diffusion_family;
  float print_diffusion_strength, print_diffusion_scale, print_diffusion_warmth;
  float print_diffusion_core_intensity, print_diffusion_core_size, print_diffusion_halo_intensity,
    print_diffusion_halo_size, print_diffusion_bloom_intensity, print_diffusion_bloom_size;
  float scan_blur, scan_usm_sigma, scan_usm_amount, glare_percent,
  scan_glare_roughness, scan_glare_blur;

  /* Locked v1 scope. DIR chroma gammas are 0 = "the stock's own fitted
   * coefficients"; the print filtration trims and the preflash are neutral at
   * 0; the halation weights and per-channel first-bounce radii are -1 = "the
   * stock's own"; the scanner black/white
   * point matches the engine defaults (both corrections on, 0.01/0.98). */
  double dir_gamma_same[3];       /* same-layer R,G,B gamma */
  double dir_gamma_r_gb[2];       /* R -> G,B */
  double dir_gamma_g_rb[2];       /* G -> R,B */
  double dir_gamma_b_rg[2];       /* B -> R,G */
  double filter_m_shift, filter_y_shift, filter_c_shift;
  double preflash_exposure, preflash_m_shift, preflash_y_shift;
  double halation_strength[3];    /* per-channel return weight */
  double halation_first_sigma_um[3]; /* per-channel first-bounce radius, um;
                                        < 0 = the stock's own */
  double halation_sigma_max_um;    /* independent upper clamp on the
                                       first-sigma radii above, um;
                                       < 0 = the stock ceiling (65 um) */
  int32_t scan_black_correction, scan_white_correction;
  double scan_black_level, scan_white_level;
  double scan_mtf50_lpmm, scan_usm_radius_um;

  /* Film/print curve chemistry (OFX filmPushPullStops / filmGamma / printGamma).
   * 0/1/1 are the no-ops, so an unedited block renders the Phase-1 slice. */
  double film_push_pull_stops;    /* Standard push/pull, stops (+ = push) */
  int film_push_pull_mode;        /* 0=Standard, 1=Experimental */
  double negative_bleach_bypass_amount; /* 0..1 */
  double negative_leuco_cyan_coupling;  /* 0..2 (1 = neutral) */
  double print_bleach_bypass_amount;    /* 0..1 */
  double film_gamma;              /* film density-curve slope scale (1 = stock) */
  double print_gamma;             /* print density-curve slope scale (1 = paper) */
  double print_push_pull_stops;   /* print slope x 2^(st/4); 0 = off (OFX) */
  double print_shadow_shape;      /* print toe bias, -1..1 (0 = off) */
  double print_highlight_shape;   /* print shoulder bias, -1..1 (0 = off) */

  /* Film format (OFX filmFormat). 0 = "Custom" (manual pixel_um is host-only
   * in the legacy GPU bridge); else an index into the host-side gauge table
   * (sf_film_format_mm), from which the renderer derives the film pixel size
   * and scales the grain. */
  int32_t film_format;

  /* RGB -> film raw spectral upsampling method (sf_rgb_to_raw_method_t:
   * 0 Hanatos2025, 1 Mallett2019, 2 Hanatos2026, 3 Arctic2026, 4 Athanor2027).
   * 2 is the reference default and the engine's historical behaviour, so an unedited
   * block renders byte-identically. Persisted as the enum value, not the
   * combo index. */
  int32_t rgb_to_raw_method;

  /* Film plane enlarger (OFX enlargerScale / enlargerOffsetXPercent /
   * enlargerOffsetYPercent). Crop, scale and pan the film plane before the
   * print stage. 1.0 scale and 0.0 offset are the no-ops, so an unedited block
   * renders the Phase-1 slice. */
  float enlarger_scale;          /* 0.1..4.0, 1.0 = no scaling */
  float enlarger_offset_x_pct;   /* -50..50, 0.0 = no horizontal pan */
  float enlarger_offset_y_pct;   /* -50..50, 0.0 = no vertical pan */

  /* Auto-exposure correction: the host meters the frame before the dialog and
   * writes the EV here; the renderer adds it to the film exposure at filter
   * start. It is recomputed and overwritten every invocation, so persisting it
   * is idempotent. It occupies what was tail padding, so the block size is
   * unchanged and a block written by an older build (zeroed padding) reads as
   * "no correction". */
  double auto_exposure_ev;

  /* Effects family (E1: Film Gate + Vignette). Both default off, so an
   * unedited block renders exactly as before. The gate is a rounded-rectangle
   * mask (ratio, orientation, corner radius, softness, padding, black outside)
   * whose interior is the image area the lens effects measure from (the
   * "world"); the "affect" flags opt the distortion, vignette, bokeh and coma
   * passes out of that individually, and chromatic aberration always follows
   * the gate. The vignette is a radial falloff (superellipse roundness,
   * midpoint, softness, plus the lensfun natural-falloff and mechanical
   * cat's-eye controls). */
  int32_t film_gate_on;
  int32_t film_gate_ratio;          /* index into the ratio table (0..9) */
  int32_t film_gate_orientation;    /* 0 landscape, 1 portrait */
  float film_gate_corner_radius;    /* 0..1, fraction of the short side */
  float film_gate_softness;         /* 0..1, inward edge feather */
  float film_gate_padding;          /* fraction of the gate, shrinks it */
  int32_t film_gate_black_outside;
  int32_t film_gate_affect_distortion;
  int32_t film_gate_affect_vignette;
  int32_t film_gate_affect_bokeh;
  int32_t film_gate_affect_coma;

  int32_t vignette_on;
  float vignette_amount;        /* overall darkening strength */
  float vignette_roundness;     /* superellipse roundness (1 = round) */
  float vignette_midpoint;      /* 0..1, where the falloff begins */
  float vignette_softness;      /* 0..1, falloff feather */
  float vignette_fstop;         /* aperture f-number; tapers the pupil effects */
  float vignette_focal_length;  /* mm, natural falloff */
  float vignette_mechanical;    /* mechanical vignetting amount */
  float vignette_cat_eye;       /* cat's-eye amount */
  float vignette_edge_darkening; /* extra corner darkening */

  /* Effects family (E2: Lens Distortion). Defaults off, so an unedited block
   * renders exactly as before. The warp runs before the E1 pass (the lens
   * precedes the gate and the vignette). The model is the openfx-misc Nuke
   * radial (k1/k2/k3 + decentering cx/cy + anamorphic squeeze + twist +
   * scaleX/scaleY + asymmetric ax/ay), a real-lens distortion model only:
   * the lensfun fisheye projection types that once shared this block were
   * removed in 0.3.0. */
  int32_t distortion_on;
  float distortion_k1;              /* radial distortion 1 */
  float distortion_k2;              /* radial distortion 2 */
  float distortion_k3;              /* radial distortion 3, the r^6 term */
  float distortion_cx;              /* distortion centre, normalised [-1, 1] */
  float distortion_cy;
  float distortion_squeeze;         /* anamorphic squeeze (>= 0.001) */
  float distortion_twist;           /* degrees */
  float distortion_scale_x;         /* anamorphic scale */
  float distortion_scale_y;
  float distortion_ax;              /* asymmetric distortion x */
  float distortion_ay;              /* asymmetric distortion y */

  /* Effects family (E3: Bokeh). Defaults off, so an unedited block renders
   * exactly as before. The defocus runs after the E2 distortion warp and
   * before the E1 pass (the lens defocus precedes the gate). There is no depth
   * map, so the circle of confusion is a field-curvature profile driven by
   * radial distance from the frame centre: R = radius * r_norm^field_power.
   * The aperture is the openfx-misc DiscBlades signed-distance model. */
  int32_t bokeh_on;
  float bokeh_radius;               /* peak defocus radius, um (0..2400) */
  float bokeh_field_power;          /* radial profile exponent (0..4) */
  int32_t bokeh_blades;             /* 0 = circular, >= 3 = polygon */
  float bokeh_curvature;            /* blade curvature 0..1 */
  float bokeh_rotation;             /* degrees */
  float bokeh_cat_eye;              /* cat's-eye amount 0..1 */
  float bokeh_rim_bias;             /* rim bias 0..1 */
  float bokeh_highlight_response;   /* highlight response 0..1 */
  float bokeh_obstruction;          /* donut obstruction 0..1 */
  float bokeh_softness;             /* aperture edge softness 0..1 */

  /* Effects family (E4: Chromatic Aberration). Defaults off, so an unedited
   * block renders exactly as before. The pass runs after the E3 bokeh defocus
   * and before the E1 pass (the lens CA precedes the gate). The model has two
   * parts: a per-channel lateral coordinate remap in the lensfun TCA spirit
   * (independent R/B radial split amounts plus an optional tangential shear)
   * and a per-channel axial defocus reusing the E3 Vogel-spiral gather. */
  int32_t chromatic_aberration_on;
  float chromatic_aberration_lateral_amount_r; /* R channel radial split amount */
  float chromatic_aberration_lateral_amount_b; /* B channel radial split amount */
  float chromatic_aberration_edge_bias;        /* radial profile exponent (0.5..4) */
  float chromatic_aberration_tangential;       /* tangential shear (ACM-style) */
  float chromatic_aberration_axial_amount;     /* per-channel defocus difference 0..1 */
  float chromatic_aberration_axial_radius;     /* peak axial defocus radius, um (0..1200) */
  float chromatic_aberration_axial_field_power; /* axial radial profile exponent (0..4) */
  float chromatic_aberration_purple_fringe;    /* purple fringe tint 0..1 */
  float chromatic_aberration_colour_blur;      /* colour blur amount 0..1 */
  float chromatic_aberration_mix;              /* overall mix 0..1 */

  /* Effects family (E5: Coma, the Seidel/Zernike engine's first member).
   * Defaults off, so an unedited block renders exactly as before. The pass
   * runs after the E4 chromatic aberration pass and before the E1 pass (the
   * lens coma precedes the gate). The model is the third-order Seidel coma:
   * the wavefront W = C*H*(x^3 + x*y^2) on the unit disc, whose transverse ray
   * aberration TA = grad W smears a point source into a comet. Rendering is a
   * Vogel-spiral gather over the pupil, a Monte-Carlo estimate of the
   * convolution of the source with the coma PSF. */
  int32_t coma_on;
  float coma_amount;               /* peak coma amount 0..1 */
  float coma_field_power;          /* radial profile exponent (0..4) */
  float coma_onset;                /* radial onset 0..1 */
  float coma_orientation;          /* tail rotation, degrees (-180..180) */
  float coma_tangential_spread;    /* TA_y scale (0..2) */
  float coma_rgb_scale;            /* chromatic difference of coma (-1..1) */
  int32_t coma_shared_pupil;       /* 1 = shared Vogel offsets across channels */
  float coma_radius;               /* peak displacement, um (0..1200) */
  float coma_mix;                  /* overall mix 0..1 */

  /* Effects family (E6: Petzval swirl). Defaults off, so an unedited block
   * renders exactly as before. The swirl is not a new pass: it extends the E3
   * bokeh pass, rotating the bokeh kernel orientation by theta(r) = k * r^2
   * (r the normalised field position, k the rotation at the field edge in
   * degrees). E3 already supplies the other two Petzval ingredients (field
   * curvature via bokeh_field_power, cat's-eye via bokeh_cat_eye); E6 adds
   * only the rotational swirl, so it only has an effect while the bokeh pass
   * runs. */
  int32_t swirl_on;
  float swirl_strength;            /* rotation at the field edge, degrees (-180..180) */
  /* The astigmatic stretch completes the E6 Petzval mechanism: a concave
   * best-focus surface makes the off-axis blur an ellipse stretched
   * tangentially, which is the carrier of the swirl look in real portraits.
   * It extends the E3 bokeh pass like the swirl, so it only has an effect
   * while the bokeh pass runs. */
  float astig_strength;            /* astigmatic tangential stretch 0..1 */

  /* Film-body effects family (F1: Light Leaks). Defaults off, so an unedited
   * block renders exactly as before. The leak acts in the exposure domain,
   * before the film's tone response. */
  int32_t film_leaks_on;
  float film_leak_amount;          /* leak strength 0..1 */
  int32_t film_leak_type;          /* 0 seal veiled glow, 1 seal cassette
                                    * burn, 2 seal long fringe, 3 gate hinge
                                    * streak, 4 gate corner burn, 5 gate
                                    * start-of-roll flash, 6 roll fog */
  int32_t film_leak_seed;          /* leak edge and texture seed */
  float film_leak_color_r;         /* leak colour, linear 0..1 */
  float film_leak_color_g;
  float film_leak_color_b;

  /* Optional native-image coordinate mapping. These fields occupy the old
   * reserved tail, so the block size and version stay stable. Zero/36/24/0/0
   * is the legacy 35 mm behaviour; native profiles set the complete group. */
  int32_t lens_native_image_on;
  float lens_native_frame_width_mm;
  float lens_native_frame_height_mm;
  float lens_native_image_circle_radius_mm;
  int32_t lens_native_image_mapping; /* 0 frame, 1 image circle */
  /* Film-gate light-leak coordinate mode. Zero is the legacy/default: use the
   * gate interior as the leak world and clip to it; one allows full-frame
   * leaks. This occupies the old reserved tail, so the block size and version
   * stay stable. */
  int32_t film_gate_leaks_full_frame;
  /* pad to a fixed, stable size */
  uint8_t reserved[36];
} sf_params_block;

/* Fill *b with the shared defaults (film/paper indices resolved from
 * stock_lists.h). */
void sf_params_init(sf_params_block *b);

/* Sanity-check a block read from a handle. Returns 0 when the block is
 * usable (matching magic+version and sane indices). */
int sf_params_validate(const sf_params_block *b);

/* --- host-side gauge and sigma helpers ------------------------------------
 * The GUI and the validator need a few numbers the Vulkan renderer computes
 * internally (the film-format gauge, the diffusion family's widest Gaussian).
 * These are the host's own copies, sf_-prefixed, so the host does not depend on
 * the retired CPU engine's headers. The renderer keeps its own copies for
 * rendering; the values are identical (see the mirror comments in params.c). */

/* Number of film-format entries in the gauge table (including "Custom"). */
int sf_film_format_count(void);

/* Label for a film-format index (0..sf_film_format_count()-1). */
const char *sf_film_format_label(int index);

/* Physical long edge of a film format, in mm. 0 for "Custom" (manual pixel_um
 * is host-only in the legacy GPU bridge). */
double sf_film_format_mm(int index);

/* Pixel pitch, in um, for a film format's long edge over a document's long
 * edge in pixels. Returns 0 when format_mm is 0 ("Custom") or the long edge is
 * not positive. */
double sf_pixel_um_for_format(double format_mm, double long_edge_px);

/* The widest Gaussian either diffusion path will build for a family, in um, at
 * the family's own halo/bloom lambda and spread (times sqrt(3) for the third
 * recursive pass). family is the host's diffusion_family index (0..3), aligned
 * with the renderer's DiffusionFilterFamily enum. */
double sf_diffusion_widest_sigma_um(int family);

#ifdef __cplusplus
}
#endif