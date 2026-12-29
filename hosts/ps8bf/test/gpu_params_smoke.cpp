// SPDX-License-Identifier: GPL-3.0-or-later
// gpu_params_smoke.cpp - host parameter-block to renderer parameter checks.
#include <cmath>
#include <cstdio>

#include "sf_gpu_params.h"

static int failures = 0;

#define CHECK(condition) \
  do { \
    if(!(condition)) { \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while(0)

int main()
{
  /* Factory bokeh values are neutral and match the renderer's own defaults. */
  sf_params_block factory;
  sf_params_init(&factory);
  CHECK(factory.bokeh_on == 0);
  CHECK(factory.bokeh_radius == 100.0);
  CHECK(factory.bokeh_field_power == 1.0f);
  CHECK(factory.bokeh_blades == 0);
  CHECK(factory.bokeh_curvature == 0.0f);
  CHECK(factory.bokeh_rotation == 0.0f);
  CHECK(factory.bokeh_cat_eye == 0.0f);
  CHECK(factory.bokeh_rim_bias == 0.0f);
  CHECK(factory.bokeh_highlight_response == 0.0f);
  CHECK(factory.bokeh_obstruction == 0.0f);
  CHECK(factory.bokeh_softness == 0.1f);

  spektrafilm::RenderParams factory_params;
  CHECK(factory_params.bokehRadius == 100.0f);
  CHECK(factory_params.bokehFieldPower == 1.0f);
  sf_gpu_params_from_block(&factory, &factory_params);
  CHECK(factory_params.bokehRadius == 100.0f);
  CHECK(factory_params.bokehFieldPower == 1.0f);

  sf_params_block block = {};
  block.film_index = 0;
  block.paper_index = 0;
  block.input_space = 0;
  block.input_transfer = 0;
  block.enlarger_scale = 1.0;

  spektrafilm::RenderParams params;

  /* This is the default Custom 4 um and Petzval 871.2 um case. The host-only
   * pixel_um field must not silently change the renderer's gauge pitch: that
   * projection makes the established lens preset far too strong. */
  block.film_format = 0;
  block.pixel_um = 4.0;
  block.bokeh_radius = 871.2;
  sf_gpu_params_from_block(&block, &params);
  CHECK(params.filmPixelSizeUm == 0.0f);
  CHECK(params.filmFormat == spektrafilm::FilmFormat::Standard35);
  CHECK(params.bokehRadius == 871.2f);

  block.pixel_um = 17.5;
  sf_gpu_params_from_block(&block, &params);
  CHECK(params.filmPixelSizeUm == 0.0f);

  /* Zero and negative host pitches also retain the gauge-derived path. */
  block.pixel_um = 0.0;
  sf_gpu_params_from_block(&block, &params);
  CHECK(params.filmPixelSizeUm == 0.0f);
  block.pixel_um = -4.0;
  sf_gpu_params_from_block(&block, &params);
  CHECK(params.filmPixelSizeUm == 0.0f);

  /* Every non-Custom host format maps to the corresponding renderer gauge and
   * never lets the Custom pixel_um field override that gauge. */
  for(int format = 1; format <= 8; ++format)
  {
    block.film_format = format;
    block.pixel_um = 4.0 + format;
    sf_gpu_params_from_block(&block, &params);
    CHECK(params.filmPixelSizeUm == 0.0f);
    CHECK(static_cast<int>(params.filmFormat) == format - 1);
  }

  if(failures != 0)
    return 1;
  std::puts("GPU parameter projection and neutral bokeh defaults OK");
  return 0;
}
