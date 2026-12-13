# Findings — the DIR coupler edge band

Status: **measured on Linux against the shipped pack, 2026-12-02.** Supersedes the
magnitude quoted in `docs/ROADMAP.md` §*Update 2026-11-09*; that note's diagnosis is
unaffected and still stands.

The factory Ektacolor look puts a whitish rim on the light side of dark-to-light
boundaries with halation, grain and every other spatial stage off. It does, and
this records how large the rim really is, because the figure carried in the
2026-11-09 note ("~+55 % at a full-contrast step") belongs to a different step and
overstates the full-contrast case by an order of magnitude.

## Direct answer

The effect is real, it comes entirely from the DIR coupler diffusion, and at the
step the original note named it is small: **+7 levels on a field of +218, i.e.
+3.2 % median across the seventeen colour negatives, +12 levels / +5.6 % worst**
(Kodak Verita 200D). That is the few percent a real adjacency effect runs at.

The large numbers are a **mid-tone** effect. The same stock reaches +31 % at a
0→150 step and +55 % at 0→130, and more again in shallow steps, because the paper
curve flattens the band at the top end and leaves it intact in mid-tones. So
~+55 % is reproducible; it is simply not what a full-contrast edge does.

Two further things the original note did not capture: the band is **two-sided**,
and part of what the couplers change is not adjacency at all.

## Method: matched input

`tools/edge_overshoot.py` renders the same synthetic 512×24 step edge twice through
`tools/refrender` and compares the two pixel for pixel:

  * couplers on - what the plug-in renders;
  * couplers off - the per-pixel reference, because every other stage in the chain
    is either per-pixel or off at the shipped defaults.

So the two renders differ by the coupler stage and nothing else: same input pixels,
same tone curves, one stage toggled. Everything else stays at the shipped defaults
(Ektar 100 through Ektacolor Edge, 4 µm/px, halation, grain, print diffusion and
the scanner stages all off).

Within that, two references matter and they are not the same thing:

  * the **field** reference is the couplers-on render's own far field, away from the
    edge. A rim on screen is the edge behaving differently from the flat area next
    to it, so this is what the band is measured against;
  * the gap between the two renders' far fields is a **uniform lift** the couplers
    apply everywhere, adjacency included nowhere. It is about +2 levels and the tool
    reports it separately as `shift`, so it cannot be counted as part of the band.

Percentages below are of that side's own field, in 8-bit output levels.

## What owns it

`kodak_ektar_100`, a 0→150 step. `band` is the extreme near the edge against the
same render's far field; `shift` is that far field against the couplers-off render.

| setting | field | peak | band | percent | shift |
|---|---|---|---|---|---|
| defaults (diffusion um from the pack) | 166.0 | 218 | +52 | +31.3 % | +2.0 |
| `couplers: false` | 164.0 | 164 | +0 | 0.0 % | 0.0 |
| `coupler_amount: 0` | 164.0 | 164 | +0 | 0.0 % | 0.0 |
| `coupler_um: 0` | 166.0 | 170 | +4 | +2.4 % | +2.0 |
| `coupler_um: 5` | 166.0 | 213 | +47 | +28.3 % | +2.0 |
| `coupler_um: 20` | 166.0 | 218 | +52 | +31.3 % | +2.0 |
| `coupler_um: 50` | 166.0 | 218 | +52 | +31.3 % | +2.0 |

Three things follow. The band is the coupler stage alone: with `couplers:false` the
two renders are identical, so the rest of the chain contributes nothing to check.
The shipped default sits on a plateau - `coupler_um:20` and `:50` render the same,
so the pack value is not near a cliff. And at zero diffusion a +2.4 % residue
survives on top of the uniform lift, so the blur accounts for nearly all of it but
not quite all.

## How big it is, and against which step

`kodak_ektar_100`, dark side 0, sweeping the light side. The step alone does not
define the number; this curve does.

| light side | field | peak | band | percent |
|---|---|---|---|---|
| 70 | 37.0 | 108 | +71 | +191.9 % |
| 100 | 82.0 | 185 | +103 | +125.6 % |
| 130 | 136.0 | 211 | +75 | +55.1 % |
| 150 | 166.0 | 218 | +52 | +31.3 % |
| 200 | 205.0 | 224 | +19 | +9.3 % |
| 250 | 217.0 | 225 | +8 | +3.7 % |
| 255 (full contrast) | 218.0 | 225 | +7 | +3.2 % |

Across all 22 stocks at the shipped 4 µm/px:

| step | colour negatives, band | reversal stocks and Tri-X |
|---|---|---|
| 0→255 full contrast | +3 to +12 levels, +1.4 % to +5.6 %, median +3.2 % | flat to within a single level |
| 0→150 | +38 to +58 levels, +22.0 % to +36.9 %, median +31.4 % | flat to within a single level |
| 100→180 mid-tone | +7 to +15 levels, +3.4 % to +7.6 % | flat |

Double-X is the weakest negative at every step (+22.0 % against a +31.4 % median at
0→150, roughly a third down). The strongest are Verita 200D and the Vision3 stocks.
Reversal films carry no band at all, which is what the model predicts: the mechanism
is the coupler inhibition of colour-negative dye layers.

## The band is two-sided

At 0→150 the dark side of the edge sits at output level 3, clipped, so nothing shows
there and the effect reads as a one-sided rim. Give it room and the other half
appears: at a 100→180 step the colour negatives are held down on the dark side by
17 % to 77 % (Ektar 100: a field of 82 dipping to 47, -42.7 %). That is the larger
half of the effect in relative terms, and it is the classic adjacency pair: bright
side lifted, dark side held down.

## Shape and width

At 4 µm/px across a 0→150 step, the band above its own field:

| distance from the edge | 0 | 4 px | 9 px | 14 px | 19 px | 25 px |
|---|---|---|---|---|---|---|
| band | +52 | +35 | +12 | +5 | +3 | +3 |

Half the peak by about 10 µm, a quarter by 20 µm, and a low tail of +2 to +3 % that
is still measurable 100 µm out. It is a physical width, not a pixel artefact:

| µm/px | 1 | 4 | 8 | 12 | 20 | 40 |
|---|---|---|---|---|---|---|
| band, 0→150 | +31.1 % | +31.3 % | +30.1 % | +29.5 % | +26.5 % | +15.1 % |

## Reproduction

    make -C spektra-core build/refrender
    python3 tools/sync_pack.py
    tools/edge_overshoot.py                      # the whole set, about 20 s
    tools/edge_overshoot.py --step 0:200         # one step, all stocks
    tools/edge_overshoot.py --film kodak_portra_400 --profile

The tool prints the knob isolation table, the row across the edge, every stock at
the requested step plus 0→255 and 100→180, the light-side sweep and the pixel-size
sweep. It writes nothing into the repo.

## What this changes

Nothing in the port. The engine is byte-identical to the reference and the parity
gates are unaffected; this is a measurement, not a defect.

What still needs establishing moves too. It is not whether a full-contrast edge is
over-enhanced - at +3.2 % it plainly is not - but whether the mid-tone band is as
strong as it should be, since a shallow mid-tone boundary lifts by tens of
percent. `tools/refrender` embeds the same engine as the plug-in, so it can
measure the band but cannot judge it; the comparison that would settle it is the
golden-image parity item in `docs/DEVELOPMENT_PLAN.md`.

Engine only. The 2026-11-09 note also claimed the GUI and the engine agree within
1-2 levels on every stock; that was not re-checked here.
