# Architecture

Status: **current-state, 2026-12-28.** Describes the tree at the 0.4.0 release
cutoff. The latest tagged release remains 0.3.0 until the Windows validation is
complete. Historical design records live in the dated roadmaps in this folder.

spektrafilm is a Photoshop-compatible `.8bf` stills filter for Windows x64
(primary host: Affinity Photo) that renders spectral film simulations on a
Vulkan GPU renderer. Two layers:

```
hosts/ps8bf/          the .8bf adapter (Win32, ImGui+Vulkan dialog)
spektra-core/gpu/     the Vulkan renderer: dynamic loader, device framework,
                      the ported OFX compute renderer, the shaders, the
                      build-time generators and the vendored film data
```

The CPU render path is retired: the GPU renderer is the source of truth, and
the parameter bridge (`hosts/ps8bf/src/sf_gpu_params.cpp`) is the only path
from the settings block to the engine. The film data is vendored under
`spektra-core/gpu/data/spektrafilm/`. The lenswright JSON records are vendored
separately under `spektra-core/gpu/data/lens_profiles/` and compiled into the
host at build time. The ten vendored OFX compute shaders plus the own Effects
and film-body passes live under `spektra-core/gpu/shaders/`, and the GPU asset
tables are generated at build time from that data.
`spektra-core/sim_port/` keeps only `sp_color.c` (the colour-space maths both
sides share); the vendored darktable tree is gone.

## The .8bf contract

The host fills a `FilterRecord` struct and calls the exported `PluginMain`
with a selector (`hosts/ps8bf/src/plugin_main.c`): About (0), Parameters (1),
Prepare (2), Start (3), Continue (4), Finish (5). The layout is declared
locally in `pi/pi_types.h` + `pi/pifilter.h` (no Adobe SDK needed) and pinned
by 121 `SF_OFF` offset asserts. The PiPL resource (`res/pipl.bin`, generated
by `tools/gen_pipl.py`) tells the host what the plug-in is without executing
it. Every selector call appends to `%TEMP%\spektrafilm.log`, banner first,
with the module path the host actually loaded - the first thing to read when a
fix "does not take".

`filterSelectorParameters` only ensures a valid settings block exists in the
host's parameters Handle. The dialog does not run there: a preview of the
user's image needs pixels, which the host only hands over during the
Start/Continue loop.

## Render path (final pixels)

`filter_loop.c` owns Start/Continue/Finish. The whole selection is requested
as **one tile** - the DIR-coupler blur and the other spatial passes are
full-frame, and tiling them without radius padding would seam. The GPU
renderer does its own internal tiling (with overlap margins); tiles keep
their halo-amortised size, and a working set that exceeds the card's
device-local memory spills to host memory instead (the budget-aware tile
shrink measured slower on Windows and was removed before release, see the
0.3.0 entry in `CHANGELOG.md`); the host still sees a single tile. The
sequence in Continue:

1. pull the tile (`planeProc`/`pixelData`, 32-bit coordinates when offered;
   the pull model via `AdvanceStateProc` is the fallback for hosts that hand
   no buffers, which is how Affinity Photo works),
2. decode to interleaved float RGB (`pix_convert.c`),
3. measure auto exposure on the still-encoded frame when enabled, storing the
   EV into `auto_exposure_ev`,
4. run the dialog hook (below) exactly once, before rendering,
5. render through `sf_gpu_render_frame()` (`sf_gpu_render.cpp`), which
   expands the tile to the renderer's RGBA float32, projects the settings
   block onto `RenderParams` (`sf_gpu_params.cpp`) and renders through the
   Vulkan renderer; the renderer exposes no progress or abort callbacks, so a
   queued cancel is honoured before the render starts,
6. encode back and scatter into the host's output planes; alpha and extra
   planes ride through as a memcpy.

The dialog hook (`sf_filter_set_dialog_hook`) is the seam that makes preview
and render share one code path: `plugin_main.c` installs `sf_dialog_bridge`,
which opens the ImGui window over the decoded frame and, on OK, writes the
edited block back into the host's Handle (growing it if the host stored a
smaller older one).

## The renderer's pass order

Inside `SpektraVulkanRenderer.cpp`, in pipeline order (bracketed stages run
only when enabled):

```
film exposure -> [E2 distortion warp] -> [E3 bokeh gather, incl. E6 swirl] ->
[E4 chromatic aberration] -> [E5 coma] -> E1 film gate + vignette
-> [film body in-camera: F1 light leaks]
-> halation -> camera diffusion -> curve develop (H&D)
-> [DIR coupler blur] -> grain -> print exposure -> print diffusion -> print
develop -> scan -> [scanner glare/blur/unsharp/finalise]
-> format convert to the output space
```

- The lens passes (E2-E5, then E1) sit between the exposure pass and the
  film body, in place on the film raw buffer: the lens acts on the camera
  light, and everything the film stage adds afterwards (leaks, halation,
  grain, develop and print) is left unwarped. E2-E5 are not point-wise:
  each reads the destination through its map into a tile-local scratch
  buffer, and a copy-back dispatch returns it. Their displacement joins the
  renderer's spatial-radius estimate, so the internal tiling pads for them.
  Sequential lens gather radii are summed in the active-region budget, and a
  crop window retains overlap from the full source view while only its requested
  centre is copied back. One shared planner measures the active E2-E5 sampling
  bounds and applies a single uniform zoom after the family and before E1. This
  removes edge shrinking without changing the individual lens algorithms or
  Petzval's intentional bokeh shape.
- E1 (gate + vignette) is point-wise and domain-aware: a push constant
  selects the pixel domain (0 display-encoded, 1 linear raw, 2 log10
  exposure). In the log domain the vignette darkens additively and the gate
  black-out falls to the exposure pass's black floor, so the gate margin
  matches the film's own unexposed black exactly. The soft gate and soft leak
  masks use a continuous inward feather that reaches zero at the hard boundary,
  with a hard inside test preventing spill into the blacked-out surround.
- The in-camera film-body pass (F1 light leaks) acts on the film raw buffer
  after the lens passes and before halation/develop: the leak adds light in
  the exposure domain, so the H&D curve responds to it as scene light, and
  the lens warps have already run, so the leak is not distorted. It is
  point-wise.
- Process negative (`finalProcessNegative`) skips the exposure and film
  stages: there is no film stage, so the lens group keeps the destination
  buffer after the print/scan chain and E1 works in the display-encoded
  domain. It renders through the generated neutral paper weighting
  (`makeProcessNegativePaperWeights`), forcing Hanatos 2026 RGB→raw. In tiled
  mode it reads the staged full-frame source with absolute source coordinates;
  print-diffusion inputs remain tile-local.
- The output-gamut compression LUT and the spectra LUTs are served from
  embedded RCDATA; the renderer reads them through the resource-provider seam
  (`sf_gpu_resources.cpp`).

## Preview path

`sf_preview.c` renders the preview through the **same Vulkan renderer** as the
final render, which is what makes "preview matches final" structural rather
than aspirational. Two entries: `sf_gpu_preview_render_image()` (true 1:1 crop
of the user's frame at the pane's pixel size, pannable) and
`sf_gpu_preview_render_fit()` (whole frame at reduced resolution, with the
micron pixel pitch scaled by the same factor so grain and blur stay physically
scaled). The renderer writes space-preserving output; `sf_preview_display()`
converts document space to sRGB (XYZ, Bradford CAT to D65) for the unmanaged
preview - identity for the sRGB default.

The dialog (`sf_gui_imgui.cpp`) pumps its own modal loop (`WaitMessage`-based,
inside the hook that runs inside Continue). Preview re-renders are timed per
input family: a slider held under the mouse button defers the render until the
button is released, a rolling wheel notch arms a 700 ms settle window so a
rolling wheel renders once the rolling stops, and every other change takes the
120 ms debounce; a pane resize re-renders immediately. The Vulkan stack
(vulkan-1.dll) is `LoadLibrary`'d at runtime (decision D8) so the shipping
import table stays KERNEL32/USER32/GDI32; `build.ps1` fails the build if a
static GPU import appears.

## Parameter surface

One flat block (`params.h`, magic `'SFP1'`, version 36) is the single source
of truth shared by the GUI, the host-persisted Handle, presets and the
clipboard. `sf_params_validate()` rejects anything out of range with a distinct
code (see `docs/PARAMETERS.md`); `sf_gpu_params.cpp` maps it onto the
renderer's `RenderParams` by stock name, enum and field. The film-body fields
and the later additions (k3, the fitted gate extents, the astigmatic stretch)
travel in `effectsParams` (float buffer slots 66-77). Optional native-image
geometry occupies slots 78-82, the light-leak follow-gate flag occupies slot
83 and the shared lens overscan scale occupies slot 84, so
`kCoreEffectsParamCount` is 85;
seeds are unvalidated. Presets (`preset.c`) are
hand-editable JSON written field-by-field through an offset table, in the
shortest decimal form
that reads back bit-exact, always dot-separated regardless of locale, and they
never carry the input colour space or transfer curve (the session owns those).

## Data and asset pipeline

The film data is **vendored, never hand-edited**:

```
spektra-core/gpu/data/spektrafilm/   profiles, filters, spectral LUT (vendored)
        |
        +-- data_stock_lists.py ----> the stock set + order: one scan of
        |                             profiles/*.json, shared by all three
        |                             tools below, so they cannot drift apart
        |
        +-- generate_profile_curves.py --> profile-curve tables + .f32 LUTs
        |                                 (build tree, never committed)
        +-- gen_stock_lists.py ----------> stock_lists.h (host film/paper lists)
        +-- gen_ofx_stock_order.py -------> sf_ofx_stock_order.h (bridge mapping)
        |
gen_gpu_assets.py ---------------------> gpu_asset_ids.h + gpu_assets.rc
        |
rc.exe (via CMake) --------------------> RCDATA resources in the .8bf
        |
runtime: sf_gpu_resources.cpp serves the renderer's requests from RCDATA.
         No files on disk next to the DLL.

spektra-core/gpu/data/lens_profiles/ -> gen_lens_profiles.py
         |
         +--> lens_profiles_generated.h (build tree, compiled into the host)
```

The legacy built-in lens table remains in `sf_gui_imgui.cpp`. The JSON generator
compiles version 1 single-lens and family records with exact aperture packages
and discrete focal variants. The optional descriptive `metadata` object stays in
the JSON records and is not emitted into rendering tables. The generated header
is build output and is not committed.

The committed SPIR-V modules under `spektra-core/gpu/resources/shaders/` and
the output-gamut LUT under `spektra-core/gpu/resources/` are the artefacts the
shipping build embeds verbatim, so it needs no shader compiler and no
scientific Python stack; the spectra LUTs and profile-curve tables are the
exceptions, generated at build time (decision A, 2026-12-11). The headless
render test regenerates and recompiles all of it from source on every run, so
a stale committed artefact cannot hide. `tools/gen_pipl.py` emits
`res/pipl.bin`, verified byte-for-byte against Adobe's `Cnvtpipl.exe` under
Wine.

## Threading

The render is a single-threaded sequence of Vulkan compute dispatches on one
queue; the host loop is single-threaded too. There is no CPU worker pool: the
CPU render path and its range splitter are retired with it.

## Load-bearing invariants

- **Preview == render**: both go through the Vulkan renderer with the same
  parameters; a preview-only approximation is a bug, not a shortcut.
- **Whole-frame single tile at the host**: any future host-side tiling must
  pad by the blur radius first, or the DIR blur seams. The renderer's own
  internal tiling already pads by the estimated spatial radius.
- **Import allow-list**: KERNEL32/USER32/GDI32 only, CRT static (`/MT`), GPU
  stack dynamic. `build.ps1` enforces all three with `dumpbin`.
- **No warning suppressions anywhere**; the report baseline is zero warnings
  on both build routes.
- **Vendored code is never edited**: `spektra-core/third_party/**`,
  `hosts/ps8bf/third_party/imgui/**` and the vendored shader/data trees stay
  byte-identical to their upstreams (the two patched ImGui files are marked
  `[SPEKTRAFILM PATCH]`).
- **Asset determinism**: the committed SPIR-V and the output-gamut LUT are
  regenerated with the documented invocations and committed only when they
  change; the build-time generators are deterministic for a given toolchain.

## Where things live

| Concern | File |
|---|---|
| Selector dispatch, log, host-side About | `hosts/ps8bf/src/plugin_main.c` |
| Tile pull/push, auto exposure, dialog hook | `hosts/ps8bf/src/filter_loop.c` |
| Parameter block + validator | `hosts/ps8bf/src/params.c` |
| Parameter bridge to the renderer | `hosts/ps8bf/src/sf_gpu_params.cpp` |
| Render seam (C to C++) | `hosts/ps8bf/src/sf_gpu_render.cpp` |
| Embedded-resource provider | `hosts/ps8bf/src/sf_gpu_resources.cpp` |
| Preset codec (pure, harness-tested) | `hosts/ps8bf/src/preset.c` |
| Dialog, preview wiring, presets UI, About modal | `hosts/ps8bf/src/sf_gui_imgui.cpp` |
| Preview render paths + display transform | `hosts/ps8bf/src/sf_preview.c` |
| Vulkan device framework, dynamic loading | `spektra-core/gpu/sf_vulkan.c`, `sf_vulkan_device.c` |
| Vulkan GUI framework + ImGui integration | `spektra-core/gpu/sf_vulkan_gui.c`, `hosts/ps8bf/src/sf_vulkan_imgui.cpp` |
| The renderer itself | `spektra-core/gpu/SpektraVulkanRenderer.cpp` |
| Compute shaders (10 vendored + 6 own) | `spektra-core/gpu/shaders/` |
| Vendored film data | `spektra-core/gpu/data/spektrafilm/` |
| Lenswright JSON records | `spektra-core/gpu/data/lens_profiles/` |
| Build-time generators | `spektra-core/gpu/tools/` |
| Headless render test (all modes, all devices) | `spektra-core/gpu/test/run_render_test.sh` |
| Document ICC detection | `hosts/ps8bf/src/icc_profile.c`, `sf_gui.c` |
| Colour-space maths shared by both sides | `spektra-core/sim_port/sp_color.c` |
