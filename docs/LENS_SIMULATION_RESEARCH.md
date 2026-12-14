# Lens simulation: research and replan

Status: **proposal, 2026-12-14.** Research record for the replan of the lens
distortion section (E2) into a real-lens simulation, with the proposed shape of
the work. Nothing here is implemented yet; the plan item is item 15 of
`docs/DEVELOPMENT_PLAN.md`.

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
| MIR-1B 37 mm f/2.8 | 37 | ptlens (two calibrations, near-neutral) | 1.0007173 / 0.9996082 |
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
| Helios-44-2 58 mm | vintage Soviet | measured (ptlens) |
| Zeiss Biotar 58 mm | vintage Jena | measured (ptlens) |
| Zeiss Tessar 50 mm | vintage Jena | measured (ptlens) |
| Super-Takumar 50 mm | vintage Japanese | measured (poly3) |
| Canon FD 50 mm | vintage Japanese | measured (ptlens) |
| MIR-1B 37 mm | vintage Soviet, near-zero | measured (ptlens) |
| Nikon 12-24 mm at 12 mm | modern mustache zoom | measured (ptlens) |
| Zeiss Distagon 35 mm | modern wide | measured (ptlens) |
| Zeiss Otus 85 mm | modern clean tele | measured (poly3) |
| Anamorphic 2x vintage | cinema, mumps | documented character |
| Anamorphic 2x corrected | cinema, post-1958 | documented character |
| Vintage cine prime | cinema, Panchro-like | documented character |
| Modern spherical cine | cinema, clean | documented character |

Twelve to fifteen entries; enough to span vintage/new, stills/cinema, and the
full distortion range from near-zero to mustache. Each profile's E1/E3/E4
values are fitted from the measured vignetting and TCA data where it exists
(E3 bokeh and E6 swirl only for the swirl lenses).

### Phase B: model completion

- Add the k3 radial term (one new effectsParams index, shader, bridge, GUI
  slider), making the radial model exactly ptlens-compatible.
- Optional: anamorphic non-uniformity (mumps) as a squeeze-versus-radius
  term in the type-0 model.
- Keep the five fisheye projections untouched.

### Phase C: guide and tests

- `docs/USER_GUIDE.md`: the lens effects section documents the library and
  the profile/tweak workflow.
- `docs/PARAMETERS.md`: the k3 range and the profile table.
- GPU render test cases: each library profile renders a test image and the
  output is checked for the expected signature (mustache sign flip, barrel
  direction, vignetting strength); the existing distortion cases stay.
- Gates as always: `run.sh` plus `build-mingw.sh`, zero warnings, entry and
  imports unchanged.

## Open questions (for the user)

1. **Scope.** Library only (Phase A, no shader change, profiles fitted to the
   current two-term model), or A plus B (k3 term, exact ptlens compatibility)?
   B is a small change and makes the data land exactly; A alone ships sooner.
2. **The library's place.** As a combo inside the existing lens effects group
   (proposed), or as its own group, or as built-in entries in the existing
   Presets group (which is user-saved JSON today)?
3. **Licence posture for the data.** The lensfun database is CC BY-SA 3.0.
   Transcribed coefficient sets with attribution in the references doc and
   `THIRD-PARTY-NOTICES.md` follow the Arctic2026 precedent (data, not code).
   Confirm this is acceptable, or restrict the library to independently
   measured/literature values.
4. **Cine profiles without measurements.** The three cinema entries rest on
   documented character, not data. Acceptable as "in the spirit of", or cut?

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
