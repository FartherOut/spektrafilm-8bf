// SPDX-License-Identifier: GPL-3.0-or-later
// lens_profile_smoke.cpp - generated lens-table and lens-only apply checks.
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "lens_profiles_generated.h"

#define SF_TEST_LENS_FIELDS(X) \
  X(vignette_on) X(vignette_amount) X(vignette_roundness) \
  X(vignette_midpoint) X(vignette_softness) X(vignette_fstop) \
  X(vignette_focal_length) X(vignette_mechanical) X(vignette_cat_eye) \
  X(vignette_edge_darkening) X(distortion_on) X(distortion_k1) \
  X(distortion_k2) X(distortion_k3) X(distortion_cx) X(distortion_cy) \
  X(distortion_squeeze) X(distortion_twist) X(distortion_scale_x) \
  X(distortion_scale_y) X(distortion_ax) X(distortion_ay) X(bokeh_on) \
  X(bokeh_radius) X(bokeh_field_power) X(bokeh_blades) X(bokeh_curvature) \
  X(bokeh_rotation) X(bokeh_cat_eye) X(bokeh_rim_bias) \
  X(bokeh_highlight_response) X(bokeh_obstruction) X(bokeh_softness) \
  X(chromatic_aberration_on) X(chromatic_aberration_lateral_amount_r) \
  X(chromatic_aberration_lateral_amount_b) X(chromatic_aberration_edge_bias) \
  X(chromatic_aberration_tangential) X(chromatic_aberration_axial_amount) \
  X(chromatic_aberration_axial_radius) X(chromatic_aberration_axial_field_power) \
  X(chromatic_aberration_purple_fringe) X(chromatic_aberration_colour_blur) \
  X(chromatic_aberration_mix) X(coma_on) X(coma_amount) X(coma_field_power) \
  X(coma_onset) X(coma_orientation) X(coma_tangential_spread) \
  X(coma_rgb_scale) X(coma_shared_pupil) X(coma_radius) X(coma_mix) \
  X(swirl_on) X(swirl_strength) X(astig_strength) \
  X(lens_native_image_on) X(lens_native_frame_width_mm) \
  X(lens_native_frame_height_mm) X(lens_native_image_circle_radius_mm) \
  X(lens_native_image_mapping)

static int failures = 0;

#define CHECK(condition) \
  do { \
    if(!(condition)) { \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while(0)

/* True for bytes belonging to a field owned by a lens profile. Everything
 * else, including padding and the camera-body film gate, must stay identical. */
static int is_lens_byte(size_t offset)
{
#define X(field) \
  if(offset >= offsetof(sf_params_block, field) && \
     offset < offsetof(sf_params_block, field) + \
                  sizeof(((sf_params_block *)0)->field)) \
    return 1;
  SF_TEST_LENS_FIELDS(X)
#undef X
  return 0;
}

static void check_non_lens_bytes(const sf_params_block &before,
                                 const sf_params_block &after)
{
  const unsigned char *a = reinterpret_cast<const unsigned char *>(&before);
  const unsigned char *b = reinterpret_cast<const unsigned char *>(&after);
  for(size_t i = 0; i < sizeof before; ++i)
    if(!is_lens_byte(i) && a[i] != b[i])
    {
      std::fprintf(stderr, "FAIL: non-lens byte %zu changed\n", i);
      ++failures;
      return;
    }
}

static void check_applied_values(const sf_params_block &block,
                                 const sf_lens_profile_values &expected)
{
  CHECK(block.vignette_amount == expected.vignette_amount);
  CHECK(block.distortion_k1 == expected.distortion_k1);
  CHECK(block.bokeh_radius == expected.bokeh_radius);
  CHECK(block.chromatic_aberration_mix == expected.chromatic_aberration_mix);
}

static void check_applied_native(const sf_params_block &block,
                                 const sf_lens_profile_variant &expected)
{
  CHECK(block.lens_native_image_on == expected.lens_native_image_on);
  CHECK(block.lens_native_frame_width_mm == expected.lens_native_frame_width_mm);
  CHECK(block.lens_native_frame_height_mm == expected.lens_native_frame_height_mm);
  CHECK(block.lens_native_image_circle_radius_mm ==
        expected.lens_native_image_circle_radius_mm);
  CHECK(block.lens_native_image_mapping == expected.lens_native_image_mapping);
}

int main()
{
  if(SF_LENSWRIGHT_PROFILE_COUNT == 0) return 0;

  int profile_index = -1;
  for(int i = 0; i < SF_LENSWRIGHT_PROFILE_COUNT; ++i)
  {
    const sf_lens_profile_entry *entry = &SF_LENSWRIGHT_PROFILES[i];
    CHECK(entry->label != NULL);
    CHECK(entry->manufacturer != NULL);
    CHECK(entry->manufacturer[0] != '\0');
    CHECK(entry->focal_labels != NULL);
    CHECK(entry->variant_count > 0);
    CHECK(std::strcmp(SF_LENSWRIGHT_PROFILE_LABELS[i], entry->label) == 0);
    for(int variant = 0; variant < entry->variant_count; ++variant)
    {
      const sf_lens_profile_variant *selected = &entry->variants[variant];
      CHECK(selected->label != NULL);
      CHECK(selected->aperture_count > 0);
      CHECK(selected->apertures != NULL);
      CHECK(selected->aperture_labels != NULL);
      if(selected->focal_length_mm > 0.0f)
        CHECK(std::strcmp(selected->label, entry->focal_labels[variant]) == 0);
      else
        CHECK(selected->label[0] == '\0');
      for(int aperture = 0; aperture < selected->aperture_count; ++aperture)
      {
        CHECK(selected->aperture_labels[aperture] != NULL);
        CHECK(std::isfinite(selected->apertures[aperture].fstop));
        CHECK(selected->apertures[aperture].fstop > 0.0f);
      }
    }
    if(profile_index < 0 && entry->variants[0].aperture_count > 0)
      profile_index = i;
  }
  CHECK(profile_index >= 0);
  if(profile_index < 0) return 1;

  const sf_lens_profile_entry *entry = &SF_LENSWRIGHT_PROFILES[profile_index];
  int variant = 0;
  int aperture = 0;

  sf_params_block block;
  std::memset(&block, 0, sizeof block);
  block.film_index = 17;
  block.paper_index = 23;
  block.exposure_ev = 1.25;
  block.print_exposure = 0.75;
  block.grain_on = 1;
  block.grain_amount = 0.75f;
  block.film_gate_on = 1;
  block.film_gate_ratio = 4;
  block.film_gate_orientation = 1;
  block.film_gate_corner_radius = 0.25f;
  block.film_gate_black_outside = 0;
  block.film_gate_affect_distortion = 0;
  block.film_leaks_on = 1;
  block.scan_mtf50_lpmm = 12.5f;
  block.lens_native_image_on = 1;
  block.lens_native_frame_width_mm = 1.0f;
  block.lens_native_frame_height_mm = 1.0f;
  block.lens_native_image_circle_radius_mm = 1.0f;
  block.lens_native_image_mapping = 1;
  const sf_params_block original = block;

  CHECK(sf_apply_lenswright_profile(&block, profile_index, variant, aperture) == 1);
  check_applied_values(block, entry->variants[variant].apertures[aperture].values);
  check_applied_native(block, entry->variants[variant]);
  check_non_lens_bytes(original, block);

  if(entry->variants[variant].aperture_count > 1)
  {
    const sf_params_block before = block;
    aperture = 1;
    CHECK(sf_apply_lenswright_profile(&block, profile_index, variant, aperture) == 1);
    check_applied_values(block, entry->variants[variant].apertures[aperture].values);
    check_applied_native(block, entry->variants[variant]);
    check_non_lens_bytes(before, block);
  }

  if(entry->variant_count > 1)
  {
    const sf_params_block before = block;
    variant = 1;
    aperture = 0;
    CHECK(sf_apply_lenswright_profile(&block, profile_index, variant, aperture) == 1);
    check_applied_values(block, entry->variants[variant].apertures[aperture].values);
    check_applied_native(block, entry->variants[variant]);
    check_non_lens_bytes(before, block);
  }

  const sf_params_block valid = block;
  CHECK(sf_apply_lenswright_profile(
            &block, profile_index, variant,
            entry->variants[variant].aperture_count) == 0);
  CHECK(std::memcmp(&valid, &block, sizeof block) == 0);
  CHECK(sf_apply_lenswright_profile(&block, profile_index, entry->variant_count, 0) == 0);
  CHECK(std::memcmp(&valid, &block, sizeof block) == 0);
  CHECK(sf_apply_lenswright_profile(&block, profile_index, -1, 0) == 0);
  CHECK(std::memcmp(&valid, &block, sizeof block) == 0);
  CHECK(sf_apply_lenswright_profile(&block, profile_index, variant, -1) == 0);
  CHECK(std::memcmp(&valid, &block, sizeof block) == 0);
  CHECK(sf_apply_lenswright_profile(&block, SF_LENSWRIGHT_PROFILE_COUNT, 0, 0) == 0);
  CHECK(std::memcmp(&valid, &block, sizeof block) == 0);

  if(failures) return 1;
  std::puts("lens profile smoke test passed");
  return 0;
}
