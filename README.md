> [!NOTE]
>
> This is a 100% vibe coded project (except parts of this readme), developed on local hardware running open source models in OpenCode.

# spektrafilm-8bf

spektrafilm-8bf is a film-simulation plug-in for host applications such as
Affinity (by Canva) and other Adobe Photoshop-compatible applications. It
simulates the full photochemical chain: exposure, film development, print
exposure, scanner optics and grain, on a Vulkan GPU renderer, plus a family of
lens and film-body effects (distortion, vignette, bokeh, chromatic aberration,
coma, Petzval swirl, light leaks, dust and scratches, sprocket holes).

The core framework comes from the spektrafilm project and its darktable
implementation; the other projects listed below are references and inspiration
for building and improving our own. This is a stand-alone project, not a port
of any upstream plug-in.

## Build requirements

Windows 10 or 11 (64-bit), Visual Studio 2022 or 2026 (any edition, with the
"Desktop development with C++" workload), CMake >= 4.2, and Python 3 with
numpy, scipy and colour-science on PATH (the build generates the GPU asset
tables from the vendored film data at configure time). Then:

```powershell
cd hosts\ps8bf
.\build.ps1
```

The plug-in is the single file `dist\spektrafilm.8bf`. For installing it in
Affinity see [`hosts/ps8bf/INSTALL.md`](hosts/ps8bf/INSTALL.md); for the build
in detail see [`docs/BUILDING.md`](docs/BUILDING.md).


## GUI

GUI is made with Dear ImGui (v1.93.0, vendored), drawn on the Vulkan backend
alongside the renderer. Preview on the left, settings on the right, OK and
Cancel along the bottom.

![Example of the spektrafilm GUI with a preview of a raw photo.](img/readme/gui_screenshot.png)

*Sample photo: [Signature Edits free raw files](https://www.signatureedits.com/free-raw-photos/).*

**Preview.** Your own image, rendered through the same pipeline as the final
render, so the box shows what OK writes back. Two view modes: *Whole image*
(supersampled, so grain and halation survive the shrink) and *1:1 crop*
(native pixel scale, drag to pan). The preview waits for the gesture to end: a
slider renders when you release the mouse button, a rolling wheel renders once
the rolling stops.

**Settings.** Collapsible groups, in pipeline order:

| Group | What it holds |
|---|---|
| Presets | Save, load and delete named looks, copy or paste a look as text, restore the factory look (Kodak Ektar 100 on Kodak Ektacolor Edge). |
| Colour Management | Processing mode, input colour space and transfer curve, auto-detect of the document profile, RGB-to-raw method. |
| Engine | LUT size and pixel pitch: accuracy against speed. |
| Film | Stock (20 profiles), film gauge, exposure, push/pull, bleach bypass, leuco coupling, film gamma. |
| DIR Couplers | The colour-coupler diffusion model: amount, inhibition, per-channel gammas. |
| Print | Paper (8 profiles), C/M/Y timing, print exposure, shadow and highlight shape, preflash, printer points. |
| Film Plane | The enlarger: crop, scale and pan of the image within the frame. |
| Halation | Highlight boost and red scatter around bright edges. |
| Diffusion | Camera-side and print-side diffusion (Black Pro-Mist, Glimmerglass, Pro-Mist, CineBloom). |
| Grain | Film grain: amount, clumping, granularity, sub-layer scales, per-channel controls. |
| Scanner | Scanner lens blur, unsharp mask, MTF50, glare, black and white levels. |
| Camera Filters | UV and IR filtering with the cut-off wavelength. |
| Effects | Lens effects (vignette, distortion, bokeh, chromatic aberration, coma, Petzval swirl), camera-body effects (film gate, light leaks) and film handling (dust and scratches, sprocket holes). |

Every numeric setting is a slider with an editable number box: hover anything
for a tooltip naming its default and range, middle- or right-click a slider to
reset it, use the mouse wheel to nudge it. Tab and the arrows walk the
controls and Esc cancels; no key applies the settings, because OK and Cancel
are deliberately outside keyboard focus. Dark is the default theme, the
*Theme* button switches to light.

What every one of those groups does, in plain language and in dialog order, is
in [`docs/USER_GUIDE.md`](docs/USER_GUIDE.md).

## Workflow tips

- Hover over the widgets and controls to see a helpful tooltip.
- The plug-in works best on a raw/DNG image that has had as little processing
  done to it as possible before developing.
- Adjust exposure while developing so that neither highlights nor shadows clip;
  the flatter the image going in, the more the simulation has to work with.
- For best results, develop into a 16-bit or 32-bit float image in ProPhoto RGB
  (ROMM RGB in Affinity). Float keeps the headroom; the data does not have to be
  linear, because the input is linearised with the document's own transfer curve.
- *Auto-detect input profile* in the Colour Management group is on by default.
  The document's ICC profile then supplies the input primaries, and *Input
  transfer* starts at the curve that profile declares, which you can still
  override by hand. With auto-detect off, or when the document carries no usable
  profile, the two menus decide and the input is assumed to be sRGB.

## Performance

The renderer is GPU-resident: a 48-megapixel image renders in about ten seconds
on the project's test machine, and the whole image plus its working buffers
stay well inside 8 GB of VRAM. Very large images are bounded by VRAM, not by
the CPU.

## Original projects used and referenced

Inspiration and provenance (the full per-source ledger is `SOURCES.md`):

- spektrafilm <https://github.com/andreavolpato/spektrafilm> - the original
  model and film data this project's profiles descend from.
- spektrafilm OFX <https://github.com/chaert-s/spektrafilm-ofx> - the Vulkan
  compute renderer and its shaders, ported and extended here.
- darktable <https://github.com/darktable-org/darktable> - the spektra stage
  this project's core framework comes from (historically; the vendored tree
  has since been removed).
- darktable-spektrafilm <https://github.com/darktable-org/darktable-spektrafilm>
  - the film-pack lineage behind the vendored data.
- spektrafilm-rs <https://github.com/turbasvin/spektrafilm-rs> - an
  independent spektrafilm implementation, consulted.
- vkdt <https://github.com/hanatos/vkdt> - origin of the Hanatos sensitivity
  model.

Built with and consulted:

- Dear ImGui <https://github.com/ocornut/imgui>
- gmic-8bf <https://github.com/0xC0000054/gmic-8bf>
- Photoshop C++ SDK headers, mirrored at <https://github.com/AdobeDocs/photoshop-cpp-sdk>

## References / scientific background

The lens effects are modelled on published work where it exists:

- LensStyle: a neural-forward-model study of lens artefacts
  (arXiv 2609.04939, ECCV 2026), used for the aperture forward model
  (donut obstruction, energy-conserving kernel normalisation) and the
  cat-eye aperture clip.
- The film-damage models follow Ivanova, Williamson and Henderson,
  "Simulating analogue film damage" (Computer Graphics Forum 42(2), arXiv
  2302.10004), and the AbsoluteDegradation scratch model (arXiv 2607.02131).

The rest of the lens effects are standard lens-design optics with no single
source paper: Seidel and Zernike aberration theory for the coma, Petzval field
curvature for the swirl, the cos^4 falloff law and superellipse gates for the
vignette, and the lensfun projection formulae for the distortion types.

`SOURCES.md` is the authoritative per-effect and per-source ledger; this
section is a curated highlight and the two are kept in step.

Full provenance and licences: `SOURCES.md` and `THIRD-PARTY-NOTICES.md`.
