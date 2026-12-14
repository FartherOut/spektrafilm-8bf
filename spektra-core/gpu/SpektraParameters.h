/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SpektraParameters.h — RenderParams, ImageView and the process enums the
 * Vulkan renderer consumes; the parameter bridge from the host's
 * sf_params_block targets these types. Derived from chaert-s/spektrafilm-ofx
 * (GPL-3.0-or-later), pinned at upstream/spektrafilm-ofx (86476afc).
 * THIRD-PARTY-NOTICES.md section 4.
 */
#pragma once

#include <cstdint>

namespace spektrafilm {

enum class ProcessMode : int32_t {
  PrintSimulation = 0,
  ScanNegative = 1,
  ProcessNegative = 2,
};

//Outdated
enum class RenderOutputMode : int32_t {
  FinalPreview = 0,
  FilmDensityCmy = 1,
  FilmDensityCmyWithGrain = 2,
  FilmLogRaw = 3,
  PrintLogRaw = 4,
  PrintDensityCmy = 5,
};

enum class RgbToRawMethod : int32_t {
  Hanatos2025 = 0,
  Mallett2019 = 1,
  Hanatos2026 = 2,
  Arctic2026 = 3,
};

enum class AutoExposureMethod : int32_t {
  CenterWeighted = 0,
  Median = 1,
};

enum class PushPullMode : int32_t {
  Standard = 0,
  Experimental = 1,
};

enum class PrintTimingMode : int32_t {
  FilteredEnlarger = 0,
  ApdPrinterDensity = 1,
};

enum class OutputRole : int32_t {
  DisplaySdr = 0,
  DisplayHdr = 1,
  Rcm = 2,
};

enum class HdrPreset : int32_t {
  Pq1000 = 0,
  Pq4000 = 1,
  Hlg1000 = 2,
  Custom = 3,
};

enum class HdrTransfer : int32_t {
  Pq = 0,
  Hlg = 1,
};

enum class HdrToneMapping : int32_t {
  SoftRolloff = 0,
  HardClip = 1,
};

enum class GrainModel : int32_t {
  Preview = 0,
  Production = 1,
  GrainSynthesis = 2,
};

enum class GpuRenderTilingMode : int32_t {
  LegacyFullFrame = 0,
  Tiled = 1,
};

enum class FilmFormat : int32_t {
  Standard8 = 0,
  Super8 = 1,
  Standard16 = 2,
  Super16 = 3,
  Standard35 = 4,
  Super35 = 5,
  Standard65 = 6,
  Imax70 = 7,
};

enum class DiffusionFilterFamily : int32_t {
  Glimmerglass = 0,
  BlackProMist = 1,
  ProMist = 2,
  CineBloom = 3,
};

enum class ColorSpace : int32_t {
  ArriLogC4 = 0,
  ArriLogC3Ei800 = 1,
  BmdFilmWideGamutGen5 = 2,
  DavinciIntermediateWideGamut = 3,
  RedLog3G10RedWideGamutRgb = 4,
  SonySLog3SGamut3 = 5,
  SonySLog3SGamut3Cine = 6,
  CanonLog2CinemaGamutD55 = 7,
  CanonLog3CinemaGamutD55 = 8,
  PanasonicVLogVGamut = 9,
  Aces2065_1 = 10,
  AcesCg = 11,
  AcesCct = 12,
  AcesCc = 13,
  LinearRec2020 = 14,
  LinearRec709 = 15,
  LinearP3D65 = 16,
  Srgb = 17,
  DisplayP3 = 18,
  ProPhotoRgb = 19,
  AdobeRgb1998 = 20,
  DciP3 = 21,
  P3D65Gamma22 = 22,
  P3D65Gamma26 = 23,
  Rec709Gamma22 = 24,
  Rec709Gamma24 = 25,
};

struct RenderParams {
  ProcessMode process = ProcessMode::PrintSimulation;
  bool scanNegativeInvert = false;
  RenderOutputMode renderOutput = RenderOutputMode::FinalPreview;
  RgbToRawMethod rgbToRawMethod = RgbToRawMethod::Hanatos2026;
  ColorSpace inputColorSpace = ColorSpace::ArriLogC4;
  ColorSpace outputColorSpace = ColorSpace::Rec709Gamma24;
  OutputRole outputRole = OutputRole::DisplaySdr;
  HdrPreset hdrPreset = HdrPreset::Pq1000;
  HdrTransfer hdrTransfer = HdrTransfer::Pq;
  float hdrReferenceWhiteNits = 203.0f;
  float hdrPeakNits = 1000.0f;
  float hdrExposureEv = 0.0f;
  HdrToneMapping hdrToneMapping = HdrToneMapping::HardClip;
  bool colorAdaptation = false;
  bool colorAdaptationInputCompression = true;
  bool colorAdaptationCurveSmoothing = true;
  bool colorAdaptationOutputLightnessCompression = true;
  bool colorAdaptationOutputChromaCompression = true;
  int32_t film = 2;
  int32_t paper = 3;
  PrintTimingMode printTiming = PrintTimingMode::FilteredEnlarger;

  bool cameraUvFilterEnabled = false;
  float cameraUvCutNm = 410.0f;
  bool cameraIrFilterEnabled = false;
  float cameraIrCutNm = 675.0f;

  float filmExposureEv = 0.0f;
  bool autoExposure = false;
  AutoExposureMethod autoExposureMethod = AutoExposureMethod::CenterWeighted;
  float printExposureEv = 0.0f;
  PushPullMode filmPushPullMode = PushPullMode::Standard;
  float filmPushPullStops = 0.0f;
  float printPushPullStops = 0.0f;
  float negativeBleachBypassAmount = 0.0f;
  float negativeLeucoCyanCoupling = 1.0f;
  float printBleachBypassAmount = 0.0f;
  float filmGamma = 1.0f;
  float printGamma = 1.0f;
  float printShadowShape = 0.0f;
  float printHighlightShape = 0.0f;

  float filterC = 0.0f;
  float filterMShift = 0.0f;
  float filterYShift = 0.0f;
  float enlargerScale = 1.0f;
  float enlargerOffsetXPercent = 0.0f;
  float enlargerOffsetYPercent = 0.0f;
  float preflashExposure = 0.0f;
  float preflashMFilterShift = 0.0f;
  float preflashYFilterShift = 0.0f;
  float printerLightsR = 0.0f;
  float printerLightsG = 0.0f;
  float printerLightsB = 0.0f;
  bool printerLightsGang = false;
  bool printerLightCalibration = true;

  float dirCouplersAmount = 0.0f;
  float dirCouplersDiffusionUm = 20.0f;
  float dirCouplersDiffusionTailUm = 200.0f;
  float dirCouplersDiffusionTailWeight = 0.06f;
  float dirCouplersInhibitionSameLayer = 1.0f;
  float dirCouplersInhibitionInterlayer = 1.0f;
  float dirCouplersGammaSameLayerR = 0.336f;
  float dirCouplersGammaSameLayerG = 0.319f;
  float dirCouplersGammaSameLayerB = 0.273f;
  float dirCouplersGammaRToG = 0.353f;
  float dirCouplersGammaRToB = 0.302f;
  float dirCouplersGammaGToR = 0.154f;
  float dirCouplersGammaGToB = 0.353f;
  float dirCouplersGammaBToR = 0.168f;
  float dirCouplersGammaBToG = 0.226f;

  bool grainEnabled = false;
  GrainModel grainModel = GrainModel::Preview;
  FilmFormat filmFormat = FilmFormat::Standard35;
  float grainAmount = 1.0f;
  float grainSaturation = 1.0f;
  bool grainSublayersEnabled = true;
  int32_t grainSubLayerCount = 1;
  float grainParticleAreaUm2 = 0.1f;
  float grainParticleScaleR = 1.2f;
  float grainParticleScaleG = 1.0f;
  float grainParticleScaleB = 2.5f;
  float grainParticleScaleLayer0 = 6.0f;
  float grainParticleScaleLayer1 = 1.0f;
  float grainParticleScaleLayer2 = 0.4f;
  float grainDensityMinR = 0.04f;
  float grainDensityMinG = 0.05f;
  float grainDensityMinB = 0.06f;
  float grainUniformityR = 0.99f;
  float grainUniformityG = 0.97f;
  float grainUniformityB = 0.98f;
  float grainFinalBlurUm = 11.8f;
  float grainBlurDyeCloudsUm = 1.0f;
  float grainMicroStructureScale = 0.2f;
  float grainMicroStructureSigmaNm = 30.0f;
  uint32_t grainSeed = 1;
  bool grainAnimate = false;
  float grainSynthesisSize = 1.0f;
  float grainSynthesisAmount = 1.0f;
  float grainSynthesisSharpness = 1.0f;
  float grainSynthesisQuality = 1.0f;
  int32_t grainSynthesisSamples = 128;
  float grainSynthesisMeanRadiusUm = 0.25f;
  float grainSynthesisRadiusStdDevRatio = 0.0f;
  float grainSynthesisObservationSigmaUm = 1.0f;
  float grainSynthesisCellSizeRatio = 1.0f;
  float grainSynthesisMaxRadiusQuantile = 0.999f;
  float grainSynthesisCoverageEpsilon = 0.0001f;
  int32_t grainSynthesisMaxGrainsPerCell = 32;
  float grainSynthesisRadiusScaleR = 1.2f;
  float grainSynthesisRadiusScaleG = 1.0f;
  float grainSynthesisRadiusScaleB = 2.5f;
  float grainSynthesisLayerScale0 = 6.0f;
  float grainSynthesisLayerScale1 = 1.0f;
  float grainSynthesisLayerScale2 = 0.4f;
  bool grainSynthesisLayered = true;

  bool halationEnabled = false;
  float scatterAmount = 1.0f;
  float scatterScale = 1.0f;
  float halationAmount = 1.0f;
  float halationScale = 1.0f;
  float halationStrengthR = 0.05f;
  float halationStrengthG = 0.015f;
  float halationStrengthB = 0.0f;
  float halationFirstSigmaUmR = 65.0f;
  float halationFirstSigmaUmG = 65.0f;
  float halationFirstSigmaUmB = 65.0f;
  float halationBoostEv = 0.0f;
  float halationBoostRange = 0.3f;
  float halationProtectEv = 4.0f;

  bool cameraDiffusionEnabled = false;
  DiffusionFilterFamily cameraDiffusionFamily = DiffusionFilterFamily::BlackProMist;
  float cameraDiffusionStrength = 0.5f;
  float cameraDiffusionSpatialScale = 1.0f;
  float cameraDiffusionHaloWarmth = 0.0f;
  float cameraDiffusionCoreIntensity = 1.0f;
  float cameraDiffusionCoreSize = 1.0f;
  float cameraDiffusionHaloIntensity = 1.0f;
  float cameraDiffusionHaloSize = 1.0f;
  float cameraDiffusionBloomIntensity = 1.0f;
  float cameraDiffusionBloomSize = 1.0f;

  bool printDiffusionEnabled = false;
  DiffusionFilterFamily printDiffusionFamily = DiffusionFilterFamily::BlackProMist;
  float printDiffusionStrength = 0.5f;
  float printDiffusionSpatialScale = 1.0f;
  float printDiffusionHaloWarmth = 0.0f;
  float printDiffusionCoreIntensity = 1.0f;
  float printDiffusionCoreSize = 1.0f;
  float printDiffusionHaloIntensity = 1.0f;
  float printDiffusionHaloSize = 1.0f;
  float printDiffusionBloomIntensity = 1.0f;
  float printDiffusionBloomSize = 1.0f;

  bool scannerEnabled = false;
  bool scannerWhiteCorrection = false;
  bool scannerBlackCorrection = false;
  float scannerWhiteLevel = 0.98f;
  float scannerBlackLevel = 0.01f;
  float glarePercent = 0.03f;
  float glareRoughness = 0.7f;
  float glareBlur = 0.5f;
  float scannerMtf50LpMm = 60.0f;
  float scannerUnsharpRadiusUm = 5.0f;
  float scannerUnsharpAmount = 0.7f;

  /* --- Effects family (E1: Film Gate + Vignette) --------------------------
   * Post-processing effects applied after the film simulation and before the
   * destination format convert. Both default to off, so an unedited parameter
   * set renders exactly as before. See docs/DEVELOPMENT_PLAN.md item 9. */
  bool filmGateEnabled = false;
  int32_t filmGateRatio = 0;          /* index into the ratio table (0..9) */
  int32_t filmGateOrientation = 0;    /* 0 landscape, 1 portrait */
  float filmGateCornerRadius = 0.0f;  /* 0..1, fraction of the short side */
  float filmGateSoftness = 0.0f;      /* 0..1, edge feather */
  float filmGatePadding = 0.0f;       /* fraction of the gate, shrinks it */
  bool filmGateBlackOutside = true;
  bool filmGateAffectDistortion = true;
  bool filmGateAffectVignette = true;
  bool filmGateAffectBokeh = true;
  bool filmGateAffectComa = true;

  bool vignetteEnabled = false;
  float vignetteAmount = 0.5f;        /* overall darkening strength */
  float vignetteRoundness = 1.0f;     /* superellipse roundness (1 = round) */
  float vignetteMidpoint = 0.5f;      /* 0..1, where the falloff begins */
  float vignetteSoftness = 0.5f;      /* 0..1, falloff feather */
  float vignetteFstop = 0.0f;         /* aperture f-number, natural falloff */
  float vignetteFocalLength = 0.0f;   /* mm, natural falloff */
  float vignetteMechanical = 0.0f;    /* mechanical vignetting amount */
  float vignetteCatEye = 0.0f;        /* cat's-eye amount */
  float vignetteEdgeDarkening = 0.0f; /* extra corner darkening */

  /* --- Effects family (E2: Lens Distortion) -------------------------------
   * The lens distortion warp runs after the film simulation and before the E1
   * (Film Gate + Vignette) pass: the lens precedes the gate and the vignette.
   * It is not point-wise, so it samples the destination through the distortion
   * map into a tile-local scratch buffer that a copy-back dispatch returns to
   * the destination, leaving E1 and FormatConvert untouched. Defaults to off,
   * so an unedited parameter set renders exactly as before. See
   * docs/DEVELOPMENT_PLAN.md item 9. */
  bool distortionEnabled = false;
  int32_t distortionType = 0;          /* 0 Nuke radial, 1..5 fisheye projections */
  float distortionK1 = 0.0f;           /* radial distortion 1 */
  float distortionK2 = 0.0f;           /* radial distortion 2 */
  float distortionK3 = 0.0f;           /* radial distortion 3, the r^6 term */
  float distortionCx = 0.0f;           /* distortion centre, normalised [-1, 1] */
  float distortionCy = 0.0f;
  float distortionSqueeze = 1.0f;      /* anamorphic squeeze (>= 0.001) */
  float distortionTwist = 0.0f;        /* degrees */
  float distortionScaleX = 1.0f;       /* anamorphic scale */
  float distortionScaleY = 1.0f;
  float distortionAx = 0.0f;           /* asymmetric distortion x */
  float distortionAy = 0.0f;           /* asymmetric distortion y */
  float distortionFocalLength = 0.0f;  /* mm, fisheye projection */

  /* --- Effects family (E3: Bokeh) ------------------------------------------
   * The bokeh defocus runs after the E2 (Lens Distortion) warp and before the
   * E1 (Film Gate + Vignette) pass: the lens defocus precedes the gate. It is
   * not point-wise, so it gathers each output pixel from the destination into a
   * tile-local scratch buffer that a copy-back dispatch returns to the
   * destination, leaving E1 and FormatConvert untouched. There is no depth map,
   * so the circle of confusion is a field-curvature profile driven by radial
   * distance from the frame centre. Defaults to off, so an unedited parameter
   * set renders exactly as before. See docs/DEVELOPMENT_PLAN.md item 9. */
  bool bokehEnabled = false;
  float bokehRadius = 24.0f;           /* peak defocus radius, pixels (0..128) */
  float bokehFieldPower = 2.0f;        /* radial profile exponent (0..4) */
  int32_t bokehBlades = 0;             /* 0 = circular, >= 3 = polygon */
  float bokehCurvature = 0.0f;         /* blade curvature 0..1 */
  float bokehRotation = 0.0f;          /* degrees */
  float bokehCatEye = 0.0f;            /* cat's-eye amount 0..1 */
  float bokehRimBias = 0.0f;           /* rim bias 0..1 */
  float bokehHighlightResponse = 0.0f; /* highlight response 0..1 */
  float bokehObstruction = 0.0f;       /* donut obstruction 0..1 */
  float bokehSoftness = 0.1f;          /* aperture edge softness 0..1 */

  /* --- Effects family (E4: Chromatic Aberration) ---------------------------
   * The chromatic aberration pass runs after the E3 (Bokeh) defocus and before
   * the E1 (Film Gate + Vignette) pass: the lens CA precedes the gate. It is
   * not point-wise, so it samples the destination through the CA map into a
   * tile-local scratch buffer that a copy-back dispatch returns to the
   * destination, leaving E1 and FormatConvert untouched. The model has two
   * parts: a per-channel lateral coordinate remap (lensfun TCA spirit) and a
   * per-channel axial defocus reusing the E3 Vogel-spiral gather. Defaults to
   * off, so an unedited parameter set renders exactly as before. See
   * docs/DEVELOPMENT_PLAN.md item 9. */
  bool chromaticAberrationEnabled = false;
  float chromaticAberrationLateralAmountR = 0.0f;  /* R channel radial split amount */
  float chromaticAberrationLateralAmountB = 0.0f;  /* B channel radial split amount */
  float chromaticAberrationEdgeBias = 2.0f;        /* radial profile exponent (0.5..4) */
  float chromaticAberrationTangential = 0.0f;      /* tangential shear (ACM-style) */
  float chromaticAberrationAxialAmount = 0.0f;     /* per-channel defocus difference 0..1 */
  float chromaticAberrationAxialRadius = 0.0f;     /* peak axial defocus radius, pixels (0..64) */
  float chromaticAberrationAxialFieldPower = 2.0f; /* axial radial profile exponent (0..4) */
  float chromaticAberrationPurpleFringe = 0.0f;    /* purple fringe tint 0..1 */
  float chromaticAberrationColourBlur = 0.0f;      /* colour blur amount 0..1 */
  float chromaticAberrationMix = 1.0f;             /* overall mix 0..1 */

  /* --- Effects family (E5: Coma, the Seidel/Zernike engine's first member) --
   * The coma pass runs after the E4 (Chromatic Aberration) pass and before the
   * E1 (Film Gate + Vignette) pass: the lens coma precedes the gate. It is not
   * point-wise, so it gathers each output pixel through the Seidel coma PSF
   * into a tile-local scratch buffer that a copy-back dispatch returns to the
   * destination, leaving E1 and FormatConvert untouched. The model is the
   * third-order Seidel coma: the wavefront W = C*H*(x^3 + x*y^2) on the unit
   * disc, whose transverse ray aberration TA = grad W smears a point source
   * into a comet. Rendering is a Vogel-spiral gather over the pupil, a
   * Monte-Carlo estimate of the convolution of the source with the coma PSF.
   * Defaults to off, so an unedited parameter set renders exactly as before.
   * See docs/DEVELOPMENT_PLAN.md item 9. */
  bool comaEnabled = false;
  float comaAmount = 0.0f;              /* peak coma amount 0..1 */
  float comaFieldPower = 1.0f;          /* radial profile exponent (0..4) */
  float comaOnset = 0.0f;               /* radial onset 0..1 */
  float comaOrientation = 0.0f;         /* tail rotation, degrees (-180..180) */
  float comaTangentialSpread = 1.0f;    /* TA_y scale (0..2) */
  float comaRgbScale = 0.0f;            /* chromatic difference of coma (-1..1) */
  bool comaSharedPupil = true;          /* 1 = shared Vogel offsets across channels */
  float comaRadius = 0.0f;              /* peak displacement, pixels (0..64) */
  float comaMix = 1.0f;                 /* overall mix 0..1 */

  /* --- Effects family (E6: Petzval swirl) ----------------------------------
   * The swirl is not a new pass: it extends the E3 (Bokeh) pass, rotating the
   * bokeh kernel orientation by theta(r) = k * r^2 (r the normalised field
   * position, k the rotation at the field edge in degrees). The quadratic-in-r
   * profile is the physically-grounded default, since the underlying defocus
   * sag is quadratic in r. E3 already supplies the other two Petzval
   * ingredients (field curvature via bokehFieldPower, cat's-eye via
   * bokehCatEye); E6 adds only the rotational swirl. It therefore only has an
   * effect while the bokeh pass runs. Defaults off, so an unedited parameter
   * set renders exactly as before. See docs/EFFECTS_FAMILY_REFERENCES.md. */
  bool swirlEnabled = false;
  float swirlStrength = 0.0f;           /* rotation at the field edge, degrees (-180..180) */

  /* --- Film-body effects family (F1: Light Leaks) --------------------------
   * A leak adds light through a faulty seal, a burnt cassette edge, a flash
   * at the start of the roll, a hinge-side streak or a full-frame fog wash.
   * It acts in the exposure domain, before the film's tone response: the
   * combined exposure E_total = E_scene + E_leak goes through the H&D curve,
   * so a weak leak lifts the toe gently and a strong one saturates the
   * highlights (the sensitometry basis is Hurter & Driffield; there is no
   * dedicated paper, and the model is stated plainly as such). The pass
   * runs between the exposure pass and halation / develop, on the film raw
   * buffer, in place. Defaults off, so an unedited parameter set renders
   * exactly as before. See docs/DEVELOPMENT_PLAN.md item 17. */
  bool filmLeaksEnabled = false;
  float filmLeakAmount = 0.0f;          /* leak strength 0..1 */
  int32_t filmLeakType = 0;             /* 0 veiled seal, 1 cassette burn,
                                         * 2 start-of-roll flash, 3 hinge
                                         * streak, 4 full-frame fog */
  int32_t filmLeakSeed = 1;             /* leak edge and texture seed */
  float filmLeakColorR = 1.0f;          /* leak colour, linear 0..1 */
  float filmLeakColorG = 0.85f;
  float filmLeakColorB = 0.6f;

  /* --- Film-body effects family (F2: Dust, Scratches and Hairs) -----------
   * One effect with a stage control: 0 = in-camera, the dust and hairs
   * occlude the scene light multiplicatively before development; 1 =
   * post-development, the abrasion brightens the destination additively
   * (bright = abrasion, dark = contamination, per AbsoluteDegradation,
   * arXiv 2607.02131); 2 = both. Hairs are quadratic Beziers with a
   * physical width (30..60 um through the KS-1870 scale); the optional rim
   * is the diffraction fringe a hair edge throws on the lit side. The
   * scratch width is in micrometres, mapped to pixels through the same
   * KS-1870 scale. Defaults off, so an unedited parameter set renders
   * exactly as before. */
  bool filmDustEnabled = false;
  int32_t filmDustStage = 0;            /* 0 in-camera, 1 post-dev, 2 both */
  int32_t filmDustSeed = 1;             /* particle field seed */
  float filmDustDensity = 0.0f;         /* dust particle count 0..64 */
  float filmDustSize = 0.0f;            /* dust size scale 0..1 */
  int32_t filmScratchCount = 0;         /* post-dev scratches 0..16 */
  float filmScratchWidthUm = 5.0f;      /* scratch width, micrometres */
  bool filmHairEnabled = false;
  int32_t filmHairCount = 0;            /* hairs 0..8 */
  int32_t filmHairEdge = 0;             /* 0 no rim, 1/2 rim on one side or the other */

  /* --- Film-body effects family (F3: Sprocket Holes and Film Edge) --------
   * A presentation overlay in the edge margin at the end of the chain,
   * rendering the transport features of KS-1870 135 (35 mm) still film:
   * pitch 4.750 mm, perforation 2.794 x 1.981 mm rounded rectangle with a
   * 0.51 mm corner fillet, about eight perforations spanning the 36 mm
   * frame length along each edge. The overlay assumes the canvas spans the
   * film width, as a scan with margins does; pixels inside the image area
   * are left untouched. Defaults off, so an unedited parameter set renders
   * exactly as before. */
  bool filmSprocketEnabled = false;
  float filmSprocketBaseDensity = 0.0f; /* edge margin tint 0..1 */

  GpuRenderTilingMode gpuRenderTiling = GpuRenderTilingMode::LegacyFullFrame;
};

enum ColorAdaptationFlag : uint32_t {
  kColorAdaptationInputCompression = 1u << 0u,
  kColorAdaptationCurveSmoothing = 1u << 1u,
  kColorAdaptationOutputLightnessCompression = 1u << 2u,
  kColorAdaptationOutputChromaCompression = 1u << 3u,
};

inline uint32_t colorAdaptationFlags(const RenderParams &params) {
  if (!params.colorAdaptation) {
    return 0u;
  }
  uint32_t flags = 0u;
  flags |= params.colorAdaptationInputCompression ? kColorAdaptationInputCompression : 0u;
  flags |= params.colorAdaptationCurveSmoothing ? kColorAdaptationCurveSmoothing : 0u;
  flags |= params.colorAdaptationOutputLightnessCompression ? kColorAdaptationOutputLightnessCompression : 0u;
  flags |= params.colorAdaptationOutputChromaCompression ? kColorAdaptationOutputChromaCompression : 0u;
  return flags;
}

struct ImageView {
  const void *data = nullptr;
  int32_t x1 = 0;
  int32_t y1 = 0;
  int32_t width = 0;
  int32_t height = 0;
  int32_t rowBytes = 0;
  int32_t components = 4;
  int32_t bytesPerComponent = 4;
};

struct MutableImageView {
  void *data = nullptr;
  int32_t x1 = 0;
  int32_t y1 = 0;
  int32_t width = 0;
  int32_t height = 0;
  int32_t rowBytes = 0;
  int32_t components = 4;
  int32_t bytesPerComponent = 4;
};

struct RenderWindow {
  int32_t x1 = 0;
  int32_t y1 = 0;
  int32_t x2 = 0;
  int32_t y2 = 0;
};

} // namespace spektrafilm
