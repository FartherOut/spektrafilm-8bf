> [!NOTE]
>
> This is a 100% AI agent coded project (except parts of this readme), developed on local hardware running open weights models in OpenCode.

# spektrafilm-8bf

spektrafilm-8bf is a film-simulation plug-in for Affinity (by Canva) and
other hosts that load Photoshop 8BF plug-ins. It
simulates the full photochemical chain: exposure, film development, print
exposure, scanner optics and grain, on a Vulkan GPU renderer, plus a family of
lens and film-body effects (distortion, vignette, bokeh, chromatic aberration,
coma, Petzval swirl, light leaks).

The core framework comes from the spektrafilm project and its darktable
implementation, and the GPU render path is a port of the spektrafilm OFX
renderer, extended here with the lens and film-body effects families. The
other projects listed below are references and inspiration for building and
improving our own.

## Installing a release

1. Download `spektrafilm-8bf-vX.Y.Z-win-x64.zip` from the
   [releases page](https://github.com/FartherOut/spektrafilm-8bf/releases) and
   unpack it. The zip holds `spektrafilm.8bf`, `LICENSE` and
   `THIRD-PARTY-NOTICES.md`
2. Copy `spektrafilm.8bf` into the host's plug-in folder. In Affinity v3 that
   is `%USERPROFILE%\.affinity\Affinity\3.0\Plugins\` (a hidden folder); in
   Affinity Photo 2, `C:\Program Files\Affinity\Photo 2\Plugins\`. Any other
   folder works if you add it to the host's plug-in search paths.
3. In Affinity: Edit → Preferences → Photoshop Plug-ins, enable "Allow
   'Unknown' plugins to be used", then restart the host. The filter then sits
   under Pixel → Filters → Plugins → Film Simulation → spektrafilm.

The plug-in is self-contained: no .NET, no VC++ redistributable. It does need a
Vulkan-capable GPU, because the render runs on the GPU. The full procedure,
including uninstall, is in [`hosts/ps8bf/INSTALL.md`](hosts/ps8bf/INSTALL.md).

## Building the plug-in

What a Windows build needs:

- **Operating system:** Windows 10 or 11, 64-bit.
- **Compiler:** Visual Studio 2022 or 2026, any edition (Community is fine),
  with the "Desktop development with C++" workload.
- **CMake:** 4.2 or newer for the VS 2026 generator; older CMake is fine for
  the VS 2022 generator or Ninja. VS 2026 18.0 bundles CMake 4.1.1, which
  does not know the 2026 generator, so install a current standalone CMake.
- **Python:** Python 3 on PATH with `numpy`, `scipy` and `colour-science`
  importable (`pip install numpy scipy colour-science`). The build generates
  the GPU profile-curve tables and the spectra LUTs from the vendored film
  data at build time; everything else the DLL carries comes from
  generators with no third-party dependencies.

Then, from a PowerShell prompt:

```powershell
cd hosts\ps8bf
.\build.ps1
```

The plug-in is the single file `dist\spektrafilm.8bf`, staged with `LICENSE`
and `THIRD-PARTY-NOTICES.md`. For installing it in Affinity see
[`hosts/ps8bf/INSTALL.md`](hosts/ps8bf/INSTALL.md); for the build in detail,
including the Linux validation route, see [`docs/BUILDING.md`](docs/BUILDING.md).

## GUI

GUI is made with Dear ImGui, drawn on the Vulkan backend
alongside the renderer. Preview on the left, settings on the right.

![Example of the spektrafilm GUI with a preview of a raw photo.](img/readme/gui_screenshot.png)

*Sample photo: [Signature Edits free raw files](https://www.signatureedits.com/free-raw-photos/).*

**Preview.**
Select a pixel layer in the editor and start the plug-in. spektrafilm shows a preview rendered through the same pipeline as the final render, so what you see is what you get. Two view modes: *Whole image*
(supersampled, so grain and halation survive the shrink) and *1:1 crop*
(native pixel scale, drag to pan).

**Settings.** Collapsible groups, in pipeline order:

| Group | What it holds |
|---|---|
| Presets | Save, load and delete named looks, copy or paste a look as text, restore the factory look (Kodak Ektar 100 on Kodak Ektacolor Edge). |
| Colour Management | Processing mode, scan negative, input colour space and transfer curve, auto-detect of the document profile, RGB-to-raw method, experimental colour adaptation. |
| Engine | LUT size and pixel pitch: accuracy versus speed. |
| Film | Stock (20 profiles), film format, exposure and auto-exposure with its meter, push/pull, bleach bypass, leuco coupling, film gamma. |
| DIR Couplers | The colour-coupler diffusion model: amount, inhibition, per-channel gammas, diffusion tail. |
| Print | Paper (8 profiles), print exposure and auto-exposure, shadow and highlight shape, print gamma and bleach bypass, C/M/Y filter shifts, preflash. |
| Film Plane | The enlarger: scale of the film plane and a pan of the grain window, which moves the grain pattern only, never the picture. |
| Halation | Highlight boost and red scatter around bright edges, with per-channel strength and sigma. |
| Diffusion | Camera-side and print-side diffusion (Black Pro-Mist, Glimmerglass, Pro-Mist, CineBloom). |
| Grain | Film grain: model, amount, saturation, micro structure, particle area, per-channel particle and uniformity, sub-layer scales. |
| Scanner | Scanner lens blur, unsharp mask, MTF50, glare, black and white levels. |
| Camera Filters | UV and IR filtering with a cut-off wavelength and an amplitude knob. |
| Effects | Ten built-in lens profiles and three lenswright JSON records (five selectable variants), with exact aperture packages, over the lens effects (distortion, vignette, bokeh, chromatic aberration, coma, Petzval swirl), plus camera-body effects (film gate, light leaks). |

Every numeric setting is a slider with an editable number box: hover anything
for a tooltip naming its default and range, middle- or right-click a slider to
reset it, use the mouse wheel to nudge it.

What every one of those groups does, in detail, is
in [`docs/USER_GUIDE.md`](docs/USER_GUIDE.md).

## Workflow tips

- The plug-in works best on a raw/DNG image that has had as little processing
  done to it as possible before developing.
- Adjust exposure while developing so that neither highlights nor shadows clip;
  the flatter the image going in, the more the simulation has to work with.
- For best results, develop into a 16-bit or 32-bit float image in ProPhoto RGB
  (ROMM RGB in Affinity). The data does not have to be
  linear, because the input is linearised with the document's own transfer curve.
- *Auto-detect input profile* in the Colour Management group is on by default.
  The document's ICC profile then supplies the input primaries, and *Input
  transfer* starts at the curve that profile declares, which you can still
  override by hand. With auto-detect off, or when the document carries no usable
  profile, the two menus decide and the input is assumed to be sRGB.

## Performance

The renderer is GPU-resident: a 48-megapixel image renders in about ten seconds
on an Nvidia RTX 3060. The render is tiled, and where the working set exceeds
the card's VRAM it spills to host memory rather than shrinking the tiles, so
very large images keep their quality and are bounded by memory, not by the CPU.
The spill keeps the render going, but once the working set leaves the card's
VRAM for system RAM the render speed drops noticeably.

## Projects used and referenced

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
- Athanor 2027 <https://github.com/alchemy-color/athanor> - Paulo Cunha Martins /
  Alchemy Color reflectance table, vendored unmodified under CC BY-SA 4.0; no
  solver code is included.
- lensfun <https://github.com/lensfun/lensfun> - the measured lens
  coefficients behind the built-in lens profile library (database data, CC
  BY-SA 3.0); its radial distortion, TCA and vignetting models are reimplemented
  here, the library itself is not linked.
- lenswright (FartherOut/lenswright) - profile digitisation, fitting and
  provenance; its version 1 JSON records are used under CC BY-SA 4.0.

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

The rest of the lens effects are standard lens-design optics with no single
source paper: Seidel and Zernike aberration theory for the coma, Petzval field
curvature for the swirl, the cos^4 falloff law and superellipse gates for the
vignette, and the radial undistortion and TCA models fitted to the lensfun
database's measured coefficients.

`SOURCES.md` is the authoritative per-effect and per-source ledger; this
section is a curated highlight and the two are kept in step.

Full provenance and licences: `SOURCES.md` and `THIRD-PARTY-NOTICES.md`.
