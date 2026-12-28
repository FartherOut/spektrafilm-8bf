# Lens simulation: research and replan

Status: **historical research record, updated through 2026-12-25.** The legacy
lens library shipped in 0.3.0, and the lenswright JSON integration is now part
of the current tree. See `spektra-core/gpu/data/lens_profiles/README.md` for the
schema and build workflow, and `DEVELOPMENT_PLAN.md` for live future work. The
body below is retained as the research record.

## JSON-driven lenswright profiles (2026-12-25)

The lenswright integration is separate from the legacy table above: one
lenswright single-lens or family JSON record is copied into
`spektra-core/gpu/data/lens_profiles/`, and the build generates a compiled
lens/family/aperture table. Single-lens records offer exact aperture stops.
Family records offer exact focal-length variants and per-variant aperture stops,
with no interpolation or extrapolation. The lens selector provides a searchable,
manufacturer-grouped family list and separate focal-length and aperture choices.
Applying a selection uses the complete lens-effect package while leaving the film
gate and other look settings untouched. The data README records the schema,
manual copy workflow, provenance and CC BY-SA 4.0 attribution; raw traces and fit
residuals remain available in lenswright. These are bounded fits to the existing
shader models, not a new optical model or a visual-fidelity claim.

## Historical research: output-aspect lens mapping (not implemented)

> This section is retained as a research record, not a live backlog. Any future
> proposal belongs in `DEVELOPMENT_PLAN.md`.

The current native-image mapping uses a uniform native frame diagonal or
image-circle radius mapped to the output diagonal for distortion and
vignetting. That preserves circular radial geometry, but on an extreme output
such as 20:1 it does not stretch the lens field with the image. Bokeh, coma
and chromatic aberration have their own output-frame radial profiles.

For a future implementation, consider a lens-wide coordinate-mapping selector
with two choices:

- **Profile default**: retain the current legacy or native-image behaviour.
- **Output aspect**: normalise x and y independently against the current image,
  or the active film gate when its affect flag is enabled, so the lens field
  follows the output aspect without changing canvas dimensions.

The mode should be persisted in the parameter block and presets, with missing
values retaining profile default for backward compatibility. It should be
passed consistently through the host bridge, renderer, shaders and CPU warp
estimates. Existing native metadata and fitted coefficients must remain intact;
output-aspect mode should be treated as a coordinate transform of the fitted
model, not as interpolation or extrapolation of chart data.

This is an artistic canvas-fitting mode, not a physically exact simulation of
cropping a native-format photograph. A physical crop would retain the original
image-circle geometry. Local bokeh kernels should remain round unless a separate
anamorphic control is added.

No implementation is scheduled or included in the current lens-profile work.

## The ask

Replan the lens distortion section to simulate real camera lenses, both stills
and cinema lenses, vintage and new, rather than the generic barrel/pincushion
and projection types that are there today. The point is character: the
distortion, falloff and fringing of an actual lens, not a mathematical family.

## What E2 is today

`spektra-core/gpu/shaders/SpektraDistortion.comp` implements two model
families:

- **Type 0, "Nuke radial"**: the openfx-misc radial model (k1/k2 radial terms,
  decentering cx/cy, anamorphic squeeze, twist, scaleX/scaleY, asymmetric
  ax/ay), composed as `undistort(p) = c + R(twist) * S * radial(R(-twist) *
  (p - c))`.
- **Types 1 to 5**: the five lensfun fisheye projections (equisolid,
  equidistant, stereographic, orthographic, rectilinear), focal length
  normalised by the 18 mm full-frame half-width.

The GUI exposes the six types in a combo (`SF_DISTORTION_TYPE_LABELS`,
`hosts/ps8bf/src/sf_gui_imgui.cpp:498`) and the coefficients as sliders. The
model is capable (it can draw a mustache: k1 barrel with k2 of the opposite
sign, and it can decentre and squeeze), but it ships with no lens data and no
built-in presets, so in practice it is a generic warp. The neighbouring lens
passes are independent of it: E1 vignette (cos^4 plus mechanical falloff and
cat's eye), E3 bokeh (with a field-curvature profile), E4 chromatic aberration
(lateral and axial), E5 coma, E6 Petzval swirl. A real lens is a coherent
package; today the six passes only cohere if the user dials them by hand.

## What real lenses do

### Radial distortion: barrel, pincushion, mustache

Radial distortion is a polynomial in the image radius. The quadratic term
decides the sign: negative k1 bows lines outward (barrel, wide angles),
positive k1 bows them inward (pincushion, telephotos). A **mustache** (or
moustache) is the mixture: the quartic term flips the sign mid-frame, so the
centre is barrel and the edge pincushion. Higher orders (r^6, r^8) exist but
are small relative to the main barrel and pincushion terms and "do not
generally occur in practical lenses" (Wikipedia, *Distortion (optics)*, the
only source consulted for the physics; the standard references are the
Brown/Conrady papers and Hecht's chapter on aberrations). The practical model
is therefore quadratic plus quartic, with the quartic's sign and size giving
the character.

### Focal length is the driver

Wide angles barrel, telephotos pincushion, and the effect grows with focal
length and field angle. Measured examples (lensfun database, see the table
below): the Nikon AF-S DX Zoom-Nikkor 12-24 mm at 12 mm carries a strongly
negative quadratic and a strongly positive quartic (a textbook mustache); the
Zeiss Otus 85 mm carries a tiny poly3 residual (k1=0.001793); the Canon FD
50 mm is near-neutral with a mild barrel. Modern wide zooms keep large
residuals by design (they are corrected in firmware, not in glass); vintage
lenses keep theirs because nobody corrected them.

### Aperture and focus modulate, but do not drive

Distortion is weakly aperture-dependent (stopping down suppresses the
aberrations, most visibly in vintage fast lenses); the strong aperture
dependence is in vignetting and TCA, which the lensfun "pa" and "poly3"
calibrations record per aperture. Focus dependence comes from floating-element
and internal-focusing designs, where element groups move relative to each
other to hold aberration balance at each conjugate (unit-focusing designs
cannot do this). For a still-image plug-in processing a finished image, focus
dependence is not simulable per-object and is out of scope; the profile is
taken at one conjugate, which is how lensfun measures it (distance 10 m or
infinity).

### Decentering

A tilted or shifted element (vintage lens, drop, cheap repair) produces
asymmetric distortion: one side of the frame stretches differently from the
other. The Nuke radial model already carries this as cx/cy plus ax/ay; OFX's
"Decentered Vintage" preset is exactly this (3DEqualizer decentering).

### Anamorphic and the mumps

Anamorphic lenses squeeze the image horizontally (2x CinemaScope, 1.33x and
others) and the squeeze is not perfectly even across the frame or across focus
distances. Early CinemaScope lenses lost part of their squeeze at close focus,
so close-up faces near the frame edges came out too wide: the "anamorphic
mumps". Panavision's Auto Panatar fixed it and won the company its first
Academy technical award in 1958 (FilmDaft, *Anamorphic lenses*). The current
model covers the geometry (squeeze, twist, scaleX/scaleY); what is missing is
the non-uniformity that gives the mumps its character, and a library entry
that sets the whole anamorphic package (squeeze plus oval bokeh in E3 plus
horizontal flare behaviour, which is out of scope).

### Vintage families and what makes them "vintage"

- **Helios-44-2 58 mm f/2**: mild residual distortion, strong mechanical
  vignetting wide open, swirl (E6 already researches it), low contrast.
- **Petzval**: extreme field curvature and swirl (E3/E6 cover the mechanism).
- **Biotar, Tessar, Sonnar, Double-Gauss, Triotar**: each a measured data
  point below; the character is the residual distortion plus TCA plus
  vignetting, not any one of them.
- **MIR-1B 37 mm**: paired-concentric meniscus, near-zero distortion, strong
  vignetting and TCA; the anti-distortion wide angle.
- **Cooke Speed Panchro and the vintage cine look** (used in *The Witch*):
  gentle falloff, low contrast, soft edges. No lensfun data exists for cine
  lenses (the database has no cine mount); cine profiles rest on the
  documented characteristics, not measurements.

## Measured data: the lensfun database

The lensfun database (`data/db/*.xml`, CC BY-SA 3.0 per
`data/COPYING.CC_BY-SA_3.0`) carries per-lens, per-focal-length calibrations
in three models:

- **Distortion**: `poly3` (one coefficient k1), `poly5` (k1, k2), `ptlens`
  (a, b, c, the Brown/Conrady-style three-term polynomial). Focal length is an
  attribute, so zooms carry one entry per marked focal length.
- **TCA**: `poly3` (vr/vb red/blue radial scale ratios, optionally br/bb
  barrel terms) or `linear`.
- **Vignetting**: `pa` (k1, k2, k3 in r^2, per aperture, per distance).

Extracted today from `slr-ussr.xml`, `slr-pentax.xml`, `slr-canon.xml`,
`slr-nikon.xml`, `slr-zeiss.xml` (distortion and TCA only; vignetting in the
database per aperture):

| Lens | Focal | Distortion | TCA (vr / vb) |
|---|---|---|---|
| Helios-44 58 mm f/2 (KMZ, M42) | 58 | ptlens a=-0.00006 b=-0.00202 c=0.00992 | 1.0000701 / 0.9998276 |
| Zeiss Jena Biotar 58 mm f/2 | 58 | ptlens a=0.00486 b=-0.01522 c=0.01710 | 0.9999840 / 1.0000054 |
| Zeiss Jena Tessar 50 mm f/2.8 | 50 | ptlens a=-0.00106 b=-0.00203 c=0.00474 | 1.0001208 / 0.9998896 |
| Super-Takumar 50 mm f/1.4 | 50 | poly3 k1=-0.0055 | 1.0001502 / 0.9998892 |
| SMC Takumar 50 mm f/1.4 | 50 | poly3 k1=-0.00355 | 1.0004813 / 0.9992411 |
| Canon FD 50 mm f/1.4 S.S.C. | 50 | ptlens a=-0.00284 b=0.00748 c=-0.01571 | 1.0000968 / 0.9998966 |
| Industar-50-2 50 mm f/3.5 | 50 | ptlens a=-0.00315 b=0.00702 c=-0.01166 | 0.9999629 / 1.0000398 |
| MIR-1B 37 mm f/2.8 | 37 | ptlens a=-0.00258 b=0.00265 c=-0.00597 | 1.0007173 / 0.9996082 |
| Nikon AF-S DX Zoom-Nikkor 12-24 mm f/4G | 12 | ptlens a=-0.016006 b=0.024041 c=0 | (per entry) |
| Zeiss Distagon 35 mm f/2 ZF.2 | 35 | ptlens a=0.00786 b=-0.02862 c=0.01911 | 1.0001515 / 1.0001430 |
| Zeiss Planar 50 mm f/1.4 ZF.2 | 50 | ptlens a=0.002 b=-0.017 c=0.021 | 1.0002343 / 0.9997046 |
| Zeiss Otus 85 mm f/1.4 | 85 | poly3 k1=0.001793 | (none) |
| Zeiss Milvus 50 mm f/1.4 | 50 | poly3 k1=-0.002311 | 1.0001884 / 0.9997801 |

Vignetting example (Helios-44M-4 58 mm, pa model): f/2 k1=-1.5157 k2=1.4622
k3=-0.6442, falling to f/16 k1=-0.4313 k2=0.2398 k3=-0.0788. The aperture
dependence is the character: wide-open vignetting is strong and smooth,
stopping down removes it.

The database is large (hundreds of lenses per mount) and organised by mount;
it is a reference, not a dependency (the licence gate already records lensfun
as LGPL-2.1, algorithms reimplemented, nothing linked). Transcribing
individual measured coefficient sets into our own preset data, with
attribution, is the same pattern as the Arctic2026 LUT (facts and data, not
code); the share-alike question is recorded under Open questions.

## Gap analysis

What the pipeline already has: the radial model (k1/k2, mustache-capable),
decentering, anamorphic squeeze/twist, five fisheye projections, vignetting
with focal-length-driven cos^4 and mechanical falloff, TCA (E4), field
curvature (E3), coma (E5), swirl (E6).

What is missing, in order of value:

1. **Content.** No real-lens data and no built-in presets. The model is a
   blank sheet. This is the bulk of the ask.
2. **Coordination.** A lens profile should set E1, E2, E3, E4 (and E6 for the
   swirl lenses) as one package. Today each pass is independent.
3. **A third radial term.** The ptlens data has three coefficients (a, b, c)
   and our model has two (k1, k2). Adding k3 makes the radial side exactly
   compatible with the measured data; without it, profiles are fitted
   approximations.
4. **Anamorphic non-uniformity** (the mumps proper), a small shader addition
   if the library is to include early-CinemaScope character.
5. **Vignette model mismatch.** E1 is cosine-based; the measured vignetting
   data is a polynomial in r^2. Profile vignetting must be fitted to E1's
   model (evaluate the measured curve, fit mechanical falloff and corner
   darkening), documented per profile. Not a blocker; an approximation to
   record.

## Proposed replan

Three phases, each shippable and gated on its own.

### Phase A: the lens library (the core of the ask)

A built-in, named lens-profile library: a static table of profiles, each a
coherent set of E1 to E6 parameter values, each documented with its source
(measured coefficients from lensfun where they exist; documented character
elsewhere). GUI: a "Lens" combo in the lens effects group; choosing a profile
fills the sliders (the user can still tweak every control afterwards, and the
profile is just a starting point, not a mode). The existing six type options
stay, with the fisheye types kept as projections and "Nuke radial" renamed or
kept as the neutral model.

Candidate library (all data points above, plus the documented-cine ones):

| Profile | Family | Distortion source |
|---|---|---|
| Helios-44 58 mm | vintage Soviet | measured (ptlens) |
| Zeiss Biotar 58 mm | vintage Jena | measured (ptlens) |
| Zeiss Tessar 50 mm | vintage Jena | measured (ptlens) |
| Super-Takumar 50 mm | vintage Japanese | measured (poly3) |
| Canon FD 50 mm | vintage Japanese | measured (ptlens) |
| MIR-1B 37 mm | vintage Soviet, near-zero | measured (ptlens) |
| Nikon 12-24 mm at 12 mm | modern mustache zoom | measured (ptlens) |
| Zeiss Distagon 35 mm | modern wide | measured (ptlens) |
| Zeiss Otus 85 mm | modern clean tele | measured (poly3) |
| Anamorphic 2x vintage | cinema, mumps | deferred (see Decisions) |
| Anamorphic 2x corrected | cinema, post-1958 | deferred (see Decisions) |
| Vintage cine prime | cinema, Panchro-like | deferred (see Decisions) |
| Modern spherical cine | cinema, clean | deferred (see Decisions) |

The shipped v1 library is the stills rows above (nine entries); the cinema
rows are deferred per the Decisions below.

### Decisions (2026-12-14)

The user settled the four open questions:

1. **Scope: library plus the k3 term** (Phase A and B together).
2. **Placement: a combo at the top of the existing Lens distortion group.**
3. **Licence: transcribe the measured coefficient sets with attribution** in
   the references doc and `THIRD-PARTY-NOTICES.md`, the Arctic2026 precedent.
4. **Cinema is cut from v1.** The library is stills-only; the cinema profiles
   are deferred until real data turns up (lensfun covers no cine mount). The
   candidate table above keeps them marked for the record; the shipped library
   does not include them.

Profile authoring note: the lensfun coefficients describe the forward map
(ideal to distorted). The shader samples through the inverse map, so each
profile stores the *undistort* coefficients, computed offline by inverting the
forward polynomial and fitting the shader's `(1 + k1 r^2 + k2 r^4 + k3 r^6)`
form to the inverse over the frame radius. The fit is recorded per profile in
the source table's comments.

### Fitted profiles (implemented 2026-12-14)

The fit is linear least squares with no approximation in the reparametrisation.
The lensfun forward map F has a linear scale d not equal to 1 at the origin
(ptlens: F(r) ~ d·r with d = 1-a-b-c; poly3: F(r) ~ (1-k1)·r), while the
shader family is the identity at the origin, so requiring
G(s) = d·s / (1 + k1 s² + k2 s⁴ + k3 s⁶) = F⁻¹(s) over s in (0, 1] gives, with
u = s², the linear system r_ideal·(1 + k1 u + k2 u² + k3 u³) = d·s. The linear
scale d is folded into the profile's Scale X / Scale Y (the shader applies the
scale after the radial division). The forward models are taken from the
lensfun source (`libs/lensfun/lens.cpp`): poly3 r_d = r(1-k1+k1 r²), ptlens
r_d = r(a r³ + b r² + c r + 1-a-b-c), TCA per channel
r_d = r³·b + r²·c + r·v, pa illumination = 1 + k1 r² + k2 r⁴ + k3 r⁶.

| Profile | d | k1 | k2 | k3 | dist err | Vignette (A, mid, soft, mech, edge; err; aperture) | TCA lat R / B |
|---|---|---|---|---|---|---|---|
| Helios-44 58 mm | 1.006343 | +0.01486 | -0.01477 | +0.00633 | 7.8e-05 | 0.409, 0.45, 0.90, 0.6462, 1.0; 2.6e-02; f/2 | +0.000070 / -0.000172 |
| Zeiss Biotar 58 mm | 1.004166 | +0.01539 | -0.02085 | +0.00976 | 1.3e-04 | no pa data | -0.000013 / -0.000001 |
| Zeiss Tessar 50 mm | 1.000908 | +0.00563 | -0.00788 | +0.00320 | 3.9e-05 | no pa data | +0.000106 / -0.000092 |
| Super-Takumar 50 mm | 0.994530 | -0.00541 | -0.00006 | 0 | 2.9e-10 | no pa data | +0.000150 / -0.000111 |
| Canon FD 50 mm | 0.991368 | -0.01985 | +0.02024 | -0.00913 | 1.2e-04 | 0.493, 0.45, 0.90, 0.6113, 1.0; 3.2e-02; f/1.4 | +0.000073 / -0.000013 |
| MIR-1B 37 mm | 0.995013 | -0.00826 | +0.00642 | -0.00319 | 4.2e-05 | 0.477, 0.45, 0.90, 0.6287, 1.0; 3.1e-02; f/2.8 | +0.000717 / -0.000392 |
| Nikon 12-24 mm at 12 mm | 1.007921 | +0.01887 | -0.01448 | +0.00356 | 2.8e-05 | no pa data | none |
| Zeiss Distagon 35 mm | 0.995527 | +0.00646 | -0.02106 | +0.01026 | 1.3e-04 | 0.464, 0.45, 0.90, 0.7162, 1.0; 4.5e-02; f/2 | +0.000152 / +0.000143 |
| Zeiss Otus 85 mm | 1.001796 | +0.00180 | -0.00001 | 0 | 3.2e-12 | no pa data | none |

Distortion errors are in the ideal-radius units over the frame, so the worst
profile is off by 1.3e-4 of the half-diagonal: sub-pixel at any sane resolution.
The distortion coefficients are O(0.02), well inside the ±10 slider range.

Conventions recorded with the fit:

- **Vignette**: E1's base ramp, mechanical falloff and edge darkening fitted to
  the widest-aperture pa curve (roundness 1, cos⁴ natural falloff bypassed at
  its defaults). E1's three-knob weight model cannot track the pa curve exactly
  between the mid-field and the corners; the recorded errors are the sum of
  squared intensity differences over 21 samples, and the edge darkening lands
  on its 1.0 ceiling for all four lenses with pa data. Lenses without pa data
  leave the vignette fields untouched. The tabulated amounts are the display
  values: the raw fits (Helios 0.6287, Canon FD 0.7587, MIR-1B 0.7338,
  Distagon 0.7137) saturate the corner weight and put corners at 24 to 40 % of
  centre brightness, which reads crushed in the host, so every amount is scaled
  to 0.65 of its fit (decision of 2026-12-16), corners at 51 to 61 %. The
  recorded errors refer to the unscaled fits; the Joseph Petzval row is an
  artistic approximation and its amount (0.39) follows the same scale.
- **TCA**: E4's lateral model s_c(r) = 1 + amount_c·r^edgeBias with edgeBias 2
  anchors the lensfun per-channel edge scale (v + c + b) exactly; the radial
  shape difference (lensfun's cubic versus E4's quadratic) is of order 1e-5 and
  the amounts themselves are of order 1e-4, imperceptible at display scale, so
  the br/bb barrel terms are ignored. The convention is recorded in the
  references doc.
- **Swirl**: Helios-44 and Biotar enable E3 and E6 with the swirl strength at
  90 degrees of edge rotation. lensfun carries no swirl measurement; the
  strength and direction are an artistic approximation of the character,
  documented as such in the GUI tooltip and the source table. The swirl
  rotates the bokeh kernel, which a rotationally symmetric kernel cannot show,
  so both profiles also set the aperture shape the real lenses have: Helios-44
  eight blades, and a cat's-eye clip of 0.60 on both, the off-axis clipping
  that is the physical origin of the Petzval swirl.
- **Source data**: the Helios entry is the base KMZ Helios-44 58 mm f/2 (the
  ptlens coefficients in `slr-ussr.xml`), not the later -2/-4 variants.

The data is transcribed from the lensfun database under CC BY-SA 3.0 with
attribution in `THIRD-PARTY-NOTICES.md` and the references doc; the fitting
script and its output are kept out of the repository (the numbers above and in
the source table are the record).

### The Petzval profile (added 2026-12-15)

The lensfun database carries no Petzval or Lomography entry, so this profile
has no measured fit; like the Helios and Biotar swirls it is a documented
artistic approximation, anchored to two ray-trace studies of Petzval-type
designs supplied as reference material:

- The COMSOL Multiphysics case study "Petzval Lens Optimization": two cemented
  doublets plus a field flattener, f = 100 mm at about f/2.4, fields 0/6/9 deg,
  entrance pupil 41.5 mm, rms spot 155/232/207 um at best focus before the
  glass-substitution optimisation and 3.6/6.9/7.5 um after. Its field flattener
  suppresses the look at best focus, so it anchors the geometry and the cone,
  not the character. The companion tutorial page for the same lens states the
  mechanism the reference portraits show: the basic Petzval configuration
  invariably results in a concave best-focus surface, corrected only by a
  negative element near the image plane. An unflattened Petzval therefore has
  a strongly curved field, and its off-axis blur is an ellipse stretched
  tangentially: the carrier of the swirl, and the reason a rotated round
  kernel cannot show it.
- A home-made "Swirly Petzval" (f = 88.9 mm, NA 0.1786, about f/2.8, four
  elements in two cemented doublets, design tweaked for swirl) with a
  spot-size versus focus-shift analysis to 13.7 deg field: on-axis spots stay
  circular at every focus setting while off-axis spots turn into ellipses whose
  orientation rotates through focus. That is the swirl mechanism measured
  directly, and it matches the model in the references doc: r-squared
  defocus, cat's-eye clipping, rotation with field, and since 2026-12-15 the
  astigmatic tangential stretch (E6 astig) that gives the ellipse its
  tangential orientation.

The profile therefore leaves E2 at identity (the design is well corrected for
distortion), sets E3 to a strong melt (radius 48 px, softness 0.05, eight
replica blades, cat's-eye 0.85), E6 swirl at 135 deg of edge rotation with
astigmatic stretch 0.45 (tangential elongation e = 1 + astig * 8 * r^2,
area-preserving), and E1 to a progressive falloff (amount 0.60, midpoint 0.45,
softness 0.90, mechanical 0.60, edge darkening 1.0). The edge is kept crisp
and the stretch moderate because a wide feather or a strong stretch smears
the blade scallops and the cat's-eye tips into smooth dashes; the real lens
shows their jaggedness. The wide f/2.4-to-f/2.8 cone means the natural cos⁴
falloff is negligible (0.95 at 9 deg), so the mechanical clip carries the
corners, as in the reference portraits.

The same change made every profile selection rewrite each effect family in
full: a family the profile has no data for is reset to the neutral defaults, so
selecting Helios after Petzval restores 90 deg / 24 px / 0.1 softness instead of
inheriting Petzval's stronger values, and a non-swirl profile switches the
bokeh and swirl pass off.

### Phase B: model completion

- ~~Add the k3 radial term (one new effectsParams index, shader, bridge, GUI
  slider), making the radial model exactly ptlens-compatible.~~ Done 2026-12-14:
  index 88, the r^6 term inside both per-axis radial factors, exactly neutral
  at 0 (the identity render test is bit-identical), ±10 validation.
- Optional: anamorphic non-uniformity (mumps) as a squeeze-versus-radius
  term in the type-0 model.
- Keep the five fisheye projections untouched.

### Phase C: guide and tests

- `docs/USER_GUIDE.md`: the lens effects section documents the library and
  the profile/tweak workflow.
- `docs/PARAMETERS.md`: the k3 range and the profile table.
- GPU render test cases: each library profile renders a test image and the
  output is checked for the expected signature (mustache sign flip, barrel
  direction, vignetting strength); the existing distortion cases stay. The k3
  term is covered (warp-only and k3-versus-k1 distinctness cases); the
  per-profile signature cases are still open.
- Gates as always: `run.sh` plus `build-mingw.sh`, zero warnings, entry and
  imports unchanged.

## Open questions (settled 2026-12-14, see Phase A Decisions)

1. **Scope.** Settled: library plus the k3 term (Phase A and B together).
2. **The library's place.** Settled: a combo at the top of the existing lens
   effects group.
3. **Licence posture for the data.** Settled: transcribe the measured
   coefficient sets with attribution, the Arctic2026 precedent.
4. **Cine profiles without measurements.** Settled: cut from v1, stills-only
   library; cinema deferred until real data turns up.

## References

| Source | What it gave |
|---|---|
| Wikipedia, *Distortion (optics)* | radial model physics, mustache, higher orders |
| lensfun database, `data/db/slr-*.xml` (CC BY-SA 3.0) | measured distortion/TCA/vignetting coefficients (table above) |
| lensfun manual, `group__Lens.html` | model definitions (poly3, poly5, ptlens, pa, TCA) |
| FilmDaft, *Anamorphic lenses* | squeeze, mumps, Auto Panatar 1958 |
| *The Trendiest Lens in Hollywood* (YouTube transcript) | Petzval and Speed Panchro character |
| Surface & Stop, *Unit Focusing with Floating Elements* | focus-dependence mechanics |
| frameandfocal.com glossary | barrel/pincushion by focal length, ISO 17850 mention |
| OFX 0.3.12 lens presets (`docs/EFFECTS_FAMILY_FINDINGS.md`) | preset names as a design reference, not a target |
