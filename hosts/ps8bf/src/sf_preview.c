/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_preview.c — the parameter dialog's preview (see sf_preview.h).
 *
 * sf_gpu_preview_render_image() pushes the pane-sized 1:1 region of the user's
 * actual image (and sf_gpu_preview_render_fit() a supersampled whole-frame view)
 * through the Vulkan renderer the final render uses, so film/paper/process/
 * exposure and the spatial stages behave exactly as they will on the full frame:
 * the crop renders as the render window inside the full frame, so effects anchor
 * to the image and panning only moves the viewport.
 * Every path finishes with sf_preview_display(), which converts the
 * space-preserving (document-space) result to sRGB for the plain, unmanaged
 * preview control. No host pixels, no Win32 here (the control wiring lives in
 * the GUI layer, sf_gui_imgui.cpp).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sp_color.h"
#include "params.h"
#include "sf_gpu_render.h"
#include "sf_preview.h"

/* Pan of the 1:1 crop, as a fraction of the available slack in [-1, 1]. Set by
 * the dialog while the user drags the preview; read by sf_gpu_preview_render_image. */
static double g_pan_x;
static double g_pan_y;

void sf_preview_set_pan(double fx, double fy)
{
  if(fx < -1.0) fx = -1.0;
  if(fx > 1.0) fx = 1.0;
  if(fy < -1.0) fy = -1.0;
  if(fy > 1.0) fy = 1.0;
  g_pan_x = fx;
  g_pan_y = fy;
}

double sf_preview_pan_x(void) { return g_pan_x; }
double sf_preview_pan_y(void) { return g_pan_y; }

/* ------------------------------------------------------- display transform --
 * The chain writes space-preserving output: samples stay in the document's own
 * primaries/white/transfer. The preview is a plain Win32 bitmap that neither the
 * host nor Windows colour-manages, so present it the way a colour-managed viewer
 * would show the document:
 *
 *   document-encoded -> linear document -> XYZ (document white)
 *     -> Bradford CAT to D65 -> linear sRGB -> sRGB-encoded
 *
 * For the sRGB default this is the identity and the bytes are left untouched. */

static void mat3_mul(const double a[9], const double b[9], double o[9])
{
  double t[9];
  int r, c;
  for(r = 0; r < 3; r++)
    for(c = 0; c < 3; c++)
      t[r * 3 + c] = a[r * 3 + 0] * b[c] + a[r * 3 + 1] * b[3 + c] +
                     a[r * 3 + 2] * b[6 + c];
  memcpy(o, t, sizeof t);
}

static int mat3_inv(const double m[9], double o[9])
{
  const double a = m[0], b = m[1], c = m[2];
  const double d = m[3], e = m[4], f = m[5];
  const double g = m[6], h = m[7], i = m[8];
  const double A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
  const double det = a * A + b * B + c * C;
  const double id = 1.0 / det;
  if(det == 0.0 || !isfinite(det)) return 0;
  o[0] = A * id; o[1] = (c * h - b * i) * id; o[2] = (b * f - c * e) * id;
  o[3] = B * id; o[4] = (a * i - c * g) * id; o[5] = (c * d - a * f) * id;
  o[6] = C * id; o[7] = (b * g - a * h) * id; o[8] = (a * e - b * d) * id;
  return 1;
}

static void xy_to_xyz(const double xy[2], double xyz[3])
{
  xyz[0] = xy[0] / xy[1];
  xyz[1] = 1.0;
  xyz[2] = (1.0 - xy[0] - xy[1]) / xy[1];
}

static void mat3_mulv(const double m[9], const double v[3], double o[3])
{
  o[0] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
  o[1] = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
  o[2] = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
}

/* Bradford chromatic-adaptation matrix, src white (xy) -> dst white (xy). The
 * cone-response matrix and its inverse are the published Bradford values. */
static int bradford(const double src_xy[2], const double dst_xy[2], double o[9])
{
  static const double MB[9] = { 0.8951,  0.2664, -0.1614,
                               -0.7502,  1.7135,  0.0367,
                                0.0389, -0.0685,  1.0296 };
  static const double MBI[9] = {  0.9869929, -0.1470543, 0.1599627,
                                  0.4323053,  0.5183603, 0.0492912,
                                 -0.0085287,  0.0400428, 0.9684867 };
  double ws[3], wd[3], cs[3], cd[3], d[9], t[9];
  xy_to_xyz(src_xy, ws);
  xy_to_xyz(dst_xy, wd);
  mat3_mulv(MB, ws, cs);
  mat3_mulv(MB, wd, cd);
  if(cs[0] == 0.0 || cs[1] == 0.0 || cs[2] == 0.0) return 0;
  memset(d, 0, sizeof d);
  d[0] = cd[0] / cs[0];
  d[4] = cd[1] / cs[1];
  d[8] = cd[2] / cs[2];
  mat3_mul(MBI, d, t);  /* MB^-1 * D         */
  mat3_mul(t, MB, o);   /* MB^-1 * D * MB    */
  return 1;
}

void sf_preview_display(float *rgb, size_t npix, const sf_params_block *b)
{
  double md[9], wd[2], ms[9], ws[2], msi[9], cat[9], t[9], m[9];
  size_t i;

  if(!rgb || !b || npix == 0) return;
  /* The document is already sRGB/sRGB: the chain output is display-ready. */
  if(!b->input_custom_xyz_valid && b->input_space == 0 &&
     b->input_transfer == SP_TRANSFER_SRGB)
    return;

  if(b->input_custom_xyz_valid)
  {
    for(i = 0; i < 9; i++) md[i] = b->input_custom_rgb_to_xyz[i];
    wd[0] = b->input_custom_white_xy[0];
    wd[1] = b->input_custom_white_xy[1];
  }
  else sp_color_space_matrix(b->input_space, md, wd);

  sp_color_space_matrix(0, ms, ws); /* sRGB display space (D65) */
  if(!mat3_inv(ms, msi)) return;
  if(!bradford(wd, ws, cat)) return;
  mat3_mul(cat, md, t); /* document linear -> XYZ (D65) */
  mat3_mul(msi, t, m);  /* XYZ (D65) -> linear sRGB      */

  for(i = 0; i < npix; i++)
  {
    double lin[3], srgb[3];
    lin[0] = sp_transfer_decode(b->input_transfer, rgb[i * 3 + 0]);
    lin[1] = sp_transfer_decode(b->input_transfer, rgb[i * 3 + 1]);
    lin[2] = sp_transfer_decode(b->input_transfer, rgb[i * 3 + 2]);
    mat3_mulv(m, lin, srgb);
    rgb[i * 3 + 0] = sp_transfer_encode(SP_TRANSFER_SRGB, (float)srgb[0]);
    rgb[i * 3 + 1] = sp_transfer_encode(SP_TRANSFER_SRGB, (float)srgb[1]);
    rgb[i * 3 + 2] = sp_transfer_encode(SP_TRANSFER_SRGB, (float)srgb[2]);
  }
}

/* ------------------------------------------------------------------ helpers --
 * Shared by the GPU preview paths below: clip a 0..1 sample to a byte, and
 * box-average a packed-float image to a smaller/larger size (an exact-size
 * resample; (int64_t) index maths avoids overflow on huge sources). */

static unsigned char preview_clip8(float v)
{
  if(!(v > 0.0f)) v = 0.0f;
  if(v > 1.0f) v = 1.0f;
  return (unsigned char)(v * 255.0f + 0.5f);
}

/* Box-average src (sw x sh packed floats) into dst (dw x dh packed floats):
 * an exact-size resample. (int64_t) index maths avoids overflow on huge
 * sources. */
static void preview_box(const float *src, int sw, int sh,
                        float *dst, int dw, int dh)
{
  int x, y;
  for(y = 0; y < dh; y++)
  {
    int sy0 = (int)((int64_t)y * sh / dh);
    int sy1 = (int)((int64_t)(y + 1) * sh / dh);
    if(sy1 <= sy0) sy1 = sy0 + 1;
    if(sy1 > sh) sy1 = sh;
    for(x = 0; x < dw; x++)
    {
      int sx0 = (int)((int64_t)x * sw / dw);
      int sx1 = (int)((int64_t)(x + 1) * sw / dw);
      float r = 0.0f, g = 0.0f, b = 0.0f;
      int cnt = 0, yy, xx;
      float *d;

      if(sx1 <= sx0) sx1 = sx0 + 1;
      if(sx1 > sw) sx1 = sw;

      for(yy = sy0; yy < sy1; yy++)
        for(xx = sx0; xx < sx1; xx++)
        {
          const float *p = src + ((size_t)yy * (size_t)sw + (size_t)xx) * 3u;
          r += p[0]; g += p[1]; b += p[2];
          cnt++;
        }
      if(cnt < 1) cnt = 1;

      d = dst + ((size_t)y * (size_t)dw + (size_t)x) * 3u;
      d[0] = r / (float)cnt;
      d[1] = g / (float)cnt;
      d[2] = b / (float)cnt;
    }
  }
}

/* ------------------------------------------------------------------ GPU paths --
 * The preview paths render through the Vulkan renderer, so the preview matches
 * the final render exactly. */

/* True 1:1 GPU preview: renders the out_w x out_h region of the source at
 * native pixel scale through the Vulkan renderer. The region is centred on the
 * pan point and clamped to the source; when the image is smaller than the pane
 * the result is blitted centred with a neutral dark bar. The crop renders as
 * the render window inside the full frame, so the renderer anchors the effects
 * to the image (the source view's extent), not to the viewport: panning moves
 * the window, and the vignette, halation and grain stay put. */
unsigned char *sf_gpu_preview_render_image(const float *src, int sw, int sh,
                                           const sf_params_block *b, int out_w,
                                           int out_h, char **err)
{
  int crop_w, crop_h, cx, cy, x, y;
  float *render_buf = NULL;
  unsigned char *rgb = NULL;
  char *gpu_err = NULL;

  if(err) *err = NULL;
  if(!src || !b || sw <= 0 || sh <= 0 || out_w <= 0 || out_h <= 0) return NULL;

  /* Crop size: the pane size, clamped to the source. */
  crop_w = out_w < sw ? out_w : sw;
  crop_h = out_h < sh ? out_h : sh;

  /* Crop origin: centred on the pan point, clamped to the source. */
  cx = (int)(g_pan_x * (double)(sw - crop_w) * 0.5 + (double)(sw - crop_w) * 0.5);
  cy = (int)(g_pan_y * (double)(sh - crop_h) * 0.5 + (double)(sh - crop_h) * 0.5);
  if(cx < 0) cx = 0;
  if(cx + crop_w > sw) cx = sw - crop_w;
  if(cy < 0) cy = 0;
  if(cy + crop_h > sh) cy = sh - crop_h;

  /* Allocate the render buffer; the renderer writes the rendered crop into it.
   * The full source is passed alongside, so the renderer sees the crop as a
   * window into the frame and resolves the effects against the full frame. */
  render_buf = (float *)malloc((size_t)crop_w * (size_t)crop_h * 3u * sizeof(float));
  rgb = (unsigned char *)malloc((size_t)out_w * (size_t)out_h * 3u);
  if(!render_buf || !rgb)
  {
    free(render_buf); free(rgb);
    return NULL;
  }

  /* Render the crop window through the GPU. */
  if(sf_gpu_render_window(src, sw, sh, render_buf, crop_w, crop_h,
                          cx, cy, cx + crop_w, cy + crop_h, b) != 0)
  {
    gpu_err = (char *)sf_gpu_render_error();
    if(err)
    {
      char *m = (char *)malloc(64);
      if(m) snprintf(m, 64, "gpu preview: %s", gpu_err ? gpu_err : "render failed");
      *err = m;
    }
    free(render_buf); free(rgb);
    return NULL;
  }

  /* The chain writes space-preserving output, so the crop gets the same display
   * transform as the whole-image path: without it a non-sRGB document shows its
   * raw document-encoded bytes in the crop view while the fit view shows the
   * converted sRGB, and the two views disagree. */
  sf_preview_display(render_buf, (size_t)crop_w * (size_t)crop_h, b);

  /* Blit the rendered result into the output buffer, centred with dark bars. */
  memset(rgb, 0, (size_t)out_w * (size_t)out_h * 3u);
  {
    int ox = (out_w - crop_w) / 2;
    int oy = (out_h - crop_h) / 2;
    for(y = 0; y < crop_h; y++)
      for(x = 0; x < crop_w; x++)
      {
        const float *p = render_buf + ((size_t)y * (size_t)crop_w + (size_t)x) * 3u;
        unsigned char *d =
            rgb + ((size_t)(oy + y) * (size_t)out_w + (size_t)(ox + x)) * 3u;
        d[0] = preview_clip8(p[0]);
        d[1] = preview_clip8(p[1]);
        d[2] = preview_clip8(p[2]);
      }
  }

  free(render_buf);
  return rgb;
}

/* Whole-frame GPU preview: the entire frame, supersampled. The source is
 * box-downsampled to up to 2x the display size (never below native), pushed
 * through the Vulkan renderer, and the *rendered result* is shrunk to fit
 * out_w x out_h. */
unsigned char *sf_gpu_preview_render_fit(const float *src, int sw, int sh,
                                         const sf_params_block *b, int out_w,
                                         int out_h, char **err)
{
  int fw, fh, rw, rh, ox, oy, x, y;
  double sc, rs;
  float *small_in = NULL;
  float *small_out = NULL;
  float *fit_out = NULL;
  unsigned char *rgb = NULL;
  sf_params_block bcopy;
  char *gpu_err = NULL;

  if(err) *err = NULL;
  if(!src || !b || sw <= 0 || sh <= 0 || out_w <= 0 || out_h <= 0) return NULL;

  /* Display size: the whole frame scaled to fit the control. */
  sc = (double)out_w / (double)sw;
  if((double)out_h / (double)sh < sc) sc = (double)out_h / (double)sh;
  fw = (int)(sc * (double)sw + 0.5);
  fh = (int)(sc * (double)sh + 0.5);
  if(fw < 1) fw = 1;
  if(fw > out_w) fw = out_w;
  if(fh < 1) fh = 1;
  if(fh > out_h) fh = out_h;
  ox = (out_w - fw) / 2;
  oy = (out_h - fh) / 2;

  /* Render size: up to 2x the display size, never beyond native resolution. */
  rs = 2.0 * sc;
  if(rs > 1.0) rs = 1.0;
  rw = (int)(rs * (double)sw + 0.5);
  rh = (int)(rs * (double)sh + 0.5);
  if(rw < 1) rw = 1;
  if(rw > sw) rw = sw;
  if(rh < 1) rh = 1;
  if(rh > sh) rh = sh;

  small_in = (float *)malloc((size_t)rw * (size_t)rh * 3u * sizeof(float));
  small_out = (float *)malloc((size_t)rw * (size_t)rh * 3u * sizeof(float));
  fit_out = (float *)malloc((size_t)fw * (size_t)fh * 3u * sizeof(float));
  rgb = (unsigned char *)malloc((size_t)out_w * (size_t)out_h * 3u);
  if(!small_in || !small_out || !fit_out || !rgb)
  {
    free(small_in); free(small_out); free(fit_out); free(rgb);
    return NULL;
  }

  preview_box(src, sw, sh, small_in, rw, rh);

  /* Rendered at reduced resolution, so scale the micron pixel pitch by the same
   * factor. Spatial stages then cover proportionally more pixels here and match
   * the full-resolution render's relative look. */
  bcopy = *b;
  bcopy.pixel_um = b->pixel_um / (float)rs;

  /* Render through the GPU. */
  if(sf_gpu_render_frame(small_in, rw, rh, &bcopy) != 0)
  {
    gpu_err = (char *)sf_gpu_render_error();
    if(err)
    {
      char *m = (char *)malloc(64);
      if(m) snprintf(m, 64, "gpu preview: %s", gpu_err ? gpu_err : "render failed");
      *err = m;
    }
    free(small_in); free(small_out); free(fit_out); free(rgb);
    return NULL;
  }

  /* Copy the rendered result into small_out for the display transform. */
  memcpy(small_out, small_in, (size_t)rw * (size_t)rh * 3u * sizeof(float));
  free(small_in);

  sf_preview_display(small_out, (size_t)rw * (size_t)rh, &bcopy);

  /* Shrink the rendered result (not the source) to the display size. */
  preview_box(small_out, rw, rh, fit_out, fw, fh);
  free(small_out);

  memset(rgb, 0, (size_t)out_w * (size_t)out_h * 3u); /* dark bars */
  for(y = 0; y < fh; y++)
    for(x = 0; x < fw; x++)
    {
      const float *p = fit_out + ((size_t)y * (size_t)fw + (size_t)x) * 3u;
      unsigned char *d =
          rgb + ((size_t)(oy + y) * (size_t)out_w + (size_t)(ox + x)) * 3u;
      d[0] = preview_clip8(p[0]);
      d[1] = preview_clip8(p[1]);
      d[2] = preview_clip8(p[2]);
    }
  free(fit_out);
  return rgb;
}
