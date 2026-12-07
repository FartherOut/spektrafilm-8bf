#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""edge_overshoot.py - measure the DIR coupler edge band with matched input.

The DIR coupler diffusion is an adjacency effect (Crawford-Hunter): where a dark
region meets a bright one, the bright side is lifted and the dark side is held
down, each in a decaying band along the boundary. On screen that reads as a
whitish rim on the light side of a dark->light edge. This tool measures how wide
and how strong that band is.

The method is matched input: render the same synthetic step edge twice and
compare them pixel for pixel.

  * couplers on  - what the plug-in renders;
  * couplers off - the per-pixel reference, because every other stage in the
                   chain is either per-pixel or off at the shipped defaults.

So the difference between the two renders is the coupler stage and nothing else.

Within that, two references matter and they are not the same thing. The band is
measured against the couplers-on render's *own* far field, because a rim on
screen is the edge behaving differently from the flat area next to it. The gap
between the two renders' far fields is a uniform lift the couplers apply
everywhere, adjacency included nowhere; it is reported as `shift` so that it can
never be counted as part of the band.

Two further things move the number, and both are printed rather than hidden:

  * which step you measure. The band is largest in mid-tones and small at full
    contrast, because the paper curve compresses it at the top end;
  * which side you look at. The dark-side dip is larger than the light-side rim
    in relative terms, and it vanishes when the dark side is dark enough to clip.

Run it from anywhere; it resolves the repo from its own location.  Needs
tools/refrender built (make -C spektra-core build/refrender) and the data pack
derived (tools/sync_pack.py).

    tools/edge_overshoot.py                      # the standard set
    tools/edge_overshoot.py --step 0:200         # one step instead of 0:150
    tools/edge_overshoot.py --film kodak_portra_400 --profile
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
DATA = os.path.join(REPO, "spektra-core", "data")
REFRENDER = os.path.join(REPO, "spektra-core", "build", "refrender")
PACK = os.path.join(DATA, "pack")

# Wide enough that the widest diffusion cannot reach a border and reflect back,
# tall enough to be a real image, and the edge sits in the middle.
WIDTH, HEIGHT, EDGE = 512, 24, 256
FLAT = 16          # pixels at each far end, averaged for the flat reference
REACH = 200        # how far from the edge each side is searched
CLIP = 4           # output levels at or below this are treated as clipped

# The steps the report needs: the reported dark->light case, the full-contrast
# case the 2026-11-09 note named, and a mid-tone pair where neither side clips.
DEFAULT_STEP = (0, 150)
FULL_CONTRAST = (0, 255)
MID_TONE = (100, 180)


def films_and_papers():
    sys.path.insert(0, os.path.join(REPO, "tools"))
    from gen_assets import classify          # the build's own film/paper split
    return classify(PACK)


def write_step(path, dark, light):
    buf = bytearray()
    for _ in range(HEIGHT):
        for x in range(WIDTH):
            v = dark if x < EDGE else light
            buf += bytes((v, v, v))
    with open(path, "wb") as handle:
        handle.write(b"P6\n%d %d\n255\n" % (WIDTH, HEIGHT))
        handle.write(buf)


def read_row(path, y=HEIGHT // 2):
    with open(path, "rb") as handle:
        handle.readline()
        handle.readline()
        handle.readline()
        px = handle.read()
    off = y * WIDTH * 3
    return [px[off + x * 3] for x in range(WIDTH)]


def render(params, src, dst, workdir):
    pj = os.path.join(workdir, "params.json")
    with open(pj, "w") as handle:
        json.dump(params, handle)
    subprocess.run([REFRENDER, pj, src, dst], cwd=DATA, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def measure(film, dark, light, workdir, extra=None):
    """Render one stock across one step with and without couplers.

    Returns the field level on each side (the couplers-on render far from the
    edge), the extreme the band reaches on that side, the band as levels and as
    a percentage of that side's own field, and `light_shift`: the uniform lift
    the couplers give the whole light side, which is not adjacency.
    """
    src = os.path.join(workdir, "step.ppm")
    write_step(src, dark, light)
    base = {"film": film}
    if extra:
        base.update(extra)
    on = os.path.join(workdir, "on.ppm")
    off = os.path.join(workdir, "off.ppm")
    render(base, src, on, workdir)
    render({**base, "couplers": False}, src, off, workdir)
    a, b = read_row(on), read_row(off)

    light_field = sum(a[WIDTH - FLAT:]) / FLAT
    dark_field = sum(a[:FLAT]) / FLAT
    light_peak = max(a[EDGE:EDGE + REACH])
    dark_dip = min(a[EDGE - REACH:EDGE])

    def pct(delta, ref):
        return 100.0 * delta / ref if ref else 0.0

    return {
        "dark_field": dark_field, "dark_dip": dark_dip,
        "dark_levels": dark_dip - dark_field,
        "dark_pct": pct(dark_dip - dark_field, dark_field),
        "clipped": dark_field <= CLIP,
        "light_field": light_field, "light_peak": light_peak,
        "light_levels": light_peak - light_field,
        "light_pct": pct(light_peak - light_field, light_field),
        "light_shift": light_field - sum(b[WIDTH - FLAT:]) / FLAT,
    }


def knob_table(film, dark, light, workdir):
    """Which parameter owns the band, and what happens when it is moved."""
    print(f"-- which knob owns the band ({film}, {dark}->{light}) --")
    print(f"  {'setting':<38} {'field':>6} {'peak':>5} {'band':>6} "
          f"{'percent':>8} {'shift':>6}   {'dark field':>10} {'dip':>5} {'band':>6}")
    for label, params in [
        ("defaults (diffusion um from pack)", {}),
        ("couplers: false", {"couplers": False}),
        ("coupler_amount: 0", {"coupler_amount": 0.0}),
        ("coupler_um: 0", {"coupler_um": 0.0}),
        ("coupler_um: 5", {"coupler_um": 5.0}),
        ("coupler_um: 20", {"coupler_um": 20.0}),
        ("coupler_um: 50", {"coupler_um": 50.0}),
    ]:
        m = measure(film, dark, light, workdir, extra=params)
        print(f"  {label:<38} {m['light_field']:6.1f} {m['light_peak']:5d} "
              f"{m['light_levels']:+6.0f} {m['light_pct']:+7.1f}% "
              f"{m['light_shift']:+6.1f}   "
              f"{m['dark_field']:10.1f} {m['dark_dip']:5d} {m['dark_levels']:+6.0f}")
    print("  `band` is the extreme near the edge against the same render's far field;")
    print("  `shift` is that far field against the couplers-off render, i.e. the part")
    print("  of the coupler stage that is not adjacency\n")


def stock_table(film_list, dark, light, workdir, heading):
    print(f"-- {heading} --")
    print(f"  {'film':<32} {'field':>6} {'peak':>5} {'band':>6} "
          f"{'percent':>8} {'shift':>6}   {'dark field':>10} {'dip':>5} {'percent':>8}")
    levels, percents = [], []
    for film in film_list:
        m = measure(film, dark, light, workdir)
        levels.append(m["light_levels"])
        percents.append(m["light_pct"])
        dark_note = f"{m['dark_pct']:+7.1f}%"
        if m["clipped"]:
            dark_note = "  clipped"
        print(f"  {film:<32} {m['light_field']:6.1f} {m['light_peak']:5d} "
              f"{m['light_levels']:+6.0f} {m['light_pct']:+7.1f}% {m['light_shift']:+6.1f}   "
              f"{m['dark_field']:10.1f} {m['dark_dip']:5d} {dark_note}")
    levels.sort()
    percents.sort()
    n = len(levels)
    print(f"  {'levels, min / median / max':<32} {levels[0]:+10.0f} "
          f"{levels[n // 2]:+5.0f} {levels[-1]:+6.0f}")
    print(f"  {'percent, min / median / max':<32} {percents[0]:+10.1f}% "
          f"{percents[n // 2]:+5.1f}% {percents[-1]:+7.1f}%")
    print()


def light_sweep(film, dark, workdir):
    """The band depends on where the light side sits on the paper curve, so the
    step alone does not define the number. This is the whole curve."""
    print(f"-- light-side band vs the light side of the step ({film}, dark {dark}) --")
    print(f"  {'light':>6} {'field':>6} {'peak':>5} {'band':>6} {'percent':>8}")
    for light in range(30, 256, 10):
        m = measure(film, dark, light, workdir)
        print(f"  {light:6d} {m['light_field']:6.1f} {m['light_peak']:5d} "
              f"{m['light_levels']:+6.0f} {m['light_pct']:+7.1f}%")
    print()


def pixel_sweep(film, dark, light, workdir):
    print(f"-- light-side band vs pixel size ({film}, {dark}->{light}) --")
    print(f"  {'um/px':>6} {'field':>6} {'peak':>5} {'band':>6} {'percent':>8}")
    for um in (1.0, 2.0, 4.0, 6.0, 8.0, 12.0, 20.0, 40.0):
        m = measure(film, dark, light, workdir, extra={"pixel_um": um})
        print(f"  {um:6.1f} {m['light_field']:6.1f} {m['light_peak']:5d} "
              f"{m['light_levels']:+6.0f} {m['light_pct']:+7.1f}%")
    print()


def profile(film, dark, light, workdir):
    print(f"-- profile across the edge ({film}, {dark}->{light}) --")
    src = os.path.join(workdir, "step.ppm")
    write_step(src, dark, light)
    on = os.path.join(workdir, "on.ppm")
    off = os.path.join(workdir, "off.ppm")
    render({"film": film}, src, on, workdir)
    render({"film": film, "couplers": False}, src, off, workdir)
    a, b = read_row(on), read_row(off)
    print(f"  {'x':>5} {'on':>5} {'off':>5} {'diff':>6}")
    for x in range(EDGE - 10, EDGE + 26):
        print(f"  {x:5d} {a[x]:5d} {b[x]:5d} {a[x] - b[x]:+6d}")
    print()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--step", default="%d:%d" % DEFAULT_STEP,
                    help="DARK:LIGHT, 8-bit (default %d:%d)" % DEFAULT_STEP)
    ap.add_argument("--film", default=None, help="one stock id (default: every film)")
    ap.add_argument("--profile", action="store_true",
                    help="print the row across the edge")
    args = ap.parse_args()

    if not os.path.exists(REFRENDER):
        sys.exit("refrender not built: run  make -C spektra-core build/refrender")
    if not os.path.isdir(PACK):
        sys.exit("data pack not derived: run  python3 tools/sync_pack.py")

    dark, light = (int(v) for v in args.step.split(":"))
    all_films, _papers = films_and_papers()
    film_list = [args.film] if args.film else [stem for stem, _ in all_films]
    sample = args.film or "kodak_ektar_100"

    workdir = tempfile.mkdtemp(prefix="sf-edge-")
    print("spektrafilm DIR coupler edge band - matched input, "
          f"{WIDTH}x{HEIGHT} step edge at x={EDGE}")
    print(f"pack: {os.path.relpath(PACK, REPO)}   "
          f"refrender: {os.path.relpath(REFRENDER, REPO)}")
    print("levels are 8-bit output; the band is measured against the same")
    print("render's far field, and every other stage is at its shipped default")
    print()

    knob_table(sample, dark, light, workdir)
    if args.profile:
        profile(sample, dark, light, workdir)
    stock_table(film_list, dark, light, workdir,
                f"every stock, {dark}->{light} (4 um/px)")
    if (dark, light) != FULL_CONTRAST:
        stock_table(film_list, *FULL_CONTRAST, workdir,
                    "every stock, 0->255 full contrast (4 um/px)")
    if (dark, light) != MID_TONE:
        stock_table(film_list, *MID_TONE, workdir,
                    "every stock, 100->180 mid-tone, neither side clipped (4 um/px)")
    light_sweep(sample, dark, workdir)
    pixel_sweep(sample, dark, light, workdir)


if __name__ == "__main__":
    main()
