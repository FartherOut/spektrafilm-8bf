# Effects family — open-source references and optical research

Status: **historical research, updated through 2026-12-13.** The still-image
Effects family shipped in 0.3.0. This document records the optical references,
licence gate and implementation decisions. Current behaviour is described in
`USER_GUIDE.md` and `ARCHITECTURE.md`; the body below is retained as the research
record. The mirror target, the OFX 0.3.12 parameter schema, is in
`docs/EFFECTS_FAMILY_FINDINGS.md`.

The Effects family source is not available anywhere public (see
`docs/EFFECTS_FAMILY_FINDINGS.md`). Everything below is an independent
reimplementation guide: we study the algorithms and the published optics, then
write our own GPU compute in `spektra-core/gpu/`. We do not link or vendor any
of the code below except where a licence explicitly allows it and a re-verification
has been done first.

## Reference mapping

The still-image subset of the OFX Effects family, mapped to the best
GPL-compatible open-source reference for each group.

### Lens Distortion (~30 params)

| Reference | Licence | What it gives |
|---|---|---|
| openfx-misc `Distortion/` (`DistortionModel.cpp/.h`, `Distortion.cpp`) | GPL-2.0-or-later | A model library: Nuke radial + anamorphic, Pixel Farm barrel, and 3DEqualizer models including equisolid-angle fisheye, decentering, anamorphic twist/scale. Maps almost one-to-one onto the OFX presets. |
| lensfun (`lfDistortionModel` + manual) | LGPL-2.1 | The canonical projection formulae: equisolid `r = 2f·sin(θ/2)`, equidistant `r = fθ`, stereographic `r = 2f·tan(θ/2)`, orthographic `r = f·sin(θ)`, rectilinear `r = f·tan(θ)`. The five fisheye presets are exactly these. lensfun simulates distortions as well as correcting them. |
| purzos-ofx `fisheye/fisheye.cpp` | MIT | A minimal barrel/pincushion coordinate remap (sample coordinate pushed by a factor growing with the square of normalised radius, bilinear sample). A sanity-check reference for the simplest case. |

Mapping notes: "Vintage Moustache" is a higher-order radial model (barrel and
pincushion combined, covered by the openfx-misc/Nuke radial model). "Decentered
Vintage" maps to the 3DEqualizer decentering model. "Anamorphic Mumps" is the
anamorphic twist/scale model.

**E2 implementation (complete).** The pass lives in
`spektra-core/gpu/shaders/SpektraDistortion.comp` and runs before the E1 gate
and vignette, since the lens precedes the gate. Each output pixel samples the
input at `undistort(output_position)`, the closed-form output-to-source map the
reference plug-in uses for its "Distort" direction (`Distortion.cpp`,
`eDirectionDistort`), so no Newton iteration is needed; the inverse `distort`
would need iteration and is not used. The Nuke radial model composes as
`undistort(p) = c + R(twist)·S·radial(R(−twist)·(p − c))` with `c = (cx, cy)`,
`S = diag(scaleX, scaleY)`, twist in degrees, and the radial factor
`radial(q) = (q.x/krx, q.y/kry)` over `r2 = q.x² + q.y²`,
`poly = k1·r2 + k2·r2² + k3·r2³`, `kry = nonZero(1 + poly + ay·q.x²)` and
`krx = nonZero(1 + (poly + ax·q.y²)/squeeze)`, matching `undistort_nuke`
in the reference. The `nonZero` domain guard replaces any denominator whose
magnitude is below `1e-8` by `±1e-8`, so a vanishing radial factor or a zero
squeeze never yields a NaN. The Nuke radial model is the only one in the
pass: the five lensfun fisheye projections that shared this pass in 0.2.x
were removed in 0.3.0, the effect simulating measured lenses rather than
projection warps. (The lensfun formulae above remain in the reference table
as the source of the profile fits, not as run-time code.)

**Lens-profile library (implemented 2026-12-14, plan item 15).** A "Lens
profile" combo at the top of the Lens distortion group loads nine measured
stills lenses from the lensfun database (CC BY-SA 3.0; attribution in
`THIRD-PARTY-NOTICES.md` §13). The lensfun coefficients are the forward map
(ideal to distorted) and its ptlens/poly3 forms carry a linear scale at the
origin that the shader's identity-at-origin radial family cannot represent,
so each profile stores undistort coefficients fitted by exact linear least
squares to the `1 + k1 r² + k2 r⁴ + k3 r⁶` undistort family, with the origin
scale folded into Scale X / Scale Y; the k3 term (effectsParams index 73)
completes the fit and is exactly neutral at 0. The vignetting is the
widest-aperture pa curve fitted to E1's three-knob weight model (lenses
without pa data leave the vignette untouched), and the lateral CA anchors
the lensfun per-channel edge scale in E4: `s_c(r) = 1 + amount_c·r^edgeBias`
with `edgeBias = 2` and `amount_c = (v + c + b) − 1`, which matches the
lensfun TCA scale `r·v + r²·c + r³·b` at the edge exactly; the radial shape
difference and the br/bb terms are of order 1e-5 and 1e-4 respectively and
are ignored. Helios-44 and Biotar additionally enable E3 and E6 with a
documented artistic swirl strength (lensfun carries no swirl measurement).
Fitting method, per-profile numbers and conventions:
`docs/LENS_SIMULATION_RESEARCH.md`.

### Vignette (~30 params)

| Reference | Licence | What it gives |
|---|---|---|
| darktable `src/iop/vignette.c` | GPL-3.0 | The full model, fetched and read. Superellipse distance `cplen = (|x|^exp1 + |y|^exp1)^exp2` with `exp1 = 2/shape`, `exp2 = shape/2` (shape 0 = rectangle, 1 = circle, 2 = diamond); cosine falloff `0.5 - cos(π·w)/2`; brightness and saturation coupling; optional dithering. Covers shape roundness, edge darkening and colour shading directly. |
| lensfun physical vignetting (`ApplyColorModification`) | LGPL-2.1 | The "natural falloff" model driven by focal length (the cos^4 law). This is what the OFX tooltip "Lens focal length used by the physical natural-falloff model" points at. |
| LensStyle cat-eye aperture (see below) | CC BY 4.0 | The elliptical clip formula for mechanical (pupil) vignetting, shared with the bokeh cat's-eye control. |
| Photivra/engine `pupil-vignetting.ts` | Apache-2.0 (concept only) | Cat's-eye bokeh from mechanical vignetting. Concept reference, not a dependency (see Decisions). |

The F-stop taper (wired 2026-12-15): the cos^4 natural falloff is geometric
and aperture-independent, so the f-number does not enter it. The
aperture-dependent part is the pupil excess (mechanical clip and cat's-eye),
which the measured lensfun data shows fading as the lens is stopped down.
The model takes the entrance-cone diameter `D = f/N` mm in the 36 x 24 mm
world and scales both excess terms by `clamp(D / 21.65, 0, 1)`, the cone
against the frame half-diagonal: full excess wide open (a cone at least as
wide as the half-diagonal), tapering towards the geometric baseline as the
cone narrows. This is a first-principles ratio, not a per-lens barrel
measurement; either the focal length or the f-stop at 0 bypasses the taper.

### Bokeh (~45 params)

| Reference | Licence | What it gives |
|---|---|---|
| opendefocus (`bokeh-creator`, `circle-of-confusion`, core) | EUPL-1.2 | "Lens-accurate defocus for images and VFX, rendered on the GPU." Rust + WGSL, FFT convolution, a circle-of-confusion crate for depth-driven blur, and an OFX plugin. The most advanced open bokeh system, and GPU-native like our renderer. Algorithm reference; re-verify before vendoring any code. |
| openfx-misc `DiscBlades/DiscBlades.cpp` | GPL-2.0-or-later | Generates the aperture shape: disc or polygon with curved blades, with blade count, curvature and rotation. Maps to blades / curvature / rotation. |
| openfx-misc `ConvolveCImg` / `ZDefocusCImg` | GPL-2.0-or-later | FFT convolution with an aperture kernel "for bokeh effects", and depth-dependent defocus with a custom bokeh kernel. |
| LensStyle unified optical forward model (see below) | CC BY 4.0 | Analytical aperture functions (circular, polygonal, donut, cat-eye), the defocus PSF, the diffraction PSF (starburst), and the spatially-varying defocus render. A clean, citable reference for the bokeh kernel machinery. |
| Photivra/engine, hyperframes | Apache-2.0 (concept only / dropped) | Cat's-eye clipping. Concept references only (see Decisions). |

Rim bias and highlight response are radial intensity weighting on the bokeh
kernel; the DiscBlades and opendefocus kernel generators are the place to add
that. The LensStyle diffraction PSF gives the starburst effect, which pairs with
the OFX highlight-response control.

**E3 implementation (complete).** The pass lives in
`spektra-core/gpu/shaders/SpektraBokeh.comp` and runs after the E2 distortion
warp and before the E1 gate/vignette, since the lens defocus precedes the gate.
It is not point-wise, so it reads `destination` into a tile-local `bokehScratch`
that a copy-back dispatch returns to `destination`, the same scratch pattern as
E2. There is no depth map, so the circle of confusion is a field-curvature
profile driven by radial distance from the frame centre:
`R(p) = radius * r_norm^fieldPower`, with `r_norm` the distance from the centre
normalised to the half-diagonal, giving the sharp-centre / dissolving-corners
look. The opendefocus `circle-of-confusion` thin-lens formula
`CoC = ((focal_distance - distance) * f^2) / (f_stop * distance *
(focal_distance - f))` is the depth-driven reference; with no depth map the
radial profile stands in for it, exactly as the opendefocus "direct map" mode
does without camera data. Each output pixel gathers a fixed number of
Vogel-spiral samples over the disc of radius `R` (the spiral's
`r = R*sqrt((i+0.5)/N)` keeps the cost independent of the radius) and weights
each by the aperture shape, a rim bias and a highlight response, then normalises
by the weight sum: the LensStyle energy-conserving `B = A / sum A`. The aperture
is the openfx-misc DiscBlades signed-distance model: `d = radius - r` for a disc,
blended with the polygon edge-line distance
`dline = radius*cos(pi/blades) - r*cos(phi - pi/blades)` (phi the angle within
the blade sector after subtracting the rotation) via
`d = (1-curvature)*dline + curvature*d` when `blades >= 3 && curvature < 1`,
with a soft edge. A LensStyle donut obstruction (`r1 = mu*r2`) removes the
kernel centre, and a cat's-eye elliptical clip (offset radially, compressed
laterally, scaling with the pixel's off-axis distance) shapes off-axis bokeh,
sharing the LensStyle elliptical-aperture formula with the E1 vignette's
mechanical clip. The LensStyle diffraction starburst (`|F{A}|^2`, an FFT of the
aperture) is deferred; the highlight response is an independent luminance-weighted
kernel weight rather than a diffraction trigger.

### Coma (~35 params)

| Reference | Licence | What it gives |
|---|---|---|
| stosifian/Aberrations | none (approach only) | An interactive GUI visualising first-order aberrations via a Zernike expansion (defocus, astigmatism, coma, spherical). The coma terms (Z2^-2, Z2^2) are exactly the "transverse coma" the OFX tooltip describes. MATLAB, last touched 2020. No licence, so no code copying; the approach is the value. |
| Published Seidel/Zernike optics | public-domain science | Transverse coma is a third-order Seidel aberration; the comet-shaped PSF and its inverse-square scaling are standard. |

This is the weakest area for direct code. The Zernike/Seidel optics is published
science, so reimplementing the approach is clean, but there is no drop-in
open-source coma shader. Expect a first-principles build here.

**E5 implementation (complete).** The pass lives in
`spektra-core/gpu/shaders/SpektraComa.comp` and runs after the E4 chromatic
aberration and before the E1 gate/vignette, since the lens coma precedes the
gate. It is not point-wise, so it reads `destination` into a tile-local
`comaScratch` that a copy-back dispatch returns to `destination`, the same
scratch pattern as E2, E3 and E4. The model is the third-order Seidel coma built
from first principles: the coma wavefront `W = C*H*(x^3 + x*y^2)` on the
unit-disc pupil (x, y), whose transverse ray aberration is the wavefront gradient
`TA = C*H*(3x^2 + y^2, 2xy)`, peaking at `3*C*H` on the pupil rim along the x
axis. The coma point-spread function is the pushforward of the uniform pupil
measure under TA, so rendering is a Vogel-spiral gather `output(q) = mean_i
source(q - TA(x_i, y_i))` over the unit disc, a Monte-Carlo estimate of the
convolution of the source with the coma PSF; the comet shape (dense head at the
source, sparse tail flaring radially outward) emerges automatically. The pupil x
axis aligns with the radial direction from the frame centre (plus the orientation
control), so the tail points radially outward by default. The field profile `H =
t^fieldPower`, with `t = clamp((rNorm - onset) / (1 - onset), 0, 1)`, grows the
coma with the distance from the centre (fieldPower = 1 is the physical
linear-in-H law). The tangential spread scales the TA_y component; the RGB scale
gives each channel its own coma coefficient (the chromatic difference of coma),
normalised by `maxK = 1 + 0.5*|rgbScale|`. The coma coefficient `C = D /
(maxComaTa(spread) * maxK)` divides by the worst-case |TA| for the given spread,
so the peak displacement is exactly `D = amount * radius * H` for every spread
and the gather can never push past the tile overlap the radius ceiling reserves.
The parameter set (10 fields: on, amount, fieldPower, onset, orientation,
tangentialSpread, rgbScale, sharedPupil, radius, mix) extends the `effectsParams`
float buffer (indices 54..63); the gather radius (ceiling 64 px, E4-consistent)
joins `estimateVulkanTileOverlap` as a spatial radius. Alpha is unmodified
(sampled at the pixel's own position). The gate-affect flag anchors the coma
profile to the gate interior (the gate is the world); see Film Gate below.

### Chromatic Aberration (~40 params)

| Reference | Licence | What it gives |
|---|---|---|
| lensfun `lfTCAModel` | LGPL-2.1 | The canonical lateral (transverse) CA model with radial and tangential components. Maps to "lateral radial/tangential R/B shifts". |
| darktable `src/iop/cacorrect.c` + `cacorrectrgb.c` | GPL-3.0 | The CA shift model (per-channel radial shift, the `CAshift[dir][c]` machinery). Same math as the OFX lateral shift, sign-flipped (they correct, we simulate). `cacorrectrgb` is the display-referred RGB CA correction. |
| purzos-ofx CA plugin | MIT | Radial RGB fringing as a self-contained coordinate remap. A reference for the fringing look. |

Axial (longitudinal) CA, i.e. "axial colour blur" and "RGB defocus", is different
focal planes per channel. No direct reference; it is the lateral shift combined
with the per-channel defocus machinery from the bokeh section.

**E4 implementation (complete).** The pass lives in
`spektra-core/gpu/shaders/SpektraChromaticAberration.comp` and runs after the E3
bokeh defocus and before the E1 gate/vignette, since the lens CA precedes the
gate. It is not point-wise, so it reads `destination` into a tile-local
`chromaticAberrationScratch` that a copy-back dispatch returns to `destination`,
the same scratch pattern as E2 and E3. The model has two parts, both in the
lensfun TCA spirit. *Lateral CA* is a per-channel coordinate remap:
`p_c = centre + (p - centre) * s_c(r)`, where `s_c(r) = 1 + amount_c *
r^edgeBias` and `r` is the distance from the centre normalised to the
half-diagonal (the same normalisation E2 and E3 use). The `amount_c` for R and B
are independent, so the split can be asymmetric (matching the lensfun LINEAR/
POLY3 kr/kb and vr/vb parameters), G stays at 1.0, and an optional tangential
term adds the ACM-style `2*(a4*y + a5*x)` shear as a displacement perpendicular
to the radial direction. *Axial CA* is a per-channel defocus that reuses the E3
Vogel-spiral gather: each channel gathers with its own radius
`R_c = axialRadius * r^axialFieldPower` scaled by a per-channel factor
(`1 ± axialAmount/2`), so the channels come to focus at slightly different field
positions and produce the purple-fringe / colour-blur look. The two parts
compose: the lateral remap picks the sample position, the axial gather blurs
around it. The lensfun POLY3 and full ACM models are reference-only; the
implemented form is the closed-form radial scale plus tangential shear, which
covers the visible behaviour without the iterative raw-sensel correction
darktable uses. Purple fringe is a magenta tint that grows with the off-axis
distance, and colour blur is a cheap desaturation towards the luminance, a
stand-in for the chroma blur of a strongly defocused channel.

### Film Gate (13 params)

This is a rounded-rectangle mask, not optics. No external reference needed;
darktable `borders.c` / `crop.c` are adequate references for the mask and
soft-edge maths. The gate interior is the reference "world" for the lens
effects and, with *Follow film gate* on, for light leaks: "Affect
Distortion/Vignette/Bokeh/Coma" makes each of those passes measure its radial
geometry from the gate (centred and scaled to it), and the vignette is
additionally clipped to the gate region; chromatic aberration has no flag and
always follows the gate. The renderer publishes the gate rect at buffer indices
74..76 for the lens passes and F1 to anchor to.

#### Aspect-ratio set (decided 2026-12-10)

The OFX plug-in's own ratio options were never published and the compiled
bundles are gone, so this set is ours to design. It covers the common stills
formats, the common cinema formats and the Cinerama niche, de-duplicated so
that formats sharing a ratio appear once under the most common name. Super 35
and VistaVision were dropped: Super 35 has no single ratio (native about 4:3,
released anywhere from 1.85 to 2.39) and VistaVision's native 1.5:1 duplicates
35mm (135). "Smilebox" is not a film format but a digital bow applied to Cinerama
releases to fake the curved screen, so it has no place here.

A single orientation toggle (landscape / portrait) flips whichever ratio is
selected; square formats are unaffected by it.

| Entry | Ratio | Frame | Shares the ratio with |
|---|---|---|---|
| Original | none | the input frame, untouched | |
| 35mm (135) | 3:2 | 24 x 36 mm | 6x9 (56 x 84 mm) |
| Square (126) | 1:1 | 28 x 28 mm | 6x6 (56 x 56 mm) |
| 4x5 | 5:4 | 102 x 127 mm | 6x7 (56 x 70 mm), 8x10 (203 x 254 mm) |
| Academy | 1.37:1 | 21.95 x 16 mm (35 mm 4-perf) | |
| 1.85:1 | 1.85:1 | American wide, spherical | |
| Anamorphic (2.39:1) | 2.39:1 | modern anamorphic | classic CinemaScope was 2.35:1 |
| 70mm (2.20:1) | 2.20:1 | 70 mm 5-perf ("epic") | |
| IMAX | 1.43:1 | 70 mm 15-perf | |
| Cinerama | 2.59:1 | three-strip 35 mm | Cinemiracle (1958) |

Ten entries including Original. The orientation toggle is a separate control,
not part of the ratio list. Formats deliberately left out of this common set
(available later if wanted): half-frame 135 (4:3), 110 (about 4:3), 6x4.5
(about 1.35:1), 5x7 (7:5), 11x14 (about 14:11), Super 16 (1.66:1), Univisium
(2:1), Ultra Panavision 70 (2.76:1), 6x12 (about 2.1:1) and 6x17 (3:1).

## Licence gate

| Reference | Licence | GPL-3.0 compatible? |
|---|---|---|
| darktable | GPL-3.0 | Yes |
| openfx-misc | GPL-2.0-or-later | Yes |
| lensfun | LGPL-2.1 | Yes (we reimplement algorithms, not link) |
| purzos-ofx | MIT | Yes |
| opendefocus | EUPL-1.2 | Yes, one-way (the EUPL appendix lists GPL-3.0 as compatible). Fine as an algorithm reference; re-verify before vendoring any code. |
| LensStyle paper (arXiv 2609.04939) | CC BY 4.0 | Yes. The forward model is standard optics; the neural network is not of interest. |
| Liu et al. 2016 star-effect paper (Computers & Graphics 61) | consulted only (no code or text reproduced) | Yes. A pointer for a future starburst phase, identified via LensStyle's references. No code or text is reproduced; the diffraction optics is standard physical science. |
| Photivra/engine | Apache-2.0 | Yes, but concept reference only (see Decisions). |
| stosifian/Aberrations | none | No code copying. The Zernike/Seidel optics is published science, so reimplementing the approach is clean. |
| Mitsuba 3 | BSD-3-Clause | Compatible, but skipped (see Decisions). |
| hyperframes | Apache-2.0 | Compatible, but dropped (see Decisions). |

## Decisions (2026-12-10)

- **Mitsuba 3: skip.** BSD-3-Clause, so the licence is fine, but the mismatch is
  architectural. Mitsuba is a 3D research renderer (path tracing plus inverse
  rendering); its camera and lens models exist to ray-trace 3D scenes. Our plug-in
  processes existing flat 2D images. Its aperture and DOF machinery is not
  extractable for 2D post-processing, and opendefocus already covers the
  "lens-accurate 2D defocus" niche far better while being GPU-native like our
  renderer.
- **Photivra/engine: concept reference only.** Apache-2.0, compatible. A
  TypeScript engine for "camera optics, exposure, focus, motion, sensor sampling,
  diffraction, and digital imaging science." Very new (September 2026) and
  unproven, and TypeScript does not fit our C++/Vulkan renderer. Useful for the
  cat's-eye / pupil-vignetting maths in the vignette and bokeh phases, never a
  dependency.
- **hyperframes: dropped.** Apache-2.0, compatible, but it is an AI video editor
  (HTML to MP4), not an optics library. The rack-focus bokeh found in it is a
  motion-graphics effect embedded inside the editor, and it is video/motion
  oriented, which is out of our still-image scope.
- **Petzval: researched, kept as a stretch phase.** See the Petzval section
  below. It maps onto the OFX bokeh group's swirl and Petzval controls and is
  implementable on top of the bokeh machinery.

## Petzval swirl research

The Petzval swirl is the signature of the vintage Petzval portrait lens (Joseph
Petzval, 1840), now sold as modern replicas by Lomography. It is not a defect to
be corrected but a deliberate aesthetic: a sharp centre with out-of-focus points
turning into rotated cat's-eye / comma shapes that swirl around the frame. It
maps onto the OFX bokeh group's "swirl" and "Petzval controls".

### The optics

Field curvature is the one aberration nothing removes. For a stack of thin lenses
in air, the curvature of the image surface is minus the **Petzval sum**:

```
1/R_P = -Σ_j 1/(n_j · f_j)
```

where `R_P` is the Petzval radius of curvature, `n_j` the refractive index and
`f_j` the focal length of each element. For a single thin lens this reduces to
`P = φ/n` (power divided by refractive index). The sum depends only on the element
powers and the glasses: not on the surface shapes, not on the separations, not on
where the stop sits, and not on the f-number. That independence is why a designer
cannot trade it against anything but itself.

The cost on the picture. A defocus of `Δ` spreads a point into a disc of diameter
`Δ/N`, where `N` is the f-number. The field-curvature sag grows as the square of
the distance from the centre:

```
Δ = h² / (2 · R_P)
```

where `h` is the field height. Worked example for a 50 mm lens (`R_P = 76 mm`):
the corner of a 35 mm frame (`h = 21.6 mm`) sits 3.13 mm in front of the plane the
centre is focused on, and the corner blur is 1119 µm at f/2.8, 392 µm at f/8,
196 µm at f/16. Stopping down helps only in proportion to the f-number, because
the sag does not move, only the cone angle does.

Off axis there are three image surfaces, not one: the Petzval surface, the
sagittal surface and the tangential surface. The tangential surface departs three
times as far as the sagittal one. Astigmatism trades between them, so a lens can
be made to look sharp at the corners for detail running one way (radial or
circumferential) and not the other. For thick elements the sum runs over surfaces
rather than lenses, `Σ (n' - n)/(n · n' · R)`, but nothing structural changes.

The original Petzval portrait lens (1840) was a four-element design working at
f/3.6, with a cemented front pair and a separated rear pair carrying a strong
negative flint. It traded the curved field against the other aberrations rather
than zeroing it, so the corners of a portrait "fall away sharply into a
characteristic swirl." That was accepted, and eventually valued: a portrait lens
whose corners dissolve draws the eye to the face. The aberration became a style
once it stopped being a limitation.

### The swirl mechanism

The swirl is three ingredients layered on the bokeh machinery, not a separate
effect:

1. **Field curvature.** Defocus grows as `r²` (the Petzval sag), so out-of-focus
   points at radius `r` are blurred by an amount proportional to `r²`. This is the
   "sharp centre, dissolving corners" look.
2. **Cat's-eye clipping.** Mechanical (pupil) vignetting clips each off-axis blur
   circle into an ellipse offset radially. LensStyle models this as an elliptically
   clipped aperture (equation 9 below), with `δ_x` the off-axis shift and `b/a < 1`
   the lateral compression.
3. **Rotational swirl.** The bokeh ellipse orientation rotates with field position,
   so the out-of-focus highlights appear to swirl around the centre. Empirically
   the Lomography Petzval rotates bokeh shapes by about 3.2° per millimetre of
   lateral displacement at the field edge. A quadratic-in-`r` model,
   `θ(r) = k·r²`, is the physically-grounded default, since the underlying defocus
   sag is quadratic in `r`. The exact profile is lens-specific; `k` and a strength
   control cover the range.

### The LensStyle forward model

LensStyle (arXiv 2609.04939, ECCV 2026, CC BY 4.0) is a flow-based generative
framework for controllable lens-effect rendering. The neural network is not of
interest to us (we want analytical GPU compute, not a learned model), but its
**unified optical forward model** (section 3.3) is a clean, citable reference for
the bokeh phase. The aperture transmission is `A(x,y) ∈ {0,1}`:

- **Defocus PSF:** `B(x,y) = A(x,y) / Σ A(x',y')`, the normalised projected
  aperture (energy-conserving).
- **Diffraction PSF (starburst):** `D(u,v) = |F{A(x,y)}|²`, Fraunhofer diffraction;
  the spike count and orientation are set by the blade number `N_b` and rotation
  `θ_0`.
- **Circular aperture:** `A_circ = 1` when `x² + y² ≤ r_0²`.
- **Polygonal aperture:** `A_poly = 1` when for all `k`,
  `x·cos θ_k + y·sin θ_k ≤ r_0·cos(π/N_b)`, where `θ_k = 2πk/N_b + θ_0`.
- **Donut aperture:** `A_donut = 1` when `r_1² ≤ x² + y² ≤ r_2²`, with
  `r_1 = μ·r_2`, `μ ∈ [0,1)` (mirror-lens or strong spherical-aberration cases).
- **Cat-eye aperture:** `A_cat = 1` when `(x - δ_x)²/a² + y²/b² ≤ 1`, with `δ_x`
  the off-axis shift and `b/a < 1` the lateral compression.
- **Spatially varying defocus:** `K(p) = α·|Z(p) - Z_f|`, where `Z_f` is the focal
  depth and `α` the blur strength.
- **Render:** `I_L(p) = Σ_q I_A(q)·B_{K(p)}(p-q) + λ_d·H(I_A)(p)·D(p)`, a
  spatially-varying convolution plus diffraction triggered on highlights `H(I_A)`.

This gives us the aperture/bokeh kernel machinery, the cat's-eye clip (shared with
the vignette mechanical-vignetting control), and the starburst effect (a bonus,
since the OFX bokeh group has a highlight-response control).

The starburst formulation has dedicated prior work that LensStyle cites: Liu,
Geng, Liu and Klette, "Star-effect simulation for photography", Computers &
Graphics 61, 19–28 (2016). LensStyle notes this prior work explored physical
starburst simulation but has not released its implementation. We identified it
through LensStyle's reference list; it is recorded here as the anchor to consult
if the starburst phase is picked up. The underlying diffraction is standard
Fraunhofer far-field optics, so reimplementing the approach from the aperture
function is clean.

### Real-lens specs (Lomography Petzval 55 mm f/1.7 MKII)

Useful as sensible defaults for the controls:

- Focal length 55 mm, maximum aperture f/1.7.
- Dual aperture system: an eight-blade diaphragm (f/1.7 to f/22, closing to
  circular when stopped down) or a Waterhouse plate aperture (shaped holes for
  sun, snowflake and similar bokeh).
- Focus-coupled Bokeh Control, seven levels (BC1 least swirl to BC7 most swirl).
- Intentional strong field curvature: the rear group adds about +0.85 dioptre of
  field curvature (measured via Shack-Hartmann); the MKII measures about -142 µm
  of field curvature at f/1.7, with 0.32° RMS wavefront error at f/1.7 falling to
  0.18° at f/2.8.
- The eight blades and the strong curved field are the two knobs that produce the
  swirl; our blades control and field-curvature/swirl controls map onto them. The
  Waterhouse plate is a shaped-aperture variant; the donut and polygonal aperture
  functions cover that family.

### Implementation notes

- The swirl belongs in the Bokeh phase (E3) as a set of controls, with the deeper
  Petzval characterisation as a stretch (E6). It is field curvature + cat's-eye +
  rotation layered on the bokeh machinery, not a new pipeline.
- The field-curvature defocus (`r²`) reuses the circle-of-confusion / defocus
  machinery from opendefocus and the LensStyle forward model.
- The cat's-eye clip is the LensStyle elliptical aperture, shared with the vignette
  mechanical-vignetting control.
- The rotational swirl is a per-pixel rotation of the bokeh kernel orientation as a
  function of radius; the quadratic-in-`r` model is the default, with a strength
  control.
- The Waterhouse plate (shaped bokeh) is a shaped-aperture variant; the donut and
  polygonal aperture functions cover the family.

### E6 implementation (settled 2026-12-13)

E6 extends the E3 bokeh pass (`SpektraBokeh.comp`) rather than adding a pass: a
separate swirl pass would double-convolve when E3 is also on. E3 already supplies
the other two Petzval ingredients (field curvature via `fieldPower`, default 2 =
the r² Petzval sag; cat's-eye via `catEye`); E6 adds the rotational swirl and,
since 2026-12-15, the astigmatic tangential stretch.

- **Rotation.** The kernel position `q = offset/R` is rotated by −θ into `qs`
  before `apertureWeight()` and the cat's-eye clip; this is equivalent to
  rotating the aperture shape and the cat's-eye ellipse by +θ. The sampling
  offset `gid + offset` is not rotated: only the convolution weights change.
- **θ(r) = k·r².** θ is constant per output pixel (it depends on the pixel's
  `rNorm`, not the sample position), so the rotation is computed once per pixel.
  `swirl_strength` is the rotation at the field edge in degrees (−180..180);
  the Lomography Petzval's ~3.2°/mm at the field edge is the empirical anchor.
- **Astigmatic stretch (added 2026-12-15).** A rotated round kernel cannot
  show the swirl signature of the reference portraits: the off-axis blur of a
  concave best-focus surface (which the basic Petzval configuration invariably
  has) is an *ellipse stretched tangentially*, and its orientation rotates
  across the field. The kernel position is therefore scaled by `sqrt(e)`
  radially and `1/sqrt(e)` tangentially with `e = 1 + astig * 8 * r²`,
  area-preserving, in the frame's radial/tangent basis, *before* the swirl
  rotation, so the swirl twists the whole ellipse. `astig_strength` (0..1) is
  the stretch at the field edge; 0 is the round kernel, so the term is inert
  by default and the pre-existing renders are bit-identical.
- **Unchanged machinery.** Rim bias is rotation-invariant (`length(q)` is
  preserved), so it needs no change. The swirl does not change the gather
  radius, so `estimateVulkanTileOverlap` is unchanged. No new pass, scratch
  buffer, descriptor set or overlap term.
- **Parameters.** The swirl occupies `effectsParams` 64..65 (`swirl_on`,
  0/1, and `swirl_strength`, degrees at the field edge; renumbered from
  66..67 when the distortion type/focal slots left the buffer), and the
  astigmatic stretch appends at 77, the buffer's new last slot (count
  77 -> 78; 66..76 are the film-leak family and the gate rect). The swirl
  and the stretch are sub-controls of the bokeh pass: they only have effect
  when bokeh is on, which is physically correct (both are bokeh phenomena).
- **Test.** The GPU render test (`swirl` mode) renders a checkerboard through
  the eight-blade aperture: a zero-strength swirl must be the identity, a
  strong swirl must visibly change the bokeh, and the change must concentrate
  at the corners (θ grows with r²). The eight-blade aperture is close to a
  circle, so the signal is intrinsically small (peak ~0.021 on both reference
  GPUs); the checkerboard's dense field of edges makes the signal robust
  without relying on a single feature landing on the aperture's soft edge.

## Film-body effects family (F1, item 17; F2 and F3 removed)

The E family models the lens and the gate; the F family models the **film
body itself**: light that reaches the film through a bad seal, dust and hairs
stuck in the gate or on the emulsion, scratches from the transport, and the
film strip's own transport features. The references below were researched
2026-12-12/15; none is vendored.

Status: F2 (dust, scratches and hairs) and F3 (sprocket holes and film edge)
were removed on 2026-12-15, before the 0.3.0 tag: F2 needs a framework
redesign, so it came out rather than ship half-finished, and F3 went with it
(7c05d40). F1 light leaks stay. The F2 and F3 material below is kept as
historical reference for that redesign; where it describes the implementation
in the present tense, read it as historical.

### References

| Reference | Licence | What it gives |
|---|---|---|
| Ivanova, Williamson and Henderson 2023, "Simulating analogue film damage to analyse and improve artefact restoration on high-resolution scans" (Computer Graphics Forum 42(2), arXiv 2302.10004) | consulted only (no code or text reproduced) | Physically motivated per-artifact models for high-resolution scans: the dust, scratch and hair generative model the F2 density/size/count controls are built on. |
| AbsoluteDegradation (arXiv 2607.02131) | consulted only (no code or text reproduced) | The scratch model: a physically grounded width (5 to 40 micrometres) and a sinc²-Gaussian hybrid kernel standing in for the Fraunhofer diffraction point spread of a narrow slit, plus the polarity split bright (emulsion abrasion) against dark (surface contamination) that justifies F2's stage control. |
| Scratch-iridescence diffraction work (arXiv 1705.06086) | consulted only (no code or text reproduced) | Wave-optical diffraction for the spectral sheen of a scratch; deferred, recorded as the anchor if the sheen phase is picked up. |
| KS-1870 135-format geometry, via SMPTE 56-2005, the Kodak 135 specifications and the ISO 1007 preview geometry | standards data, consulted and not redistributed | The F3 perforation geometry (below). No standard text or data files are reproduced; only the dimensional facts are used. |
| Danilova 2006 (SPIE), light leakage across emulsion layers | consulted only (no text reproduced) | The layer-wise reading of a leak: light entering through the base records the layer nearest it first, so a burn reads warm and fringes at its boundary. Justifies the base-first per-layer leak weighting. |
| Rebate FFGL open-source light-leak plugin | consulted only (no code reproduced) | A leak as exposure through the film base: shoulder saturation of the dye layers and rebate fog. Supports the headroom model in which amount 1 drives the layers into the H&D shoulder. |
| Frame-burn reference scans and light-leak photos (the Johnny Martyr frame-burn article and a personal photo set, consulted 2026-12-15) | personal reference, not redistributed | The physical structure of a burn: a white core where every layer saturates, an ordered red-orange then yellow fringe, a torn jagged boundary, fine striations parallel to the edge and a width that varies with the camera. |

### F1 light leaks: sensitometry plus layer physics

A leak is stray exposure reaching the film, and the sensitometry basis (Hurter
and Driffield) is published science. The model is additive exposure before the
tone response, per channel, `E_total = E_scene + E_leak(x)`, implemented in the
in-camera branch of `SpektraFilmBody.comp`. The reference set researched
2026-12-15 (Danilova 2006, Rebate FFGL, the frame-burn scans) gives the rest
of the physics: a leak enters through the base, so the layer nearest the base
records first and the burn reads warm; the added exposure saturates on the
shoulder of the H&D curve, so a strong burn has a white core; and the scans
show the boundary torn and jagged, a thin ordered red-orange then yellow
fringe, fine striations parallel to the edge (light piping along the film
guide) and a width that varies with the camera.

The field therefore has a hot lip where the light enters, a power-law tail
into the frame and a torn boundary whose shape follows the archetype: the
cassette burn tears with ridged fbm so the edge bites in with pointed
flame-like tongues and a fine serration, the soft archetypes tear with smooth
fbm. The striation structure is per archetype as well, so no two read as
variants of one wavy-line pattern: the hinge streak lays broad soft bands
whose width, tilt and strength vary along the edge and fade in and out, the
corner burn rays spokes of varying width from the corner, the cassette burn
carries a fibrous mottle instead of lines. Seven archetypes, grouped by where
the light enters: the back seal (veiled glow, cassette burn, long fringe), the
gate and transport (hinge streak, corner burn, start-of-roll flash) and the
whole roll (full-frame fog). The seed picks which edge or corner of the active
coordinate world a directional leak comes from, and also drives the leak palette: warm amber and
reds for the body, a white-hot amber core where every layer saturates, a
crimson or magenta fringe at the torn boundary, a rare pale cyan fringe, kept
multi-coloured across the leak by a regional shift and tinted by the user
colour. A base-first per-layer weighting makes the burn read warm under any
tint, and the stock's own per-layer D-max spacing paints the spectral fringe,
so the per-stock look emerges from the profile curves rather than from
per-stock leak code. Amount at full drives the dye layers into the shoulder
(white core). The soft archetypes develop inside the first quarter of the
amount range, so the slider is compressed into that window (the cassette
burn's narrow torn band keeps the full range), and its full travel then
takes fine steps where the leak develops. With *Follow film gate* on, the
field and palette are evaluated in coordinates normalised to the fitted gate
rectangle, so the selected edge or corner belongs to the gate rather than the
original frame. The pass remains after E1 and uses the same inward-only gate
clip. Switching following off restores full-frame coordinates and no gate clip.

### F2 dust, scratches and hairs (removed): one effect, a stage control

The two damage classes live at different points of the film's life, and the
polarity split follows from that (the AbsoluteDegradation bright-against-dark
distinction, mapped to the physical stage): in-camera dust and hairs occlude
the scene light **before** development, so they are multiplicative
darkenings in the exposure domain; post-development scratches abrade the
emulsion and appear **bright** at the scan stage, so they are additive
brightenings on the destination. One effect with a **stage** control (0
in-camera, 1 post-development, 2 both) sets the polarity and the domain, so
the two classes can coexist. Hairs get an independent rim sub-option (off, rim
one side or the other), modelling hairs stuck in the film gate during loading
and unloading. Hair width is 30 to 60 micrometres (the KS-1870 scale), and
the scratch width control is in micrometres mapped through the same scale.

### F3 sprocket holes and film edge (removed): a standards problem

The 135 (KS-1870) perforation geometry is exact and standardised. Fact-checked
2026-12-13 against SMPTE 56-2005, the Kodak 135 specifications, the ISO 1007
preview geometry and the public KS-1870 summary: film width 34.98 mm, image
36 x 24 mm, perforation pitch 4.750 mm, perforation 2.794 x 1.981 mm rounded
rectangle with a 0.51 mm corner fillet. The transport runs along the frame's
long axis, so about eight perforations span the 36 mm frame length along each
edge (36 / 4.75 ≈ 7.6); the earlier "three per frame along each edge" line in
`docs/DEVELOPMENT_PLAN.md` was a motion-picture notation mix-up and is fixed.
F3 is a transmission-scan model of the film body, run at the end of the chain
like the E-family passes: it assumes the canvas spans the film width plus a
holder margin each side, as a border scan does, and renders what the scanner
records outside the image area, not a flat sticker. The perforations show the
lamp straight through, a clipped white with lamp flicker; the clear base of
the rebate transmits the lamp and reads as a bright slightly warm grey, the
base-density control standing in for base absorption; light scattering off the
rough punched edge glows around each hole as edge burn, modulated by the punch
irregularity, with a fainter light-piping term along the base; the cut film
edge carries a thin bright wrap rim and beyond it the holder reads near black.
Pixels inside the image area are left untouched. Research notes 2026-12-14:
the border-scan look (bright perforations over a clear rebate) is what
transmitted-light scanners record, per the border-scanning guides; light
piping along the base near the perforations is a documented film fault; the
punched edge is rough, which is the physical source of the edge-burn halo.
Edge markings (frame numbers, edge codes) and the other gauges (120, 110,
motion-picture KS/BH) are later extensions; 135 is the only format for the
first cut.

### Placement and pipeline (settled 2026-12-13; F2 and F3 removed)

F1 light leaks and F2's in-camera dust and hairs act in the **exposure
domain, before the film's tone response**: a pass immediately after
`SpektraFilmExposure` and before halation/diffusion and `SpektraCurveDevelop`,
interacting with the H&D curve the way real stray light does. F2's
post-development scratches remain additive at the scan stage (the
destination). F3 is the presentation overlay at the end. All F-family passes
are point-wise, so there is no tile-local scratch, no copy-back and no new
`estimateVulkanTileOverlap` contribution.

One log-domain trap is worth recording: `filmRaw` holds `log10(rgb *
exposure)`, and the exposure pass floors a black pixel at `log10(1e-10)`,
about -10. The in-camera branches must use the raw values as they stand;
clamping negative log exposures at zero erases the toe of the H&D curve and
shifts the whole image tone. A multiplicative dust transmittance is an
additive shift in the log10 domain, which keeps the shift local to the speck.

### Parameters

F1 occupies `effectsParams` 66..72 (on, amount, type, seed, colour RGB). The
F2 and F3 slots were removed with the features. At that historical point
`kCoreEffectsParamCount` was 78 and `SF_PARAMS_BLOCK_VERSION` was 34 (the
2026-12-15 astigmatic stretch appended at 77), so stale blocks reset to
defaults. Optional native-image geometry now occupies slots 78..82, the
light-leak follow-gate flag occupies slot 83 and the shared lens overscan scale
occupies slot 84, making the current count 85 while the parameter block remains
version 36. The original
allocation, historical: F2 75..84 (on, stage, seed,
density, size, scratch count, scratch width in micrometres, hair on, hair
count, hair edge), F3 85..87 (on, base density, spare), count 88, version 30,
host validation codes 120..136. Seeds are unvalidated, matching `grain_seed`.

## Recommended implementation order

Easiest and most self-contained first, hardest last. This is the E1 to E6 phase
plan recorded in `docs/DEVELOPMENT_PLAN.md` (item 9).

1. **Film Gate** (mask, no optics).
2. **Vignette** (darktable superellipse + lensfun natural falloff + cat's-eye).
3. **Lens Distortion** (lensfun projections + openfx-misc radial/anamorphic/decentering models).
4. **Chromatic Aberration** (lensfun lateral TCA + per-channel defocus for axial).
5. **Bokeh** (DiscBlades aperture + convolution defocus + cat's-eye + LensStyle forward model; Petzval swirl as controls).
6. **Coma** (Zernike/Seidel, first principles, the hardest).

Stretch: **Petzval swirl** deep-dive (E6), building on E3.

All of this is GPU compute work and belongs in `spektra-core/gpu/`, matching the
OFX shader structure (`SpektraLens*`, `SpektraBokeh*`, `SpektraComaField*`,
`SpektraDistortionPyramid`).
