# Parameters: from slider to engine, safely

Status: **current-state, 2026-12-28.** The parameter surface, its lifecycle, the
factory default state, and the guardrail layers a number passes through.

## One block, four faces

`sf_params_block` (`hosts/ps8bf/src/params.h`) is the single source of truth
for every setting. It is a flat struct (magic `'SFP1'`,
`SF_PARAMS_BLOCK_VERSION` 36) that lives in four places at once:

- **the GUI**, which edits it in place while the dialog is open;
- **the host's parameters Handle** (`FilterRecord::parameters`), so Affinity
  remembers settings between invocations and across sessions - the dialog's
  OK writes the block back, growing the Handle first if the host stored a
  smaller older one;
- **preset files**, `%APPDATA%\spektrafilm\presets\<name>.json`, plus the
  clipboard (same JSON, `CF_TEXT`);
- **the engine**, via the GPU bridge `sf_gpu_params_from_block()`
  (`sf_gpu_params.cpp`) onto the Vulkan renderer's `RenderParams`
  (`SpektraParameters.h`). The bridge is the only place the two surfaces
  meet: field mappings, the sentinel conventions and the (gamut, transfer) ->
  `ColorSpace` projection all live there. Film and paper indices are mapped
  by stock *name*, never by copying the index, because both lists are generated
  from the same name-based scan and the bridge resolves the mapping explicitly.

Rules that keep the four faces consistent:

- Never add a field in the middle of the struct: bump
  `SF_PARAMS_BLOCK_VERSION` and keep the read path compatible (a block of a
  different version is re-inited to defaults - the deliberate vertical-slice
  policy).
- Any field that is part of a *look* must also be added to `sf_pfields[]` in
  `preset.c`; one left out silently keeps the engine default when a preset
  loads (the harness round trip catches most such slips). Deliberately absent:
  `input_custom_*` (comes from the document ICC), `auto_exposure_ev` (metered
  every invocation), and `input_space`/`input_transfer` (the user owns them
  and auto-detect refills them at dialog open; loading, pasting or **Defaults**
  keeps the session values).
- Preset JSON is `{"format": "spektrafilm-preset", "version": 1, "params":
  {...}}`, written field-by-field through the offset table, hand-editable,
  in the **shortest decimal form that reads back bit-exact** (a load never
  perturbs a value, so the render stays byte-identical), always
  dot-separated regardless of the host's locale - the separators are swapped
  explicitly because the process locale belongs to the host.

## The factory default state

`sf_params_init()` (`hosts/ps8bf/src/params.c`) is the factory look. It runs only
when the host hands us no parameters Handle, or when a persisted block fails
validation; the host then restores the last-used block, so the factory state is a
first-run experience rather than something a returning user sees. The dialog's
**Defaults** button calls the same function.

The rule it follows: **the default state must not change which stock you are
simulating, while optional and expensive stages may be off.** Two consequences.

- **DIR couplers are on** (`couplers_active = 1`, amount 1.0, diffusion -1, the
  pack's). They are the only spatial stage in the always-on group, because they
  carry the stock's saturation rather than adding an effect to it: rendering with
  `couplers: false` costs flat-field chroma patches 10 to 20 points of
  saturation, up to 26 levels in one channel, far from any edge. That is a
  different film, not the same film with less done to it. It is a deliberate
  deviation from the OFX host layer, which defaults `dirAmount` to 0.0 and gates
  the stage on `amount > 0`; the engine and the Rust core both default to on at
  1.0.
- **Everything else in the spatial group is off**: halation, grain, camera and
  print diffusion, glare, scan blur and USM, camera UV and IR filters, boost and
  protect. This keeps optional stages off in the factory look. The CPU
  byte-parity harness and reference-renderer comparison are retired; current
  render behaviour is verified by the Vulkan tests.

`input_profile_auto` is on by default and is the one field where the host block
deliberately differs from the renderer's defaults. It is host-only and never
projected onto `RenderParams`, so it never reaches the render path. Two modes:

- **Auto-detect on**: the document profile decides the primaries, and *Input
  transfer* starts at the curve its TRC declares. That starting value is
  refreshed from the document each time the dialog opens, so a curve picked by
  hand applies to that render rather than persisting across documents. Following
  the document is the point, and documents differ.
- **Auto-detect off**, or no usable profile: the two menus decide, and persist.

The render's start path (`hosts/ps8bf/src/filter_loop.c`) re-resolves the matrix
on every invocation, because a non-interactive run must follow the document in
front of us, but it deliberately does not touch `input_transfer`. That is what
makes preview and output agree, and it matters because reading a curve out of an
ICC profile is inference, not lookup: `icc_profile.c` handles the three TRC
shapes differently, a single gamma value and a parametric curve are snapped onto
the nearest curve the engine offers, and a LUT-based TRC declares nothing at all
and is measured against each candidate. A declared curve can therefore be wrong,
and the manual override earns its place. While a profile is resolved the gamut
menu is replaced by a read-only row naming the document profile, since the
bridge reads the matrix and never consults the menu (`sf_gpu_params.cpp`).

## The four guardrail layers

A number can reach the engine through four routes: a slider drag, a numeric
input box, a preset file, or the clipboard/host-persisted block. The last
three never pass a slider, which is why one clamp is not enough.

1. **Slider clamp** (`sf_gui_imgui.cpp`): every row is a slider with a
   comma-aware numeric buddy (`sf_numf`); both clamp to the row's range
   before writing, so interactive editing cannot even *store* an out-of-range
   value.
2. **Validator** (`sf_params_validate()`, `params.c`): runs on every block
   from every route before it reaches the engine; returns 0 or a distinct
   nonzero code. This is the layer that gates presets, clipboard and
   host-persisted blocks. Codes are stable identifiers, not unique per
   check (16/17/18 each cover several related checks):

   | Code | Check |
   |---|---|
   | 1 | null block |
   | 2 | magic |
   | 3 | version |
   | 4 | `film_index` in range |
   | 5 | `paper_index` in range (unless scan mode) |
   | 6 | `print_exposure` 0..10 |
   | 7 | `exposure_ev` -8..8 |
   | 8 | `lut_steps` 0 (exact) or 2..33 (1 is meaningless) |
   | 9 | `pixel_um` 0.5..40 |
   | 10 | `input_space` in range |
   | 11 | `coupler_diffusion_um`: -1 sentinel ("use the pack's") or > 0 |
   | 12-14 | DIR coupler matrix controls, each 0..2 |
   | 15 | `input_transfer` in range |
   | 16 | `film_format` in range; `diffusion_on` 0/1 |
   | 17 | `rgb_to_raw_method` 0..4 (Hanatos 2025, Mallett 2019, Hanatos 2026, Arctic 2026, Athanor 2027); `diffusion_family` 0..3 |
   | 18 | the flag/finite sweep: `halation_on`, `process_mode`, `scan_negative_invert`, camera filter flags, UV cut 280..460 nm, IR cut 600..760 nm |
   | 19 | `grain_on` 0/1 |
   | 20-21 | `print_diffusion_on` 0/1; family 0..3 |
   | 22 | the big finiteness sweep: every strength, radius and shaping value |
   | 23-24 | scan black/white correction flags 0/1 |
   | 25 | finiteness of DIR gammas, halation strengths/radii, filter and preflash shifts, scan levels |
   | 26 | `film_push_pull_stops` -4..4 |
   | 27-28 | `film_gamma`, `print_gamma` 0.25..4 |
   | 29 | `filter_c_shift` 0..120 CC |
   | 30 | `print_push_pull_stops` -2..2 |
   | 31 | print toe/shoulder shaping -1..1 |
   | 32-35 | bleach bypass: finite, then amounts 0..1 / leuco coupling 0..2 |
   | 36-38 | `grain_model`, `grain_sublayers_enabled` 0/1; `grain_sublayer_count` 0..8 |
   | 39 | grain per-channel scales/uniformities finite; um overrides finite (negative = stock-scaled sentinel) |
   | 40 | per-channel halation first-bounce radius <= its cap (the Sigma Max, else the stock's 65 um) |
   | 41 | `halation_sigma_max_um`: < 0 = stock ceiling, else 0 < x <= 1000 um |
   | 42 | `auto_exposure_ev` finite (it is a computed field, not user input) |
   | 43 | the four blur scale multipliers within `SF_BLUR_SCALE_MIN`..`MAX` (0..4) |
   | 44-45 | DIR coupler diffusion tail: um > 0 finite; weight 0..1 |
   | 46 | grain particle area um2 > 0 |
   | 47-51 | colour adaptation flags 0/1 (input compression, curve smoothing, output lightness/chroma compression) |
   | 52-62 | E1 film gate: flags 0/1, ratio 0..9, orientation, black-outside, the four affect flags, corner radius/softness 0..1, padding 0..0.95 |
   | 63-72 | E1 vignette: flag 0/1; amount/roundness/midpoint/softness 0..1; fstop and focal length >= 0; mechanical/cat's eye/edge darkening 0..1 |
   | 73-85 | E2 lens distortion: flag; k1/k2/k3 -10..10; centre -1..1; squeeze 0.001..100; twist -360..360; scales 0.01..100; asymmetric -10..10. Codes 74 and 85 (the removed type and focal-length checks) are unused: codes are stable identifiers, not unique per check |
   | 86-99 | E3 bokeh: flag; radius 0..2400 um; field power 0..4; blades 0..20; rotation -360..360; curvature/cat's eye/rim bias/highlight response/obstruction/softness 0..1 |
   | 100-107 | E4 chromatic aberration: flag; lateral r/b -0.1..0.1; edge bias 0.5..4; tangential -0.01..0.01; axial amount 0..1; axial radius 0..1200 um; axial field power 0..4; purple fringe/colour blur/mix 0..1 |
   | 108-117 | E5 coma: flags 0/1 (on, shared pupil); amount 0..1; field power 0..4; onset 0..1; orientation -180..180; tangential spread 0..2; rgb scale -1..1; radius 0..1200 um; mix 0..1 |
   | 118-119 | E6 Petzval swirl: flag 0/1; strength -180..180 (degrees at the field edge) |
   | 120-125 | F1 light leaks: flag; amount 0..1; type 0..6; colour r/g/b 0..1 (the tint over the seed-driven palette) |
   | 137 | E2 `distortion_k3` -10..10, finite (the r^6 radial term; the same envelope as k1/k2) |
   | 138 | E6 astigmatism: `astig_strength` 0..1, finite (the tangential stretch of the off-axis blur) |
   | 139-144 | optional native-image geometry: enabled/mapping 0/1, positive frame dimensions, non-negative circle radius, and a radius for image-circle mapping |
   | 145 | `film_gate_leaks_full_frame` 0/1 (0 = follow and clip to the gate, 1 = full-frame leaks) |

   The native-image fields and the light-leak flag occupy the old reserved tail,
   so the block size and version remain unchanged. A zeroed tail from an older
   block is accepted as legacy 35 mm mapping with light leaks following the
   gate; current defaults use 36 x 24 mm with mapping off and following on.

   Codes 40-43 are reused: the enlarger fields (scale, offsets) share codes
   with the halation and blur-scale checks, which is why codes are documented
   as stable identifiers and not unique per check.

   Code 43 is the instructive one: each multiplier multiplies a blur radius
   in micrometres that the renderer feeds straight into its sigma maths, so
   finiteness is not enough, and a preset from disk never passed a slider -
   an unbounded multiplier is an unbounded blur.
3. **Bridge and renderer defences** (engine side): the CPU chain clamps went
   with the CPU engine. What remains: the GPU bridge assumes the block passed
   `sf_params_validate()` and still clamps out-of-range values defensively
   (`sf_gpu_params.h`), maps stock indices by name with a fallback to the
   renderer default on an out-of-range index, and starts `RenderParams` from
   the renderer's own defaults so every unexposed field keeps its default.
   The renderer caps what it must (the diffusion component count at 32),
   converts the lens gather radii from micrometres to pixels through the live
   film pitch, and the sigma maths floors at `1e-6` so a zero pixel size
   cannot divide by zero.
4. **Slow-preview note** - *not* a guardrail, and deliberately so: when a
   blur's preview sigma exceeds `SF_PREVIEW_SLOW_SIGMA_PX` (1200 px) the
   dialog draws one grey line ("Wide ... makes the preview slow to update")
   at the end of the section. It informs; it never blocks, because the wide
   blur is a legitimate final render.

Sentinels are part of the contract: `-1.0` coupler diffusion = "the pack's",
negative halation radii = "the stock's own", negative grain scale overrides =
"the stock-scaled path". The validator encodes exactly which fields use them.

## European number formatting

The GUI and its tooltips are for a European audience: every displayed number
carries a **comma** decimal separator. The machinery (`sf_gui_imgui.cpp`):

- `sf_num_txt()` formats with a comma; `sf_slider_text()` draws what a slider
  would have drawn; `sf_numf()` is the comma-aware `InputFloat` wrapper
  (clamp before write, then display with its significant digits). Distortion
  coefficients use `%.6g`, so small values remain visible instead of being
  rounded to zero by a fixed four-decimal format.
- Keyboard entry accepts the comma through
  `ImGuiPlatformIO::Platform_LocaleDecimalPoint = ','` - ImGui itself only
  understands `.`. The numeric fields also accept scientific notation, including
  exponent markers and signs.
- Static tooltip strings are written with commas already ("Default 1,000",
  "range 0,50..40,00 um"); dynamic values in inline notes go through
  `sf_num_txt` before display.
- The value-column width is measured from both `"-1,0000"` and the scientific
  form `"-1.85448e-08"`, so long coefficient values are not clipped.

The preset file is the one place a **dot** is mandatory: it is JSON, and a
host may have called `setlocale()` - see the lifecycle rules above.

## Auto exposure

`auto_exposure` (off by default) is a look field; `auto_exposure_ev` is not -
it is *measured* from the still-encoded frame at the start of every
invocation (`filter_loop.c`), stored on the block for display (validator code
42 only checks finiteness), and the render chain is rebuilt with it before
the dialog runs, so preview and final render share one measured value.
Distinct from it: `print_auto_exposure` is an engine-side look flag, on by
default (the reference's default branch): on, the print stage re-normalises
mid-grey so film exposure shifts the balance of highlights and shadows more
than overall brightness; off, the print keeps the full effect of the
exposure decisions (`comp/base`).
