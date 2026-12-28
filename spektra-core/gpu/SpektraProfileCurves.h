/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SpektraProfileCurves.h — the ProfileCurveSet data structure and the film /
 * paper count constants the renderer's CPU-side LUT preparation uses. Derived
 * from chaert-s/spektrafilm-ofx (GPL-3.0-or-later), pinned at
 * upstream/spektrafilm-ofx (86476afc). THIRD-PARTY-NOTICES.md section 4.
 */
#pragma once

#include <cstdint>

#if __has_include("SpektraGeneratedProfileCounts.h")
#  include "SpektraGeneratedProfileCounts.h"
#endif

namespace spektrafilm {

constexpr uint32_t kSpektraColorSpaceCount = 26u;
constexpr uint32_t kSpektraColorTransferLutSize = 4096u;
constexpr uint32_t kSpektraOutputGamutCompressionStride = 18u;
constexpr uint32_t kSpektraOutputGamutCompressionElementCount =
  kSpektraColorSpaceCount * kSpektraOutputGamutCompressionStride;

#ifndef SPEKTRA_GENERATED_PROFILE_COUNTS
/* Fallback for consumers that do not generate the profile tables. The normal
 * build includes SpektraGeneratedProfileCounts.h above. These values describe
 * the vendored alphabetical stock list; keep them aligned when profiles change. */
constexpr uint32_t kSpektraFilmCount = 20u;
constexpr uint32_t kSpektraPaperCount = 8u;
constexpr int32_t kSpektraDefaultFilmIndex = 10;
constexpr int32_t kSpektraDefaultPaperIndex = 5;
#endif

struct ProfileCurveSet {
  const char *stock = nullptr;
  const char *name = nullptr;
  const char *type = nullptr;
  const char *referenceIlluminant = nullptr;
  uint32_t wavelengthCount = 0;
  uint32_t exposureCount = 0;
  const float *wavelengths = nullptr;
  const float *logSensitivity = nullptr;
  const float *bandpassHanatos2025 = nullptr;
  const float *hanatos2026WindowParams = nullptr;
  const float *referenceIlluminantSpectrum = nullptr;
  const float *inputToReferenceXyz = nullptr;
  const float *inputToSrgb = nullptr;
  const float *mallettBasisIlluminant = nullptr;
  float mallettRawMidgrayGreen = 1.0f;
  const float *logExposure = nullptr;
  const float *densityCurves = nullptr;
  const float *channelDensity = nullptr;
  const float *baseDensity = nullptr;
  const float *densityCurveMinimum = nullptr;
  const float *densityCurveLayers = nullptr;
  const float *densityCurveLayerMaxima = nullptr;
  const float *halationStrength = nullptr;
  const float *halationFirstSigmaUm = nullptr;
  const float *dirGammaSameLayerRgb = nullptr;
  const float *dirGammaRToGb = nullptr;
  const float *dirGammaGToRb = nullptr;
  const float *dirGammaBToRg = nullptr;
  const float *scanIlluminant = nullptr;
  const float *scanToOutputRgb = nullptr;
  /* Monochrome stock: the grain synthesiser shares one seed across R, G and B
   * so silver grain stays neutral; halation strengths and DIR couplers are
   * emitted neutral/zero by the generator. */
  bool monochrome = false;
};

struct HanatosSpectraLutInfo {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t wavelengthCount = 0;
  uint32_t elementCount = 0;
};

const ProfileCurveSet *filmProfileCurves(int32_t index);
const ProfileCurveSet *paperProfileCurves(int32_t index);
const HanatosSpectraLutInfo &hanatosSpectraLutInfo();
const float *inputMeterXyzMatrices();
/* D65-referred input projection matrices (26 color spaces x 9 floats), used by
 * the Arctic2026 and Athanor2027 reflectance methods whose LUTs are recovered
 * under D65. */
const float *d65InputToReferenceXyz();
/* D65 scene-white chromaticity (2 floats: x, y), used by the shared D65
 * reflectance midgray normalisation to sample the LUT at the scene-white TC. */
const float *d65WhiteXy();
const uint32_t *colorTransferKinds();
const float *colorTransferParams();
const char *colorSpaceLabel(int32_t index);
const float *colorDecodeLuts();
const float *colorEncodeLuts();
const float *standardObserverCmfs();
const float *thKg3Illuminant();
const float *customEnlargerFilters();
const float *neutralPrintFilters();
float colorDecodeLutMin();
float colorDecodeLutMax();
float colorEncodeLutMin();
float colorEncodeLutMax();

} // namespace spektrafilm
