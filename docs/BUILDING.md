# Building

Status: **current-state, 2026-12-28.** The shipping build is MSVC on Windows;
the Linux cross build is a validation route, never the artifact. The tree is
self-contained: the film data is vendored under
`spektra-core/gpu/data/spektrafilm/`, the lenswright JSON records under
`spektra-core/gpu/data/lens_profiles/`, the compute shaders ship as committed
SPIR-V modules under `spektra-core/gpu/resources/shaders/`, and there are no
submodules to initialise. A plain clone carries the tracked build inputs.

## Prerequisites (Windows, shipping)

- Visual Studio 2022 or 2026, any edition (Community is fine), with the
  "Desktop development with C++" workload.
- CMake >= 4.2 for the `"Visual Studio 18 2026"` generator; older CMake is
  fine for the VS 2022 generator or Ninja. (Note: VS 2026 18.0 bundles CMake
  4.1.1, which does not know that generator - install a current standalone
  CMake.)
- Python 3 on PATH with `numpy`, `scipy` and `colour-science` importable
  (`pip install numpy scipy colour-science`): the build generates the GPU
  profile-curve tables and the spectra LUTs at build time from the vendored
  film data (`spektra-core/gpu/tools/generate_profile_curves.py`). The PiPL,
  stock lists, lens tables and asset tables are pure-stdlib generators.

## Shipping build (MSVC)

```powershell
cd hosts\ps8bf
.\build.ps1                                  # Release, newest installed VS
.\build.ps1 -Generator "Visual Studio 17 2022"   # pin VS 2022 (v143)
```

`build.ps1` locates `vcvars64.bat` itself - a "Native Tools" prompt is not
required - and after building stages `dist\spektrafilm.8bf` plus `LICENSE`
and `THIRD-PARTY-NOTICES.md` (GPLv3 s5 and the pack's CC BY-SA attribution
ask that notices travel with the copy; the About dialog is the short form,
these files the long one).

CMake directly works too (`CMakePresets.json` carries `msvc`, `msvc2022` and
`mingw64` presets):

```
cmake -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

### What the build generates

At configure/build time the scripts derive everything the DLL carries:

1. `spektra-core/gpu/tools/gen_stock_lists.py` -> `build/gen/stock_lists.h`
   (the host's film/paper combos, index-aligned with the renderer's stock
   tables) and `gen_ofx_stock_order.py` -> `sf_ofx_stock_order.h` (the
   parameter bridge's name-based stock mapping).
2. `spektra-core/gpu/tools/gen_lens_profiles.py` ->
   `build/gen/lens_profiles_generated.h`, compiled from the version 1 lenswright
   JSON records with exact aperture packages and discrete focal variants. The
   legacy built-in lens table and plug-in presets are unchanged.
3. `spektra-core/gpu/tools/generate_profile_curves.py` -> the profile-curve
   tables and the three spectra LUTs (Arctic 2026 beta, Athanor 2027, Hanatos),
   as float32.
4. `spektra-core/gpu/tools/gen_gpu_assets.py` -> `gpu_asset_ids.h` +
   `gpu_assets.rc`, embedding the committed SPIR-V shader modules, the
   generated profile curves and LUTs, and the output-gamut LUT
   (`SpektraOutputGamutCompression.f32`) as RCDATA.
5. `hosts/ps8bf/tools/gen_pipl.py` -> `res/pipl.bin` (PiPL resource id
   16000, layout verified against Adobe's `Cnvtpipl.exe`).

The committed artefacts (SPIR-V modules, output-gamut LUT) are regenerated
with the invocations documented in `spektra-core/gpu/resources/README.md` and
committed only when they change, so the shipping build needs no shader
compiler and no scientific Python stack for those two.

### Output invariants (enforced, not hoped for)

The staged DLL must be: CRT-static (`/MT`), importing **only**
`KERNEL32.dll`/`USER32.dll`/`GDI32.dll`, with the Vulkan stack
(vulkan-1.dll) `LoadLibrary`'d at runtime (decision D8).
`build.ps1` runs `dumpbin /dependents` and fails loudly on any UCRT/VC
runtime import (that means a mingw validation DLL or a `/MD` build got
staged), on any static Vulkan import, and on anything outside the allow-list.
GDI32 is ImGui's Win32 backend querying the display DPI through a GDI DC;
nothing else is expected.

### The build report and the warning baseline

`build.ps1` prints a full report: generator and VS version, cmake/cl/python
versions, warning and error counts broken out **per code**, artifact
path/size/sha256, import list, log path. Two deliberate choices:

- **Nothing is suppressed or swallowed.** No `/wd<code>` anywhere
  (`CMakeLists.txt` says so out loud), no `-Quiet`, no captured stderr; the
  tools run on the console directly so MSBuild keeps its own colouring.
- **The warning baseline is exactly zero.** The retired CPU engine carried
  the last `warning C4068` (unknown pragmas in the vendored grain header);
  with the CPU path gone the baseline is zero on both routes. Any new
  diagnostic in the report needs investigating, not suppressing.

The `sha256` line names *this file*, not this run: the linker stamps a
TimeDateStamp into the PE header, so two builds of identical sources hash
differently. Compare counts and sizes between runs; compare the hash between
two copies of one artifact (e.g. after a transfer to another machine).

## Validation build (Linux / mingw-w64)

```bash
pacman -S mingw-w64-gcc python           # once
cd hosts/ps8bf
SPEKTRAFILM_GPU_PYTHON=/path/to/venv/bin/python ./build-mingw.sh
# -> hosts/ps8bf/build/spektrafilm.8bf
```

`SPEKTRAFILM_GPU_PYTHON` points the profile-curve generator at an interpreter
with numpy/scipy/colour-science (a venv with `--system-site-packages` plus
`pip install colour-science` works); without it the script fails with a
remedy message.

Same sources, same x64 `FilterRecord` ABI, same embedded PiPL/RCDATA - but
the DLL imports the mingw runtime instead of being CRT-static, so it is a
compile-and-logic check, never the shipping artifact (the `dumpbin` guards
above are what keep the two apart). The script ends with a `== build report
==`: toolchain, source counts, warnings per diagnostic code, artifact size
and sha256, imports, entry point. The Linux test gates
(`hosts/ps8bf/test/run.sh` and `spektra-core/gpu/test/run_render_test.sh`,
see `docs/TESTING.md`) are the real Linux gate.

## Windows source bundle

`tools/package-for-windows.sh` creates a fresh zip from the tracked tree plus
every lens JSON currently present in `spektra-core/gpu/data/lens_profiles/`.
It excludes build output and generated assets. The bundle therefore reflects
the working tree's lens records, not an older archive; regenerate and inspect it
after the release profile set is settled.

## Known traps

- **Tool output is ASCII**: build logs and script output stay 7-bit so they
  survive the OEM codepage of a Windows console without mojibake.
- **A fix "does not take"**: read `%TEMP%\spektrafilm.log` - the banner line
  carries version, build stamp, pid and the full module path the host loaded,
  which identifies a stale copy on the host's plug-in directory.
- **Generated files are generated**: `build/gen/*.h`, `gpu_assets.rc` and
  `pipl.bin` are emitted at build time; hand edits are overwritten. The
  committed exceptions (SPIR-V modules, output-gamut LUT) change only via
  their documented regeneration invocations.
