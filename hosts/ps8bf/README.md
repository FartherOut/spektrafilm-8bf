# hosts/ps8bf — Windows `.8bf` adapter

Shipping host. A Photoshop-format 64-bit filter plug-in (`PluginMain` + a
binary PiPL + a `FilterRecord` ABI + a Dear ImGui/Vulkan modal dialog) that
translates host selectors into the Vulkan GPU renderer (`spektra-core/gpu`).

Scope per `docs/ROADMAP.md` §2.1/§6: stills only, **space-preserving output**
(the render is written back in the document's input colour space instead of
being forced to sRGB), 16-bit primary / 8-bit secondary / 32-bit stretch,
float maths + dither at quantise, the whole selection processed as one
full-frame tile (the renderer tiles internally, and a working set that
exceeds the card's device-local memory spills to host memory).

## Status

> **0.4.0 release cutoff 2026-12-28:** the changelog and version resources are
> updated for the final Windows source bundle. The 0.3.0 release remains the
> latest tagged release until the 0.4.0 MSVC build and in-host sign-off are
> complete.
>
> **0.3.0 released 2026-12-17:** the GPU render path and the Vulkan GUI are
> the shipped paths (cutover 2026-12-09, validated in Affinity Photo on
> Windows 11 with a 48 MP frame), the Effects family (E1-E6) and the film-body
> family (F1: light leaks) are implemented and wired into the dialog, and the
> CPU render path, the byte-parity harness and the data submodules are
> retired. Signed off in-host in Affinity 3.3.4 on Windows (MSVC Release,
> zero warnings); v0.2.0 was released 2026-12-01; v0.1.0 was signed off in
> Affinity Photo on Windows 11 (2026-11-04). Release notes: `CHANGELOG.md`.

Current-state documentation lives in `docs/` (index: `docs/README.md`):
`ARCHITECTURE.md` (layers and data flows), `BUILDING.md` and `TESTING.md`
(both routes, both gates), `PARAMETERS.md` (the parameter contract and
guardrails), `USER_GUIDE.md` (the same controls explained for users rather
than developers), `CONVENTIONS.md` (rules and release process),
`DEVELOPMENT_PLAN.md` (what is proposed next, and what is parked with a
reason). This README stays the adapter-centric technical hub and validation
log.

**Builds and links end-to-end on Linux via mingw-w64** (validation build).
The MSVC shipping build (static CRT, imports only KERNEL32/USER32/GDI32) is
in place and loads in Affinity Photo. The warning baseline on both routes is
zero: the build prints every diagnostic it is given and counts them in its
build report.

Verified on the Linux machine (mingw-w64 GCC 16.2):

- The whole adapter + Vulkan renderer compile and link to `spektrafilm.8bf`
  with zero warnings and zero errors.
- The DLL exports `PluginMain`, embeds the binary PiPL and the GPU assets
  (SPIR-V shader modules, profile-curve tables, spectra LUTs) as RCDATA.
- `FilterRecord` static asserts (`pi/pifilter.h`) pass under the Windows x64
  ABI — all 121 offsets + `sizeof == 608` — against the real SDK header layout.
- `res/resource.rc` compiles with windres *and* llvm-rc; the embedded PiPL is
  byte-identical to `res/pipl.bin`.
- The Vulkan smoke tests and the cross-device headless render test pass
  (`hosts/ps8bf/test/run.sh`, `spektra-core/gpu/test/run_render_test.sh`).

## Layout

```
pi/pi_types.h     minimal PI scalar/handle types (self-contained, no Adobe SDK)
pi/pifilter.h     FilterRecord + Handle/Procs suites + FilterCaseInfo
                   (121 x64 offset static asserts, sizeof == 608)
src/plugin_main.c PluginMain entry, DllMain, selector dispatch, About box
src/params.*      persisted parameter block (host `parameters` Handle),
                  validator, presets field defaults
src/preset.*      preset codec: sf_params_block <-> portable JSON (no disk/Win32)
src/pix_convert.* 8/16/32-bit <-> float sample mapping
src/filter_loop.* selector Start/Continue/Finish bodies over the GPU seam
src/sf_gpu_render.*  C-callable seam: renders the frame through the Vulkan
                     renderer (spektra-core/gpu); the only render path
src/sf_gpu_params.*  parameter bridge: sf_params_block -> RenderParams
src/sf_gpu_resources.cpp  embedded-resource provider (RCDATA -> renderer)
src/sf_gui.*      the sf_run_params_dialog seam + shared document-profile detection
src/sf_gui_imgui.cpp  Dear ImGui + Vulkan parameter dialog (the only backend)
src/sf_vulkan_imgui.cpp / sf_vulkan_win32.cpp / sf_vulkan_tex.cpp
                   Vulkan GUI glue: ImGui Vulkan backend init, Win32 surface,
                   preview texture (the Vulkan device framework itself
                   lives in spektra-core/gpu)
src/sf_preview.*  preview render: whole-image fit + 1:1 crop, both through the
                  GPU renderer; display transform to sRGB for the pane
src/assets_win.c  sf_asset_lookup() over Win32 RCDATA resources
src/icc_profile.c document ICC profile detection (input primaries + curve)
third_party/imgui vendored Dear ImGui v1.93.0 (core + win32 + vulkan backends)
res/resource.rc   PiPL + VERSIONINFO
res/pipl.bin      generated binary PiPL (210 bytes)
res/plugin.def    exports PluginMain
tools/gen_pipl.py emits res/pipl.bin (byte-identical to Adobe Cnvtpipl.exe)
CMakeLists.txt    shipping build (MSVC /MT, x64); runs the generators in
                  spektra-core/gpu/tools/ at build time
build.ps1         MSVC build + stage dist/spektrafilm.8bf (+ LICENSE, THIRD-PARTY-NOTICES.md)
build-mingw.sh    Linux cross build (validation)
build/gen/        generated: stock_lists.h, lens_profiles_generated.h,
                  sf_ofx_stock_order.h, gpu_asset_ids.h, gpu_assets.rc, pipl.bin
```

Lens profiles are source data, not runtime files: one lenswright JSON per single
lens or discrete focal-length family lives in
`spektra-core/gpu/data/lens_profiles/`, and the build generates
`build/gen/lens_profiles_generated.h`. The existing built-in lens table remains
unchanged during the initial JSON integration. The data folder's README records
the schema, searchable family behaviour, exact focal/aperture behaviour and
attribution.

## Building on Linux (cross build, validation)

This produces a working DLL for ABI/logic validation. The *shipping* artifact
must still be produced with MSVC on Windows.

Required packages:

```sh
sudo pacman -S mingw-w64-gcc python
```

The build also generates the GPU profile-curve tables and the spectra LUTs at
build time (`spektra-core/gpu/tools/generate_profile_curves.py`), which needs
`numpy`, `scipy` and `colour-science` importable from the Python it runs.
Point it at an interpreter that has them with `SPEKTRAFILM_GPU_PYTHON` (a venv
with `--system-site-packages` over the distro numpy/scipy plus
`pip install colour-science` works); without it the script fails with a remedy
message:

```sh
cd hosts/ps8bf
SPEKTRAFILM_GPU_PYTHON=/path/to/venv/bin/python ./build-mingw.sh   # -> build/spektrafilm.8bf
```

The script generates the stock lists and the OFX stock order from the vendored
data, regenerates `res/pipl.bin`, generates the profile-curve tables and LUTs,
then compiles the adapter + Vulkan renderer and compiles/links both resource
scripts, and ends with a `== build report ==` (toolchain, source counts,
warnings per diagnostic code, artifact size and sha256, imports, entry point).
The resulting DLL imports the mingw UCRT (not the static CRT); that is fine for
validation and is the only intended difference from the shipping build.

Alternatively, drive the same project through CMake (it also works with the
mingw toolchain, which is how this was validated):

```sh
cmake -S . -B build/x -G "Unix Makefiles" \
      -DCMAKE_SYSTEM_NAME=Windows \
      -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
      -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
cmake --build build/x
```

## Building on Windows (shipping, MSVC)

Prereqs: Visual Studio 2022 or 2026 (any edition — the free **Community**
edition is enough) with "Desktop development with C++", CMake **4.2+** for the
VS 2026 generator (note: VS 2026 18.0 bundles CMake 4.1.1, which does *not*
know that generator — install a current standalone CMake), Ninja (or the VS
generator), Python 3 on PATH with `numpy`, `scipy` and `colour-science`
importable (`pip install numpy scipy colour-science`), because the build
generates the GPU profile-curve tables and spectra LUTs at build time from the
vendored film data. From a normal PowerShell:

```powershell
cd hosts\ps8bf
.\build.ps1                     # Release -> dist\spektrafilm.8bf
                                # (auto-detects the newest installed VS: 2026 > 2022)
.\build.ps1 -Generator "Visual Studio 17 2022"   # pin VS 2022 if both are installed
```

stages `dist\spektrafilm.8bf` with `LICENSE` and `THIRD-PARTY-NOTICES.md`
beside it, then prints a `== build report ==`: generator, CMake and `cl.exe`
versions, the warning count broken out per diagnostic code (the baseline is
zero), the artifact's size and sha256, and the import table (expected:
`KERNEL32.dll`, `USER32.dll` and `GDI32.dll` only — no CRT DLLs, thanks to
`/MT`). GDI32 is ImGui's Win32 backend querying the display DPI through a GDI
DC; the backend adds no other imports of its own (the Vulkan loader and the
DWM chrome are all resolved with `LoadLibrary`).

Nothing is filtered out of that console: CMake, MSBuild, `cl.exe` and
`link.exe` each write their standard output in full, and MSBuild also keeps
the complete log at `build\msbuild.log`. No compiler warning is suppressed on
any route, so the count in the report is the real one.

## PiPL

`res/pipl.bin` is the binary Plug-in Property List Photoshop/Affinity read to
discover the plug-in without executing it. It is generated by
`tools/gen_pipl.py`, which reproduces Adobe's `Cnvtpipl.exe` output
**byte-for-byte** (verified). Properties: Kind `8BFM`, Name "spektrafilm",
Category "Film Simulation", Version, `CodeWin64X86 = "PluginMain"`,
`SupportedModes = RGB`, and 7× `FilterCaseInfo` (inWhiteMat/outStraightData,
filtersLayerMasks + worksWithBlankData). The Category (`catg`) drives the host
menu: Affinity Photo always nests each `.8bf` under a submenu named after it,
with the item labelled by Name, so it must differ from the Name to avoid a
redundant "spektrafilm ▸ spektrafilm"; a descriptive category keeps a single
"spektrafilm" item under a named group (Pixel ▸ Filters ▸ Plugins ▸ Film
Simulation ▸ spektrafilm), the convention G'MIC uses. It is embedded by
`res/resource.rc` as:

```rc
16000   PiPL    "pipl.bin"
```

The bare `PiPL` token (a user-defined resource *type*) is exactly what
`Cnvtpipl.exe` emits and compiles under MS rc.exe, llvm-rc and windres.

> Modern Photoshop also accepts a JSON PiPL embedded as a `JSON`-typed resource
> (`JSON_PIPL JSON "PiPLs.json"`, see the current SDK samples). The binary PiPL
> is still supported by Photoshop and by Affinity Photo; adding the JSON
> resource is a possible future compatibility add-on.

## About the .8bf ABI

A `.8bf` plug-in and its host agree on a binary layout, not on source: the host
fills in a `FilterRecord` struct and calls the exported `PluginMain` with a
pointer to it, so our declaration of that struct has to match Adobe's field for
field, byte for byte, under `#pragma pack(push,4)`. Get one field's type wrong
and everything after it shifts — the plug-in reads image dimensions out of what
is really a function pointer.

This adapter needs **no Adobe downloads**: `pi/pi_types.h` + `pi/pifilter.h`
declare that layout ourselves, from Adobe's published SDK headers as the
reference, and the PiPL is generated locally by `tools/gen_pipl.py`. Only what
a stills filter uses is declared — the six selector calls, the parameter
handle, plane/rect data access, `HandleProcs` / `advanceState` / progress /
abort, and the `'fici'` PiPL constants; the PICA suites are deliberately
absent. 121 `SF_OFF(field, n)` asserts pin `offsetof(FilterRecord, field)` to
the published offsets at compile time, so a layout mistake breaks the build
instead of corrupting pixels. The layout was cross-checked against the
published `pluginsdk/photoshopapi/photoshop/PIFilter.h`, which uses
`#pragma pack(push,4)` — matching our `pack(4)`.

Adobe's published headers, samples and `Cnvtpipl.exe` are mirrored in the
`AdobeDocs/photoshop-cpp-sdk` GitHub repo under a proprietary Adobe SDK
licence. They served only as a public reference for the ABI; **no Adobe SDK
files are vendored or distributed** in this GPL-3.0-or-later project, and none
is needed to build.

Older notes here called this a "clean-room re-derivation". *Clean-room* is the
term of art for an implementation written by someone kept away from the
original, which overstates it: what happened is the ordinary route to
interoperability — the documented layout was re-declared from its published
description, and only the parts a stills filter needs were written down. The
claim that matters is the same either way: no Adobe code in the tree, nothing
Adobe-licensed to pass on.

The About selector deserves a note of its own: the plug-in has two About
surfaces — the modal behind the About button in its window, and the minimal
host-side box the `filterSelectorAbout` selector draws — and Affinity never
asks for the second. What each shows, and how to force it anyway:
`docs/ABOUT_BOXES.md`.

## Licence and notices

This project's own code is **GPL-3.0-or-later** ([`LICENSE`](../../LICENSE));
every file it writes carries that as an SPDX line. What the plug-in embeds or
derives from, and what each of those licences asks to have reproduced, is
collected in [`THIRD-PARTY-NOTICES.md`](../../THIRD-PARTY-NOTICES.md): the
Vulkan GPU renderer and parameter bridge, derivative works of the spektrafilm
OFX plug-in (GPL-3.0-or-later); the film and paper data, vendored unmodified
(© Andrea Volpato — a GPL v3.0-era snapshot, the spectral LUT additionally
CC BY-SA 4.0; the About modal shows his attribution, because his licence names
an app's About screen as a place it belongs); and Dear ImGui (MIT, vendored
under `third_party/imgui`). `build.ps1` stages `LICENSE` and
`THIRD-PARTY-NOTICES.md` into `dist\` next to the `.8bf`, so the notices travel
with the binary.

## Parameter dialog

A single dialog sits behind the `sf_run_params_dialog` seam in `src/sf_gui.c`.
It edits the `sf_params_block` directly, so a filter invocation round-trips
through the same block the render consumes. The original Win32 template dialog
was retired (see `docs/GUI_ROADMAP.md`); the only backend now is Dear ImGui +
Vulkan.

`src/sf_gui_imgui.cpp` draws the whole dialog with the vendored Dear ImGui
v1.93.0 (`third_party/imgui`) through its stock `imgui_impl_win32` +
`imgui_impl_vulkan` backends. It creates a native-framed top-level window
(client area fully ImGui-drawn) with its own modal message loop, and renders on
demand (when input arrives or state changes), so an idle dialog costs nothing.

- **Live preview** as an RGBA8 Vulkan image, produced by the GPU renderer
  through `sf_preview` (fit / 1:1 crop, with 1:1 panning).
- **Every numeric setting is a slider** with an editable buddy box (min/max
  from the parameter range, reset value = the block default); a middle- or
  right-click on the slider resets it to the default, and every control has a
  hover tooltip (including its default and range). With the cursor over a
  slider, the mouse wheel nudges the value (1% of the range per notch, Shift
  for 0.1%) instead of scrolling the pane; the pane still scrolls when the
  wheel is over empty space. The preview waits for the gesture to end rather
  than for a pause in it: a slider held under the button renders nothing until
  the button is released, and a rolling wheel renders once the rolling stops.
- **Settings are grouped** into collapsible sections in pipeline order:
  Presets, Colour Management, Engine, Film, DIR Couplers, Print, Film Plane,
  Halation, Diffusion, Grain, Scanner, Camera Filters, Effects. The Effects
  group is a hierarchy: an "Effects" collapsing header, two category
  subgroups (*Lens effects*, *Camera body effects*), and one collapsible
  section per effect with an enable checkbox first; the rows under a disabled
  effect are greyed out with `ImGui::BeginDisabled`.
- **Theme.** A flat, modern dark/light style; dark is the default. Switch it
  with the *Theme* button in the header or
  `SPEKTRAFILM_GUI_THEME=dark|light`.
- **Keyboard.** Tab and the arrows move focus, Esc cancels. No key applies the
  settings: OK and Cancel are outside keyboard focus, so applying the dialog
  always takes a click on OK, on Cancel, or on the title-bar X. In a number
  field, Enter or Tab finishes that field only.
- **Windows 11 chrome.** Rounded frame corners and a theme-matched immersive
  title bar via `DwmSetWindowAttribute`. Per-monitor DPI changes are handled
  (`WM_DPICHANGED` rescales the style and the per-monitor font size between
  frames).
- **Import guard.** The Vulkan loader (`vulkan-1.dll`) and `dwmapi.dll` are
  reached through `LoadLibrary`, so the shipping `.8bf` statically imports only
  KERNEL32/USER32/GDI32.

### Presets

The **Presets** group (first group in the settings pane) saves a whole look and
brings it back:

- **Save / Load / Delete** act on the name in the *Name* field; picking an entry
  from the *Preset* combo fills that field. Saved looks live in
  `%APPDATA%\spektrafilm\presets\<name>.json` and are found by `FindFirstFile`.
  The name is sanitised for the filesystem (letters, digits, space, `-`, `_`,
  `(`, `)`; reserved device names like `CON` get a `_` prefix), and both load
  and delete sanitise too, so `..\..` is a no-op rather than a traversal.
- **Copy / Paste** move a look through the clipboard as preset text, so it can
  be shared, pasted into a message, or kept in a document next to the edit.
  Copy publishes the *current* settings, not the selected file.
- **Defaults** restores `sf_params_init` (the factory look).

The JSON itself is produced by `src/preset.c` (`preset.h`), a pure codec with no
disk or Win32 in it. It is a flat object:

```json
{
  "format": "spektrafilm-preset",
  "version": 1,
  "name": "Punchy Portra",
  "params": {
    "film": "kodak_portra_400",
    "paper": "kodak_2383",
    "exposure_ev": -0.65,
    "grain_particle_scale": [1.25, 1, 0.75]
  }
}
```

Three properties are worth knowing:

- **Exact.** A number is written in the shortest decimal form that reads back
  bit-exact, so loading a preset never nudges a value. Both directions are
  locale-proof — the separators are swapped around `strtod`/`snprintf` rather
  than by touching the process locale, which the host owns.
- **Portable.** `film`/`paper` are stock *stems*, not indices, so a preset
  survives the stock list being reordered or extended; a stock that has since
  left the list keeps the default instead of producing an out-of-range index.
- **Tolerant in both directions.** Keys this build does not know are ignored
  (a preset from a later build still loads), and a value that cannot be
  represented — a string where a number goes, `1e400`, a fractional integer —
  keeps the default rather than inventing one. Only the structure is strict:
  foreign JSON, a missing `format`, an unknown `version` or a malformed object
  is refused outright, leaving the block untouched.

Fields that are *not* written, because they describe a document or a frame
rather than a look: the block header (`magic`/`version`), the document-derived
input matrix (`input_custom_*`), the host-metered `auto_exposure_ev` and the
trailing padding. A field added to `sf_params_block` must be added to the field
table in `preset.c` or presets keep the block default for it (see the note in
`params.h`).

### Startup failure

If the Vulkan loader cannot be found or a usable Vulkan device cannot be created
(no ICD installed, or the device fails to initialise), `sf_gui.c` shows an error
message and cancels the filter rather than running with no UI. There is no
native fallback and no CPU fallback (decision D2): the Vulkan renderer is the
only render path.

### Shared details

Things worth knowing:

- **Display names.** The film/paper combos show the profile's own name
  ("Kodak Portra 160"), not the on-disk stem (`kodak_portra_160`). The label
  arrays are generated into `stock_lists.h` by
  `spektra-core/gpu/tools/gen_stock_lists.py` from the vendored data and stay
  index-aligned with the renderer's stock tables, so the persisted `*_index`
  values are unaffected.
- **DIR coupler controls.** `Amount` and the same/inter-layer `Inhibition`
  values scale the coupler model directly. The spatial `Diffusion (um)` is the
  caller-side blur; what it does at an edge is measured in
  `docs/DIR_COUPLER_EDGE_FINDINGS.md`.
- **Live image preview.** The dialog runs from `filterSelectorContinue` (the
  `gmic-8bf` pattern), *after* the host has handed over the selection, so the
  `Preview` box shows the user's own image rendered through the same Vulkan
  renderer as the final render. Two view modes (radio buttons):
  - **Whole image** (default) — supersampled: the frame is downsampled to up
    to 2x the control size, rendered at that resolution with the pixel pitch
    scaled to match, and the *rendered result* is shrunk to the control, so
    halation sources and grain survive the shrink and the look closely matches
    the final render.
  - **1:1 crop** — the control-sized region at native pixel scale, centred on
    the pan point (drag to move); every preview pixel matches the full render
    at 100% zoom. The spatially exact view.

  Re-renders are debounced: 120 ms after a change that arrives as a single
  edit (a committed number field, a dropdown, a reset), and about 0.7 s after
  the last mouse-wheel notch, so a rolling wheel renders once the rolling
  stops. A slider held under the mouse button defers the render until the
  button is released, however often the pointer pauses on the way. The 1:1 pan
  drag is debounced the same way and by the same rule: every frame of it
  re-arms the 120 ms wait, so the crop moves under the cursor at once and the
  pixels follow when the drag stops.

### Diagnostics

Every `PluginMain` selector appends a line to `%TEMP%\spektrafilm.log` (path set
in `plugin_main.c`, written through `filter_loop.h` helpers). The first selector
in a process also writes a banner — product/version, a build stamp
(`SF_BUILD_STAMP`, `__DATE__ __TIME__` unless overridden), the process id and
the full path of the DLL the host loaded (`GetModuleFileName`). So merely
opening the filter's dialog creates the file, and a stale install is immediately
visible from the banner's path/stamp.

Each line records who was called and what the host passed (`filterRect` /
`filterRect32`, whether `inData`/`outData` were supplied and their row bytes,
depth/mode, and the rect/tile rendered). If a host rejects the filter with
"host supplied no pixel buffer", this log is the first thing to check: it shows
which rect family carried the selection, whether the host copied the source
into `outData` only, and whether the `PULL` fallback ran.

### Pixel handshake (Affinity Photo)

Photoshop pre-fills `inData`/`outData` before `filterSelectorContinue`.
**Affinity Photo does not** — it only fills the tiles a plug-in asks for
through `AdvanceStateProc`, which is why the known-good `gmic-8bf` requires
`advanceState != nullptr` and drives its whole read/write through it. The loop
supports both: if the host hands over buffers on Continue it uses them as
before (one full-selection tile); if it hands back neither buffer it falls back
to the pull model — gather the selection plane-by-plane in host-sized tiles,
render the whole frame once (the renderer tiles internally, so there are no
seams), then write it back plane by plane.

## Render path

`filter_loop.c` owns Start/Continue/Finish. The whole selection is requested as
**one tile** - the DIR-coupler blur and the other spatial passes are
full-frame, and tiling them without radius padding would seam; the GPU renderer
does its own internal tiling (with overlap margins) to fit large images in
VRAM, so the host sees a single tile and the result is seamless. The sequence
in Continue:

1. pull the tile (`planeProc`/`pixelData`, 32-bit coordinates when offered),
2. decode to interleaved float RGB (`pix_convert.c`),
3. measure auto exposure on the still-encoded frame when enabled, storing the
   EV into `auto_exposure_ev`,
4. run the dialog hook (below) exactly once, before rendering,
5. render through `sf_gpu_render_frame()`, which expands the tile to the
   renderer's RGBA float32, projects the parameter block onto `RenderParams`
   (`sf_gpu_params.cpp`) and renders (`sf_gpu_render.cpp`),
6. encode back and scatter into the host's output planes; alpha and extra
   planes ride through as a memcpy.

The dialog hook (`sf_filter_set_dialog_hook`) is the seam that makes preview
and render share one code path: `plugin_main.c` installs `sf_dialog_bridge`,
which opens the ImGui window over the decoded frame and, on OK, writes the
edited block back into the host's Handle (growing it if the host stored a
smaller older one).

The renderer's pass order, in pipeline order:

```
film exposure -> [E2 distortion warp] -> [E3 bokeh gather, incl. E6 swirl] ->
[E4 chromatic aberration] -> [E5 coma] -> E1 film gate + vignette
-> [film body in-camera: F1 light leaks]
-> halation -> camera diffusion -> curve develop (H&D)
-> [DIR coupler blur] -> grain -> print exposure -> print diffusion -> print
develop -> scan -> [scanner glare/blur/unsharp/finalise]
-> format convert to the output space
```

The bracketed stages run only when enabled. The lens passes (E2-E5, then E1)
sit between the exposure pass and the film body, in place on the film raw
buffer: the lens acts on the camera light, and everything the film stage adds
afterwards is left unwarped. E2-E5 are not point-wise: each reads the
destination through its map into a tile-local scratch buffer and a copy-back
dispatch returns it, joining the renderer's spatial-radius estimate for
tiling. Sequential lens gather radii are summed in the active-region budget,
and crop windows retain overlap from the full source view. A single uniform
zoom after E2-E5 covers the shared lens sampling bounds before E1; it does not
alter the individual lens algorithms. The in-camera film-body pass (F1 light
leaks) is point-wise and acts on the film raw buffer in the exposure domain,
after the lens passes and
before halation/develop. Process negative
(`finalProcessNegative`) skips the exposure and film stages: the lens group
keeps the destination buffer after the print/scan chain and E1 works in the
display-encoded domain. It renders through the generated neutral paper
weighting.

## Parameter surface

One flat block (`params.h`, magic `'SFP1'`, version 36) is the single source of
truth shared by the GUI, the host-persisted Handle, presets and the clipboard.
`sf_params_validate()` rejects anything out of range with a distinct code (see
`docs/PARAMETERS.md`); `sf_gpu_params.cpp` maps it onto the renderer's
`RenderParams`. The film-body fields and the later additions (k3, the fitted
gate extents, the astigmatic stretch) live in `effectsParams` (float buffer
slots 66-77). Optional native-image geometry occupies slots 78-82, light-leak
clipping occupies slot 83 and the shared lens overscan scale occupies slot 84,
so `kCoreEffectsParamCount` is 85; seeds are unvalidated.

### Processing mode

`process_mode` has three dialog entries and three renders. **Print simulation**
is the default: develop the film and scan it. **Scan negative** skips the print
(`scan_film`). **Process negative** is a distinct GPU path: it prints the
processed negative through generated neutral paper weighting
(`makeProcessNegativePaperWeights`, `SpektraVulkanRenderer.cpp`) from the
negative's light, skips the film texture stages (grain, halation, diffusion,
DIR couplers) and uses its own neutral print weighting; its paper response stays
on the Hanatos spectra even when Arctic 2026 or Athanor 2027 drives the exposure
path (neither reflectance LUT has a printer-weight consume path). The old claim that
Scan negative and Process negative render identically was true only of the
retired CPU engine; the GPU renderer implements mode 2 as its own path
(`sf_gpu_params.cpp` maps it straight through).

### RGB→raw method

`rgb_to_raw_method` selects how the linear input RGB is turned into the spectral
sensitivity the film exposes. Five entries, in combo order: **Hanatos 2025**
(the per-profile bandpass applied to the camera-filtered sensitivities),
**Mallett 2019** (a 3×3 matrix on linear sRGB, built from the colour-science
basis at build time), **Hanatos 2026** (default — the erf4 adaptation window
folded into the film sensitivities), **Arctic 2026 (beta)** (the
reflectance-based upsampler, beta04), and **Athanor 2027** (the D65
reflectance-based upsampler by Paulo Cunha Martins / Alchemy Color).

## Validation status

Pieces that are re-verified on Linux (`./build-mingw.sh`, then
`./hosts/ps8bf/test/run.sh`, then
`SPEKTRAFILM_GPU_PYTHON=... spektra-core/gpu/test/run_render_test.sh`) as of
the most recent update:

- [x] `build-mingw.sh` generates the stock lists, the PiPL, the profile-curve
      tables and the spectra LUTs from the vendored data, and links cleanly
      (`PluginMain` present, zero warnings, zero errors).
- [x] The Vulkan smoke tests pass: compute framework, GUI framework (X11
      surface), ImGui + Vulkan backend, preview-texture upload. Each skips
      (exit 0) when no Vulkan runtime or display is present, so the gate stays
      green on Vulkan-less machines; a genuine failure still fails the gate.
- [x] The headless render test passes on both GPUs of the development machine
      (NVIDIA and AMD), in every mode: copy, full, space, effects, distortion,
      bokeh, pitch, chromatic, coma, swirl, tiling, lenscrop, overscan, film,
      softgate, Athanor print/scan-negative (including saturated probes), and
      process-negative/Athanor process-negative diagnostics.
      It compiles all sixteen GLSL shaders with `glslc` and regenerates the profile
      curves from the vendored data first, so a shader or data change cannot hide
      behind a stale artefact.
- [x] The mingw and MSVC builds both report zero warnings and zero errors;
      nothing is suppressed on any route.
- [x] The shipping import allow-list holds: KERNEL32/USER32/GDI32 only (the
      mingw validation build additionally imports the mingw UCRT, by design);
      `build.ps1` enforces it with `dumpbin` and fails the build on a stray
      static Vulkan import.

Validated on Windows (user reports, latest with full `build.ps1` logs on
VS 2026):

- [x] **Toolchain.** The default is Visual Studio 2026 (v145 / MSVC 14.5x,
      generator "Visual Studio 18 2026", CMake >= 4.2). VS 2022 (MSVC 19.44,
      Windows SDK 10.0.26100) stays available via `-Generator "Visual Studio
      17 2022"`.
- [x] **Phase 4 cutover in Affinity Photo on Windows 11 (2026-12-09):** the
      GPU render and the Vulkan GUI are the shipped paths; a 48-megapixel frame
      renders in-host in about 9-10 seconds at ~6.9 GB VRAM, the dialog, the
      preview and the apply path all work end-to-end.
- [x] **0.3.0 in-host sign-off (2026-12-17):** built from the release bundle
      with MSVC 19.51.36260.0 (VS 2026 generator): zero warnings, zero errors,
      imports KERNEL32/USER32/GDI32 only, notices staged with the artifact.
      Loaded in Affinity 3.3.4 on Windows and verified with defaults, including
      the opening preview after the first-frame input-matrix fix.
- [x] **In-host in Affinity on Windows 11** (earlier releases): the About popup
      keeps its fixed size and Esc closes only the modal; the plug-in appears
      once, under Pixel ▸ Filters ▸ Plugins ▸ Film Simulation ▸ spektrafilm;
      capture behaviour, undo/redo/cancel and selection handling verified;
      keyboard and number-field behaviour, slider/wheel preview timing, the
      factory look and the 1:1 crop all verified in-host.
- [x] **Version resource read back from the artifact** — in Explorer's Details
      tab, or `(Get-Item .\dist\spektrafilm.8bf).VersionInfo | Format-List *`:
      `ProductName` `spektrafilm-8bf`, `FileDescription`
      `spektrafilm film simulation filter`, `CompanyName` `spektrafilm`,
      `FileVersion` and `ProductVersion` matching the release,
      `OriginalFilename` `spektrafilm.8bf`.

Still open (cannot be closed on Linux; tracked as items in
`docs/DEVELOPMENT_PLAN.md`):

- [ ] OFX golden-image reference check (optional; item 5 of the plan).
