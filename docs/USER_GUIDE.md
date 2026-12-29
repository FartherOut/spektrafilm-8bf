# User guide

What each control in the dialog does, what it does to your picture, and in what
order to work. Written for photographers. `docs/PARAMETERS.md` covers the same
controls for developers.

## What the plug-in does

A film photograph is three steps in a row: film in the camera, a print made from
that film, and a scan of the print. Most film filters skip all of it and put a
colour curve plus some noise on top of your picture. This plug-in works through
the three steps instead.

Picking a stock is therefore not picking a colour grade. It is picking how a
film reacts to light: which colours it is sensitive to, how it handles a bright
window, how grainy it is, how its reds sit next to its skin. There are 20 films
and 8 print materials, and the material matters as much as the film, because the
print is what you are looking at.

It also means some sliders do not behave like the ones you are used to. *Print
exposure* does not brighten the picture: it changes how much light the enlarger
shines through the negative, and the paper answers that in its own way. *Film
push / pull* does not add contrast: it changes how the film is developed, and
contrast is one of the things that comes out of that.

You are not adjusting the picture in front of you, you are adjusting a camera, a
darkroom and a scanner behind it. Once that clicks, the sliders start doing what
you expect.

What it is not:

- Not a LUT or a bundle of presets. Nothing here is a look you cannot take apart.
- Not a grain overlay. The grain sits in the film, so it is heavier in the
  mid-tones and different in each colour channel.
- Not a replacement for developing your raw. Get white balance and exposure
  right first. This is the last step.

## The dialog

Preview on the left, settings on the right, OK and Cancel along the bottom. The
preview runs the same pipeline as the final render, so what you see is what OK
writes back.

- **Whole image** fits the frame into the preview. **1:1 crop** shows it at
  native pixel scale; drag it to pan. The effects stay anchored to the image
  while you pan, so the crop shows exactly what the final render puts there.
  Judge grain and halation on **1:1 crop**.
- A slider renders when you let go of the mouse button, and a wheel renders once
  you stop rolling. Nothing renders while you drag.
- Every number is a slider with a box beside it. Hover for a tooltip naming the
  default and the range. Middle-click or right-click resets it, the wheel nudges.
- Settings sit in collapsible groups, in the order the pipeline uses them.
  *Colour Management*, *Film* and *Print* start open.
- **Defaults** restores the factory look, **Theme: Dark** / **Theme: Light**
  switches between the two, **About** shows the version and credits, Esc cancels.
- The host remembers your settings between runs, so the factory look is what you
  see the first time rather than every time. **Defaults** brings it back.

## Getting an image ready

- Work from a raw or DNG file that has had as little done to it as possible
  before developing.
- Develop so that neither highlights nor shadows are clipped. The film cannot
  recover what arrived as pure white or pure black.
- Hand it a 16-bit or 32-bit float image in ProPhoto RGB (*ROMM RGB* in
  Affinity). Float keeps the headroom that halation and print exposure spend.
- Place the plug-in near the end of your layer stack, after colour management and
  most of your balancing. Treat it as the finish.

## How the plug-in sees your photograph

| Stage | What happens | Groups |
|---|---|---|
| Camera | light is filtered and exposed onto film | Camera Filters, Film, Effects (film gate, light leaks) |
| Film | dyes form, the film's own contrast sharpens them, grain sits in the emulsion | DIR Couplers, Grain, Halation |
| Print | an enlarger exposes the negative onto paper, and the paper is developed | Print, Diffusion, Film Plane |
| Scan | the print is photographed, softened, sharpened and levelled | Scanner |
| Lens and handling | the lens, the camera body and the film strip add their own character | Effects |

Two things work the other way round from what you expect:

- A negative is darkest where the scene was brightest. So *Shadow shape* and
  *Highlight shape* are named after the result you see, not after the paper, and
  a few other sliders move opposite to their names.
- Print exposure is not brightness. It is light through the negative onto paper,
  before the paper is developed.

The factory look is Kodak Ektar 100 on Kodak Ektacolor Edge, with the film's own
contrast behaviour (DIR couplers) on and every texture stage off: no grain, no
halation, no diffusion, no scanner softening. Colour and tone come from the film
and the paper, and you add texture on purpose.

The same result can often be made in several places, but each place means
something different:

| You want | In darkroom terms | Use |
|---|---|---|
| To place the exposure | expose the negative, or the print | *Exposure EV*, *Print exposure EV*, *Auto exposure* |
| To balance the colour | time the enlarger | *C filter*, *M filter shift*, *Y filter shift* |
| To change contrast | develop differently | *Film push / pull stops*, *Print push / pull stops*, *Shadow shape*, *Highlight shape* |
| To change colour separation | change the chemistry | *Stock*, *Paper*, the DIR Couplers group, bleach bypass |
| To change texture | change format, emulsion and optics | *Film format*, Grain, Halation, Diffusion, Scanner |

## The groups, in dialog order

### Presets

Save, load and delete named looks, get the factory look back with
**Defaults**, and carry a look across machines with **Copy** and **Paste**:
Copy puts the current settings on the clipboard as text, Paste applies
whatever is there. Saved looks are plain text files in
`%APPDATA%\spektrafilm\presets`, so you can share them or edit them by hand.

A preset stores your settings, not measurements. The exposure value that auto
exposure metered from your frame, and the colour matrix read from your
document's profile, are left out so a look behaves the same on the next image.

One pair of settings is deliberately not part of a preset: the *Input colour
space* and the *Input transfer* curve. They describe the image in front of the
plug-in, not the look. Auto-detect fills them when the dialog opens, and from
then on they are yours; loading, pasting or pressing **Defaults** never
touches them. A preset saved on an sRGB image therefore decodes a ProPhoto one
with whatever the new image's profile declared, and you can check both rows at
any time to see what is being used.

### Colour Management

This group says what your input is. Leave *Auto-detect input profile* on and
check the *Detected profile* row. The last section of this guide explains what
those readings mean and what to do when one of them is not what you expect.

- *Processing mode*: **Print simulation** runs all three steps, film, print and
  scan, and is the default. **Scan negative** develops the film and skips the
  print, giving you the developed negative. **Process negative** is its own
  path: the processed negative is printed through a neutral paper weighting,
  the way a process-negative scan is made, without the film's grain, halation,
  diffusion or DIR couplers. It reads its input as negative light, so feed it a
  negative scan: give it a positive photo and the treatment inverts the frame
  into a pale, washed-out print. The paler and flatter the photo, the closer
  the print sits to paper white: a dark, flat photo leaves almost no exposure
  on the paper curve, so it prints as a near-uniform pale field in which a
  smooth gradient is squeezed into a handful of codes and the 1:1 view shows
  them as faint bands. That is the curve's own toe doing its work, not a fault
  in the file.
- *Scan negative*: only read while the mode is Print simulation, where it drops
  the print stage.
- *Invert scanned negative*: turns the scanned negative the right way round.
- *Input colour space*: which colour space your image is in. While auto-detect
  has found a profile this row names that profile instead of showing a menu.
  Untick auto-detect to choose it yourself.
- *Input transfer*: how the numbers in your file map to light. sRGB, Linear,
  plain gamma, ProPhoto, and the log curves from cinema cameras. What you pick
  here is what gets used.
- *RGB to raw*: how the image is converted into film sensitivities internally.
  Leave it on **Hanatos 2026** unless you want to compare: **Hanatos 2025** is
  the per-profile bandpass, **Mallett 2019** a matrix approximation,
  **Arctic 2026 (beta)** a reflectance-based upsampler with warmer skintones,
  and **Athanor 2027** another D65 reflectance-based upsampler.
- *Detected profile*: what the plug-in read from your document, and the curve it
  declares.
- *Colour adaptation*: experimental compression of the input and output colour
  gamut for display output, with four sub-switches that appear once it is on.
  Off by default; off is the plain SDR pipeline the rest of this guide
  describes.

### Engine

Two settings about accuracy and speed, neither about the look.

- *LUT size*: how finely the plug-in calculates the colour maths. Higher is more
  accurate and slower, and 0 does it exactly per pixel, which is slowest of all.
  The default is 17. Do not go below 9: under that the image picks up a visible
  colour cast. Raise it for a final render if you can afford the time.
- *Pixel size um*: how big one pixel is on the film. Grain, halation, diffusion
  and scanner detail all scale with it, so getting it wrong makes texture the wrong
  size. **Custom**, the default, uses this row's own value, 4,00 µm. Any other
  *Film format* works the size out from the gauge and the image's pixel count and
  ignores this row.

### Film

The camera and the negative.

- *Stock*: the film the picture is exposed onto, from twenty stocks. Each has
  its own sensitivity, tone curve and grain, and the stock also supplies the grain
  and halation defaults, so changing it changes more than the tone curve.
- *Film format*: the size of the film the picture is meant to have come from,
  **8mm**, **Super 8**, **16mm**, **Super 16**, **35mm (stills)**, **Super 35**,
  **65mm** or **70mm / IMAX**. Texture scales with it: the same pixel count from a
  65mm negative has finer grain than from 35mm. **Custom**, the default, means you
  set *Pixel size um* yourself instead.
- *Exposure EV*: how much light the film gets, before anything else happens. One
  step up doubles it. With *Print auto exposure* on, the default, the print
  stage re-normalises mid-grey, so this shifts the balance of highlights and
  shadows more than the overall brightness.
- *Auto exposure*, with *Auto exposure meter*: measures your image and sets the
  film exposure for you. Handy to start an image from, less handy once you have a
  look you want to repeat, because the correction differs per image and is not
  saved in presets.
- *Push / Pull mode* and *Film push / pull stops*: how hard the film is
  developed. Positive pushes give more contrast and effective speed, negative
  pulls a softer and flatter result. **Standard**, the default, shifts the
  exposure and steepens the whole curve by the same amount everywhere.
  **Experimental** develops the tone regions by different amounts instead, so the
  same number gives a different curve shape rather than a stronger version of the
  same one. Start with Standard.
- *Negative bleach bypass*, with *Leuco-cyan coupling*: the retained-silver look,
  higher contrast and lower saturation. With coupling at 0 the effect is neutral;
  raising it brings in the cyan loss and green shift that real bleach bypass
  gives. This is a modelled effect rather than a measured process, so a little
  goes a long way.
- *Film gamma*: a direct multiplier on the film's tone curve. Leave it alone and
  use push and pull instead.

### DIR Couplers

The film's own contrast and colour behaviour: how each dye layer holds its own
contrast, and how the layers influence each other. It is what gives a stock most
of its saturation and its edge behaviour, and it is not a saturation slider.

The group is on by default, at the film's own figures, and it should stay on.
Switching it off does not read as "less effect": the image loses a lot of its
saturation and comes out flat, which is a different film rather than the same
film with less done to it.

- *Enable DIR couplers*: the switch, on by default.
- *Amount*: overall strength. 0 switches the effect off.
- *Diffusion um*: how far the effect spreads sideways. The default uses the
  film's own figure.
- *Same-layer inhibition* mostly changes layer contrast, *Interlayer inhibition*
  mostly changes colour separation.
- The nine gamma rows are the fine print behind those two. Leave them at 0,
  which means "use the film's own values". Pushed far they produce looks that are
  not photographic at all.

### Print

The enlarger and the paper. Most of the visible character of a print is decided
here.

- *Paper*: the material the negative is printed onto, from eight stocks. Each has
  its own tone curve, colour behaviour and deepest density, so this choice shapes
  the look as much as the film does. Six are photographic papers, four Enduras
  among them, plus the Fujifilm Crystal Archive Type II and the Kodak Ektacolor
  Edge the factory look uses. Two are print films, the Kodak Vision 2383 and
  Vision Premier 2393, which is what an optical printer used instead of an
  enlarger. They are in the same list because they play the same part; the print
  films read cleaner in the highlights and carry no paper base tint, so they are
  worth trying.
- *Print exposure EV*: how much light the enlarger shines through the negative.
  Not the same as brightness; it changes how the paper is exposed before it is
  developed.
- *Print auto exposure*: evens out mid-grey so your film exposure has less effect
  on overall brightness, the way a reference print would. On by default; switch
  it off to keep the full effect of your exposure decisions.
- *Print push / pull stops*: how the paper is developed, the plainest way to
  change print contrast.
- *Shadow shape* and *Highlight shape*: how deep shadows go and how highlights
  roll off. For shadows, negative deepens and positive lifts. For highlights,
  positive compresses them more gently.
- *Print gamma*: a direct multiplier on the paper's tone curve. Same advice as
  *Film gamma*.
- *Print bleach bypass*: the retained-silver look applied at the print stage
  instead of the film stage.
- *C filter*, *M filter shift*, *Y filter shift*: colour timing, the way a
  darkroom changes the colour of the enlarger light. Cyan cuts red, magenta cuts
  green, yellow cuts blue. This is not the same as tinting the picture
  afterwards, because it changes the light before the paper responds to it.
- *Preflash exposure*: a flat wash of light on the paper before the image is
  projected onto it. It works on the paper's toe, which is where your highlights
  land, so it softens the way bright areas turn to white without touching the
  mid-tones much.
- *Preflash M shift* and *Preflash Y shift*: the colour of that wash. The wash has
  its own enlarger light, so it does not follow your timing filters, and these two
  rows let the softened highlights carry a colour of their own. There is no cyan
  row.

### Film Plane

The enlarger's grip on the film itself: the pixel size of the film plane and
the position of the grain window on it. All three are no-ops at their defaults
(scale 1,000, offsets 0,00), so an untouched block renders the plain
simulation.

- *Scale*: the film plane's pixel size. Grain and every blur radius measured
  in micrometres (halation, scanner) are resolved against it, so a larger
  scale makes those effects cover more pixels and read softer. Values below
  1,000 clamp to 1,000; the picture itself is never rescaled.
- *Offset X %* and *Offset Y %*: slide the grain synthesis window across the
  film plane as a percentage of the frame. This repositions the grain pattern
  only; the picture is never cropped, zoomed or panned by the film plane.

### Halation

The glow around bright edges in film photos. Light goes through the emulsion,
bounces off the back of the film and comes back in again. By then it has crossed
the emulsion and the base twice, and blue does not survive that, so the glow comes
back red to orange rather than white. How far towards orange depends on the film: a
strong anti-halation backing keeps it faint and red, a weak one lets more through
and it reads amber. Off by default.

- *Enable halation*: the switch.
- *Boost EV*, *Boost range*, *Protect EV*: a way to make the brightest areas glow
  more, and to leave the very brightest out of that boost. Leave all three at 0 to
  start.
- *Scatter amount* and *Scatter scale*: the softer haze that hugs the edge itself.
  Too much of this and the whole frame goes misty rather than just the bright
  edges.
- *Halation amount* and *Halation scale*: how strong the deep glow is and how far
  it spreads.
- *Halation profile*: ready-made glow looks, including the film's own. Try these
  before touching the numbers below them.
- *Halation colour*: the colour of the glow. The stock decides where it starts,
  red-orange for colour films and neutral for the black-and-white ones. Pick a
  warmer or cooler colour here to shift it. Doing that sets the three *Strength*
  rows below and keeps the brightest one where it was, so you change the hue
  without changing how strong the glow is.
- The *Strength* and *sigma* rows are the exact measurements behind the glow, per
  colour channel. Leave them alone; the profiles and the colour picker set them for
  you.

### Diffusion

The effect of a diffusion filter on the lens, or of soft enlarger optics: bright
areas bloom into a soft glow while detail stays sharp. Off by default, and there
are two independent ones, one in the camera and one in the enlarger.

- *Enable camera diffusion* and *Enable print diffusion*: the two switches.
- *Camera family* and *Print family*: the type of filter, Glimmerglass, Black
  Pro-Mist, Pro-Mist or CineBloom. Each balances the glow differently.
- *Camera strength* and *Camera scale*, and the matching *Print* rows: how much of
  it, and how wide.
- *Camera warmth* and *Print warmth*: whether the glow is warm or cool.
- The *core*, *halo* and *bloom* rows for each path: the tight centre, the glow
  around it, and the wide wash over everything. Set strength and scale first, and
  only adjust these if the shape of the glow is not right.
- Use the camera one when the glow should be part of the negative, and the print
  one when it should feel like part of the print.

### Grain

Off by default. When you turn it on, the grain is part of the developed film
rather than a layer on top, so it sits heavier in the mid-tones and differs
between the colour channels.

- *Enable grain*: the switch.
- *Amount*: how much grain. The most useful slider here.
- *Saturation*: coloured grain at 1, plain black and white grain at 0.
- *Seed*: 0 uses the film's own grain pattern; any other number gives a different
  arrangement of the same grain.
- *Model*: **Preview** collapses the grain to its coarsest sub-layer so the
  preview stays quick, **Production** keeps the stock's layered dye-cloud grain.
  **Production** is the default, and whatever you leave it on is what gets written
  out, so switch back before a final render.
- *Clump blur*, *Particle area* and *Uniformity*: the character of the grain
  rather than the amount of it. All three default to the film's own figure.
- *Recovery radius* and *Recovery amount*: put the sharpness back after the grain
  softens the image. The defaults are usually right.
- Everything else, including the per-channel and per-layer rows, is fine detail
  on the film's own figures. 1 means "the film's own".

Grain size follows *Film format* and pixel size, so the same setting looks
coarser from a smaller film. Judge it on **1:1 crop**, never on **Whole image**.

### Scanner

How the print is turned back into a digital file. Everything here is off or
neutral by default, which is the right place to start.

- *Optical blur px*: a slightly soft scan.
- *Unsharp radius px* and *Unsharp amount*: scanner-side sharpening.
  *Unsharp radius um* is the same radius as a physical distance, and takes over
  from the pixel value above 0.
- *MTF50 lp/mm*: the same softness described as lens quality instead of pixels.
  Use one or the other, not both.
- *Glare percent*: haze from the scanner's light, which lowers contrast in a soft
  wide way. *Glare roughness* and *Glare blur* shape it. A small amount can look
  good on a harsh image.
- *Black correction*, *White correction*, *Black level*, *White level*: how the
  scan is levelled to full range. The corrections are off by default; the levels
  hold sensible values, 0,0100 and 0,9800, for when you turn them on, to lift a
  crushed black or pull in a clipped white.

### Camera Filters

A spectral filter in front of the lens, for unusual colour looks. Both off by
default.

- *Filter UV* and *UV cut nm*: cuts violet and ultraviolet light. Lowering the
  cut-off keeps more violet in the image.
- *Filter IR* and *IR cut nm*: cuts deep red and infrared. Raising the cut-off
  keeps more deep red.

These are not white balance or tint controls, and how much they do depends on the
stock you chose.

### Effects

Everything the lens and the camera body do to the picture beyond the three
steps. The group is a hierarchy: *Lens effects* and *Camera body effects*,
each effect a collapsible section with its own switch; the rows under a switch
stay greyed out until you turn it on. Every effect is off by default, and
every effect has its own controls rather than a second strength multiplier.
At the top of *Lens effects*, **Reset lens effects** switches every lens
effect off and restores the neutral defaults and the *Custom* profile; the
camera body effects are untouched.

**Lens effects** sit in the optical path, after the scan. The shared lens
family uses one automatic, uniform overscan before the film gate. It prevents
edge shrinking and streaking without changing the individual lens algorithms;
Petzval's mottly, wavy and curvy bokeh character is preserved.

- *Vignette*: radial darkening towards the corners, the way light falls off in a
  lens. *Amount* sets how much, *Roundness* and *Midpoint* the shape, *Softness*
  the edge of the falloff. *Focal length* drives the natural (cos^4) falloff.
  *Mechanical* and *Cat's eye* add the wide-open look where the corners clip
  into an ellipse; *F-stop* sets the aperture, and with the focal length sizes
  the entrance cone, so stopping down tapers those two excesses towards the
  geometric falloff; either at 0 bypasses the taper. *Edge darkening* is the
  extra corner bite.
- *Lens distortion*: barrel, pincushion and friends, from the Nuke radial
  real-lens model. *Lens profile* is the shortcut: it loads a real-lens profile
  into the distortion, vignette, aberration and swirl fields at once, as a
  starting point you can keep tweaking. The built-in library contains nine
  stills lenses fitted from the lensfun database and the Joseph Petzval portrait
  objective, approximated from ray-trace studies. Three lenswright JSON records
  add the Leica Summicron-M 35 mm f/2 ASPH., the G-CLARON WA 210, 240 and 270 mm
  family, and the Zeiss Planar T* 1.4/50 ZF. Family and aperture choices are
  exact, with no interpolation or extrapolation. A lenswright selection changes
  lens-effect fields only and leaves film-gate and other look settings
  untouched; each built-in selection rewrites every effect family, so switching
  profiles never inherits a value from the previous one. *Custom* keeps whatever
  the sliders hold. While a real lens profile is selected the distortion knobs
  below are greyed out, the profile owning those fields; pick *Custom* to edit
  them yourself.
  *K1*, *K2* and *K3*
  bend the warp radially (*K3* is the r-sixth term the measured lenses need);
  *Squeeze*, *Twist*, *Scale X/Y* and the two *Asymmetric* rows re-centre and
  stretch it.
- *Bokeh*: defocus with a chosen aperture shape. There is no depth map, so the
  blur follows a field-curvature profile: *Radius um* is the peak defocus as a
  physical distance on the film, in micrometres, so the blur keeps its size
  relative to the frame whatever the resolution, and *Field power* how fast it
  grows towards the corners. *Blades*,
  *Curvature* and *Rotation* shape the aperture; *Cat's eye*, *Rim bias*,
  *Highlight response*, *Obstruction* and *Softness* are the lens's own
  character. *Astigmatism* stretches the off-axis blur tangentially, the
  concave-field signature of the Petzval lenses: the kernel ellipse grows
  towards the corners with the orientation following the field. This is the
  expensive one: it gathers a fixed number of samples per pixel. The neutral
  starting point is *Radius um* 100 µm and *Field power* 1.0, with the other
  aperture and character controls at their existing neutral defaults. Field
  power 1 grows the defocus linearly towards the corners; 2 gives the quadratic
  Petzval sag and is retained by the Petzval, Helios and Biotar profile
  selections. These are artistic defaults, not lensfun measurements.
- *Chromatic aberration*: colour fringing. *Lateral R* and *Lateral B* pull the
  red and blue channels apart radially (an asymmetric split is possible, as on
  real lenses); *Edge bias* and *Tangential* shape it. *Axial amount*, *Axial
  radius um*, a physical defocus distance on the film like the Bokeh radius,
  and *Axial field power* blur the channels out of focus at different depths,
  with *Purple fringe* and *Colour blur* the fringes that leaves. *Mix*
  blends the whole effect back towards the unfringed image.
- *Coma*: off-axis points smear into comet shapes, dense at the head and
  flaring radially. *Amount* and *Field power* set how much and how fast it
  grows from the centre, *Onset* where it starts, *Orientation* which way the
  tails point, *Tangential spread* how wide, *RGB scale* the chromatic
  difference, *Shared pupil* whether the channels share one pupil. The peak
  displacement at the frame edge is *Amount* times *Radius um*, a physical
  distance on the film, so raise both together; *Mix* blends the pass back
  towards the uncomated image.
- *Petzval swirl*: the rotational swirl of a vintage Petzval portrait lens,
  where the out-of-focus highlights spiral. Its controls live in the Bokeh
  section and work through that pass; *Strength* is the rotation at the field
  edge in degrees. The swirl rotates the bokeh kernel, so a circular aperture
  cannot show it: give the aperture a shape with *Blades* (3 or more) or
  *Cat's eye*, which is what the real Petzval lenses do, their off-axis
  highlights clipping into rotating ellipses. The Helios and Biotar profiles
  set both. The Petzval profile also sets *Astigmatism*: the tangential
  stretch is what carries the swirl in real portraits, where the concave
  best-focus surface turns the off-axis blur into tangential ellipses.

**Camera body effects** sit in the camera:

- *Film gate*: a rounded-rectangle mask of the frame, as in a scanner or a copy
  stand. *Ratio* picks the format (35mm, Square, 4x5, the cinema ratios and the
  rest), *Orientation* turns it, and *Corner radius*, *Softness* and *Padding*
  shape the aperture. Softness feathers inward from the hard edge, reaching zero
  at that edge and never extending into the blacked-out surround.
  *Black outside* fills what the mask leaves over with black. The gate interior
  is also the reference image area
  for the lens effects: with an *Affect* switch on, that effect (distortion,
  vignette, bokeh or coma) measures its geometry from the gate, so the gate
  edge behaves like the frame edge did; turn a switch off and that pass goes back to the
  full frame. Chromatic aberration always follows the gate. Light leaks use
  the same gate world when *Follow film gate* is on.
- *Light leaks*: stray light reaching the film through a bad seal or a leak in
  the body. It is added to the scene exposure before the film's tone response,
  so the stock's own curve decides how it renders: a strong burn shows a white
  core and a warm fringe, like a real frame burn. *Amount* is how much light
  comes in, *Type* the archetype, grouped by where the light enters (the back
  seal, the gate and transport, the whole roll), *Seed* a different shape,
  edge and colour scheme: each seed carries its own warm palette, amber
  and reds with a white-hot core and a crimson fringe at the torn edge, and
  the three *Colour* rows tint that palette rather than replace it.
  *Follow film gate* is on by default. It uses the gate interior as the light
  leak's coordinate world, so an edge burn starts at the gate edge and travels
  inwards, and keeps the leak inside the film gate rather than spilling over
  the blacked-out surround. Switch it off for a full-frame leak, including over
  *Black outside*. With the gate off or at *Original* they span the full frame.

## A sensible order of work

1. Check the input rows in *Colour Management*.
2. Pick the stock, the paper and the film format.
3. Place the film exposure.
4. Set the print exposure.
5. Set print contrast, shadows and highlights.
6. Time the colour, and adjust the DIR couplers if you need to.
7. Add preflash or bleach bypass only if the look needs it.
8. Add grain, halation, diffusion and scanner finishing.
9. Add lens, camera-body and film-handling effects from the Effects group if
   the look needs them; they sit on top of everything above.
10. Save it as a preset if you like the look.

Working in this order means a later change does not spoil an earlier one.

## Recipes

Starting points, not finished looks. How far to go is your image's decision.

**A new image.** Balance and expose it before the plug-in. Check the input rows.
Pick stock, paper and format. Set *Exposure EV*, then *Print exposure EV*. Only
when the image looks technically right, add texture.

**Warmer or cooler colour.** Use *M filter shift* and *Y filter shift* in small
amounts, then recheck *Print exposure EV*, because colour filtration changes how
dense the print looks.

**Softer highlights.** Raise *Preflash exposure* a little, and use the two
preflash shift rows if the softened highlights need a colour. Add *Highlight
shape* if they still need work. Resist fixing it with brightness afterwards: the
point of preflash is that it works through the paper.

**A pushed, punchy negative.** Raise *Film push / pull stops*, then rebalance
*Exposure EV*, because pushing moves where mid-grey feels correct. Check the grain
on **1:1 crop**, since pushing makes texture more present. If colours start
fighting, ease off DIR *Amount* or print contrast.

**The bleach bypass look.** Add a little *Negative bleach bypass* for the effect
before printing, or *Print bleach bypass* for the effect after. Rebalance print
exposure and contrast afterwards. Leave *Leuco-cyan coupling* at 0 unless you want
the green shift that comes with real bypass.

**Clean and modern.** Choose a larger *Film format*, such as 35mm stills or
bigger, for finer texture. Keep halation and diffusion off or low. Modest print
contrast, little or no preflash, low scanner glare.

**Soft glow around lights.** *Halation amount* for the glow, *Scatter amount*
carefully for the haze. Then camera diffusion if the glow belongs in the negative,
or print diffusion if it belongs in the print.

## When something looks wrong

| Symptom | Look at |
|---|---|
| The colours are all wrong | *Input colour space*, *Input transfer* and *Detected profile*, then anything you did before the plug-in |
| Highlights turn into one flat white | clipped input, *Exposure EV*, *Highlight shape*, *Preflash exposure* |
| Shadows are a solid black mass | *Exposure EV*, *Print exposure EV*, *Shadow shape*, *Glare percent* |
| Colours look plastic | saturation before the plug-in, DIR *Amount*, an unlucky stock and paper pair |
| The image is flat and washed out | DIR couplers switched off, or *Amount* at 0 |
| Grain is too big | *Film format*, and whether the preview is on **Whole image** rather than **1:1 crop** |
| Everything glows | *Scatter amount*, *Camera strength*, *Print strength*, *Glare percent* |

## Colour management without the jargon

Your image needs two things explained to the plug-in: which colour space the
numbers are in, and how those numbers map to light.

With *Auto-detect input profile* on, which is the default, the plug-in reads both
from your document's ICC profile. The *Input colour space* row then names that
profile rather than showing a menu, because the menu is not what is being used.
*Input transfer* is filled in from the profile when the dialog opens, and from
that moment it is yours to change: whatever it says is what gets used, in the
preview and in the final result. Auto-detect fills it in only when the dialog
opens; a preset never overrides it, so loading a look leaves the curve you are
working with exactly as it was (see *Presets*). Untick auto-detect and both rows become normal
menus that keep whatever you set, which is what you want if you always work in one
space.

*Detected profile* tells you what happened, in one of three ways:

- A profile name with a declared curve. The curve is the closest match the
  plug-in could find, so it can be an approximation. Compare it with *Input
  transfer*, which is the one actually used.
- "(no document profile found)". Your document carries no profile, so the two
  menus decide, and they start at sRGB.
- "(document profile could not be read, N bytes)". A profile arrived that the
  plug-in could not interpret. Some spaces are built differently and fall here,
  scRGB among them. Set the two menus by hand; for scRGB that means Linear.

If you remember one thing: develop into 16- or 32-bit float in ProPhoto RGB
(*ROMM RGB*), leave auto-detect on, and check that *Detected profile* names the
profile you expect.

## Where to read more

- The tooltips. Nearly every control has one, and it names the default and the
  range.
- `hosts/ps8bf/INSTALL.md` covers installing the plug-in in Affinity Photo on
  Windows.
- `docs/PARAMETERS.md` is the same controls written for developers: how settings
  are stored, validated and passed to the engine.
- The upstream spektrafilm OFX plug-in has a long reference guide explaining the
  same engine in a video host:
  <https://github.com/chaert-s/spektrafilm-ofx/blob/main/documentation/spektrafilm_reference_guide.pdf>.
  Several controls in it do not exist here and a few defaults differ, so treat it
  as background rather than as instructions for this plug-in.

Parts of this guide adapt text from that upstream guide, which is licensed under
GPL-3.0-or-later by its authors.
