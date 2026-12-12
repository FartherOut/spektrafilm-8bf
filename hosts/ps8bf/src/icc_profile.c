/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "icc_profile.h"

#include <math.h>
#include <string.h>

#include "sp_color.h"

static unsigned int u16(const unsigned char *p)
{
  return ((unsigned int)p[0] << 8) | p[1];
}

static unsigned int u32(const unsigned char *p)
{
  return ((unsigned int)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static int s15_16(const unsigned char *p, double *x)
{
  signed int raw = (signed int)u32(p);
  *x = (double)raw / 65536.0;
  return 1;
}

static int require_tag(const unsigned char *blob, unsigned int size, unsigned sig, unsigned *off, unsigned *sz)
{
  /* tag table: count at 128. entries: sig(4), offset(4), size(4). */
  if (size < 132) return -1;
  unsigned count = u32(blob + 128);
  if (count > 128 || (size_t)132 + (size_t)count * 12 > size) return -1;
  for (unsigned i = 0; i < count; i++)
  {
    const unsigned char *ent = blob + 132 + i * 12;
    if (u32(ent) == sig)
    {
      *off = u32(ent + 4);
      *sz = u32(ent + 6 + 2);
      /* Subtraction form so a crafted offset+size cannot wrap the unsigned sum. */
      if (*off > size || *sz > size - *off) return -1;
      return 0;
    }
  }
  return -1;
}

static int parse_xyz_tag(const unsigned char *b, unsigned size, double *XYZ)
{
  /* XYZ type: 'XYZ ' (0x58595a20). reserved 4, then 3 s15.16 (reads to +20). */
  if (size < 20) return -1;
  if (b[0] != 'X' || b[1] != 'Y' || b[2] != 'Z' || b[3] != ' ') return -1;
  s15_16(b + 8, &XYZ[0]);
  s15_16(b + 12, &XYZ[1]);
  s15_16(b + 16, &XYZ[2]);
  return 0;
}

/* ------------------------------------------------------- TRC -> transfer --
 * A TRC declares its curve in one of three shapes, and each needs a different
 * question: a single gamma value, a parametric curve whose parameters say which
 * standard curve it is, or a bare LUT that declares nothing and has to be
 * measured. All three end up snapping onto the transfer curves available. */

/* Snap a declared gamma onto the closest transfer curve available. The windows
 * are deliberately narrow: a gamma landing between them is likelier a misread
 * tag than a curve worth guessing at, and sRGB is the documented fallback.
 * 1,8 is ROMM RGB's gamma, which is why it maps to the ProPhoto curve (1,8 with
 * a linear toe) rather than to a plain gamma. */
static int trc_transfer_from_gamma(double g)
{
  if (g > 1.70 && g < 1.95) return SP_TRANSFER_PROPHOTO;
  if (g > 2.15 && g < 2.25) return (int)SP_TRANSFER_G22;
  if (g > 2.35 && g < 2.45) return (int)SP_TRANSFER_G24;
  if (g > 2.55 && g < 2.70) return (int)SP_TRANSFER_G26;
  if (g <= 1.05) return (int)SP_TRANSFER_LINEAR; /* 1,0 and anything flatter */
  return (int)SP_TRANSFER_SRGB;
}

/* A LUT TRC carries no curve, so compare the table against the plain curves and
 * keep the closest. Assuming sRGB here used to mis-linearise LUT-based gamma
 * profiles, which are common enough in practice. Sampled rather than exhaustive:
 * a few hundred points separate these curves cleanly, and this runs on every
 * render start, not just when the dialog opens. */
static int trc_transfer_from_lut(const unsigned char *tab, unsigned count)
{
  static const int cand[] = { (int)SP_TRANSFER_SRGB, (int)SP_TRANSFER_LINEAR,
                              (int)SP_TRANSFER_G22, (int)SP_TRANSFER_PROPHOTO,
                              (int)SP_TRANSFER_G24, (int)SP_TRANSFER_G26 };
  const unsigned step = (count > 256) ? count / 256 : 1;
  double best = 1e9;
  int best_i = (int)SP_TRANSFER_SRGB;
  size_t k;

  for (k = 0; k < sizeof cand / sizeof cand[0]; k++)
  {
    double err = 0.0;
    unsigned i;
    for (i = 0; i < count; i += step)
    {
      double x = (double)i / (double)(count - 1);
      double want = u16(tab + i * 2) / 65535.0;
      double got = sp_transfer_decode(cand[k], (float)x);
      double d = (want > got) ? want - got : got - want;
      if (d > err) err = d;
    }
    if (err < best) { best = err; best_i = cand[k]; }
  }
  /* Nothing close means a tone-mapped or otherwise non-standard table: stay on
   * the documented fallback rather than give a confidently wrong answer. */
  if (best > 0.02) return (int)SP_TRANSFER_SRGB;
  return best_i;
}

static int trc_transfer_from_curv(const unsigned char *tag, unsigned tsize)
{
  /* 'curv': type(4) + reserved(4) + count(4) at +8, then count u16 entries.
   * Only the single-gamma case needs the 14th byte, so the count alone is
   * readable from 12: a zero-count table is the identity curve, which is how
   * scRGB and other linear spaces declare themselves. */
  if (tsize < 12) return -1;
  if (tag[0] != 'c' || tag[1] != 'u' || tag[2] != 'r' || tag[3] != 'v') return -1;
  unsigned count = u32(tag + 8);
  if (count == 0) return (int)SP_TRANSFER_LINEAR;
  if (count == 1)
  {
    double g;
    if (tsize < 14) return -1;
    g = u16(tag + 12) / 256.0; /* single gamma, u8.8 */
    if (g <= 0.2 || g >= 5.0) return (int)SP_TRANSFER_SRGB;
    return trc_transfer_from_gamma(g);
  }
  /* The LUT is read entry by entry below, so the tag must actually hold it:
   * require_tag only guarantees the tag lies inside the blob. */
  if ((size_t)tsize < 12u + 2u * (size_t)count) return -1;
  return trc_transfer_from_lut(tag + 12, count);
}

static int trc_transfer_from_para(const unsigned char *tag, unsigned tsize)
{
  if (tsize < 16 || tag[0] != 'p' || tag[1] != 'a' || tag[2] != 'r' || tag[3] != 'a')
    return -1;
  unsigned func = u16(tag + 8);
  double g = 1.0, a = 0.0, b = 0.0, c = 0.0, d = 0.0;

  /* Gamma sits at +12 for every function type; the four parameters follow in
   * order, each type declaring one more than the last (type 0 is gamma alone,
   * 16 bytes, type 3 is the full set, 32 bytes). */
  s15_16(tag + 12, &g);
  if (func >= 1 && tsize >= 20) s15_16(tag + 16, &a);
  if (func >= 2 && tsize >= 24) s15_16(tag + 20, &b);
  if (func >= 3 && tsize >= 28) s15_16(tag + 24, &c);
  if (func >= 3 && tsize >= 32) s15_16(tag + 28, &d);
  if (g <= 0.0 || g > 10.0) return (int)SP_TRANSFER_SRGB; /* unreadable */

  /* sRGB is the commonest type-3 curve and gamma cannot identify it: it
   * declares 2,4 alongside a = 1/1,055, b = 0,055/1,055, a linear-segment slope
   * of 1/12,92 and a breakpoint at 0,04045, which together are sRGB's own
   * piecewise curve rather than a plain 2,4 gamma. ROMM RGB also ships as a
   * type-3 curve, at gamma 1,8, so returning sRGB for every type 3 - as this
   * function used to - reported ProPhoto documents as sRGB. */
  if (func == 3 &&
      fabs(a - (1.0 / 1.055)) < 2e-3 && fabs(b - (0.055 / 1.055)) < 2e-3 &&
      fabs(c - (1.0 / 12.92)) < 2e-3 && fabs(d - 0.04045) < 2e-3)
    return (int)SP_TRANSFER_SRGB;

  return trc_transfer_from_gamma(g);
}

int sf_icc_parse_profile(const void *data, int size, double matrix[9], double white_xy[2], int *transfer_index)
{
  const unsigned char *b = (const unsigned char *)data;
  if (!b || size < 132) return -1;

  unsigned declared = u32(b);
  if (declared > (unsigned)size) return -1;

  /* header: verify RGB -> XYZ. */
  if (!(b[16] == 'R' && b[17] == 'G' && b[18] == 'B' && b[19] == ' '))
    return -1;
  if (!(b[20] == 'X' && b[21] == 'Y' && b[22] == 'Z' && b[23] == ' '))
    return -1;

  unsigned offr, szr, offg, szg, offb, szb;
  if (require_tag(b, size, 0x7258595A, &offr, &szr) != 0) return -1; /* rXYZ */
  if (require_tag(b, size, 0x6758595A, &offg, &szg) != 0) return -1; /* gXYZ */
  if (require_tag(b, size, 0x6258595A, &offb, &szb) != 0) return -1; /* bXYZ */

  double r[3], g[3], bcol[3];
  if (parse_xyz_tag(b + offr, szr, r) != 0) return -1;
  if (parse_xyz_tag(b + offg, szg, g) != 0) return -1;
  if (parse_xyz_tag(b + offb, szb, bcol) != 0) return -1;

  /* matrix columns */
  matrix[0] = r[0]; matrix[1] = g[0]; matrix[2] = bcol[0];
  matrix[3] = r[1]; matrix[4] = g[1]; matrix[5] = bcol[1];
  matrix[6] = r[2]; matrix[7] = g[2]; matrix[8] = bcol[2];

  double X = r[0] + g[0] + bcol[0];
  double Y = r[1] + g[1] + bcol[1];
  double Z = r[2] + g[2] + bcol[2];
  if (Y == 0.0 || (X + Y + Z) == 0.0) return -1;
  white_xy[0] = X / (X + Y + Z);
  white_xy[1] = Y / (X + Y + Z);

  /* transfer: look for rTRC (use it for all three; profiles usually match).
     fall through to g/b if needed. */
  unsigned off, sz;
  int tr = (int)SP_TRANSFER_SRGB;
  if (require_tag(b, size, 0x72545243, &off, &sz) == 0 && sz >= 4)
  {
    if (b[off] == 'c' && b[off + 1] == 'u' && b[off + 2] == 'r' && b[off + 3] == 'v')
      tr = trc_transfer_from_curv(b + off, sz);
    else if (b[off] == 'p' && b[off + 1] == 'a' && b[off + 2] == 'r' && b[off + 3] == 'a')
      tr = trc_transfer_from_para(b + off, sz);
    else
      tr = (int)SP_TRANSFER_SRGB;
    if (tr < 0) tr = (int)SP_TRANSFER_SRGB; /* truncated tag: fall back */
  }
  if (transfer_index) *transfer_index = tr;
  return 0;
}

/* Human-readable description tag ('desc'): ICC v2 stores a textDescriptionType
 * with a counted ASCII string; ICC v4 stores a multiLocalizedUnicodeType whose
 * first record is UTF-16BE. Either way we fold to plain ASCII (non-ASCII folds
 * to '?') so the caller can show it in a Win32 ANSI dialog. */
int sf_icc_profile_name(const void *data, int size, char *out, int outlen)
{
  const unsigned char *b = (const unsigned char *)data;
  unsigned off = 0, sz = 0, i;
  int n = 0, cut = 0;

  if (!b || !out || outlen < 1 || size < 132) return -1;
  out[0] = '\0';
  if (require_tag(b, size, 0x64657363u /* 'desc' */, &off, &sz) != 0) return -1;
  /* Need the 4-byte type plus room for the type-specific prologue. The 'mluc'
   * branch needs 28 bytes; check that before it reads, below. */
  if (sz < 8 || off > (unsigned)size || (unsigned)size - off < 16) return -1;

  if (b[off] == 'd' && b[off + 1] == 'e' && b[off + 2] == 's' && b[off + 3] == 'c')
  {
    unsigned count = u32(b + off + 8);
    unsigned start = off + 12; /* off + 12 <= size is guaranteed above */
    if (count > (unsigned)size - start) count = (unsigned)size - start;
    for (i = 0; i < count; i++)
    {
      unsigned char c = b[start + i];
      if (c == 0) break;
      if (n >= outlen - 1) { cut = 1; break; }
      out[n++] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
  }
  else if (b[off] == 'm' && b[off + 1] == 'l' && b[off + 2] == 'u' && b[off + 3] == 'c')
  {
    /* multiLocalizedUnicodeType: record count, record size, then the first
       record's (language, country, length, offset) followed by UTF-16BE. */
    unsigned recs, recsz, rlen, roff, start, j;
    if ((unsigned)size - off < 28) return -1; /* prologue + first record header */
    recs = u32(b + off + 8);
    recsz = u32(b + off + 12);
    if (recs < 1 || recsz < 12) return -1;
    rlen = u32(b + off + 16 + 4);
    roff = u32(b + off + 16 + 8);
    /* roff is relative to the tag start; reject a value that would wrap. */
    if (roff > (unsigned)size - off) return -1;
    start = off + roff;
    if (rlen > (unsigned)size - start) rlen = (unsigned)size - start;
    for (j = 0; j + 1 < rlen; j += 2)
    {
      unsigned cp = ((unsigned)b[start + j] << 8) | b[start + j + 1];
      if (cp == 0) break;
      if (n >= outlen - 1) { cut = 1; break; }
      out[n++] = (cp >= 0x20 && cp < 0x7f) ? (char)cp : '?';
    }
  }
  else
  {
    return -1;
  }

  out[n] = '\0';
  /* Mark a cut. The description is the one place a profile carries a long
   * string, and a name that stops mid-word reads as though it were the whole
   * name: "WCS profile for sRG" is not a thing, and looks like our bug. */
  if (cut && outlen >= 5)
  {
    out[outlen - 4] = '.';
    out[outlen - 3] = '.';
    out[outlen - 2] = '.';
    out[outlen - 1] = '\0';
  }
  return n > 0 ? 0 : -1;
}
