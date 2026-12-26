# spektra-core — the engine layer

Status: **current-state, 2026-12-17.** This directory holds the shipping
engine of the `.8bf`: the Vulkan GPU renderer (`gpu/`), the one host-side
colour-management translation unit that survives from the CPU era
(`sim_port/sp_color.c`), the small portability headers the host still
includes (`shims/portability/`) and the vendored Khronos headers
(`third_party/vulkan-headers/`). The CPU engine (`spektra_sim.c`,
`sp_chain.c`, `sp_params.c`, the darktable tree and its shims) was retired at
the GPU cutover; its history is kept at the bottom, because its lessons are
still load-bearing.

## Layout

```
spektra-core/
  gpu/                              the Vulkan renderer (the engine proper)
    SpektraVulkanRenderer.{h,cpp}   the renderer: pass order, buffers, passes
    SpektraParameters.h             RenderParams: the renderer's parameter
                                    surface, consumed via the host's GPU
                                    bridge (hosts/ps8bf/src/sf_gpu_params.cpp)
    SpektraProfileCurves.h          profile-curve table (generated at build)
    SpektraRenderer.h               Renderer base interface + diagnostics
                                    (derived from the OFX renderer)
    SpektraResourceProvider.{h,cpp} resource loading for the renderer
    sf_vulkan{,_device,_gui}.{c,h}  the dynamic Vulkan loader, the device
                                    framework and the GUI framework; the
                                    .8bf imports only KERNEL32/USER32/GDI32,
                                    so Vulkan is resolved at runtime
    shaders/                        16 GLSL compute sources (the render path)
    resources/                      committed build output: 16 SPIR-V
                                    modules + the output-gamut compression
                                    LUT (see resources/README.md)
    data/                           the single source of truth for the data:
                                    spektrafilm/ (28 profiles + archive, 17
                                    optical filters, Hanatos spectral LUT) and
                                    arctic2026beta04/ and athanor2027/
                                    (reflectance data for the Arctic 2026 beta
                                    and Athanor 2027 RGB->raw methods)
    tools/                          the generators: profile-curve tables, GPU
                                    assets, stock lists (host + OFX order)
    test/                           Linux smoke tests (vk_smoke, vk_gui_smoke,
                                    vk_imgui_smoke, vk_tex_smoke) and the
                                    render harness run_render_test.sh
  sim_port/sp_color.{c,h}           host-side colour management (input
                                    decode / output encode); the only
                                    sim_port TU the .8bf still builds
  shims/portability/                assets.h (the embedded RCDATA map) and
                                    pc_json.h (the preset JSON parser),
                                    header-only, both still included by the
                                    host build
  third_party/vulkan-headers/       vendored, kept unmodified (decision D5)
  data/pack                         CPU-era derived pack, git-ignored, no
                                    longer read by anything
```

The `.8bf` itself is built from here by `hosts/ps8bf/CMakeLists.txt`
(MSVC) and `hosts/ps8bf/build-mingw.sh`; the architecture doc
(`docs/ARCHITECTURE.md`) shows how the layers connect, and
`docs/TESTING.md` the gates.

## Provenance

| piece | source | ref |
|---|---|---|
| renderer interface | `chaert-s/spektrafilm-ofx` | `86476afc` (THIRD-PARTY-NOTICES.md §4) |
| film/paper data, filters, spectral LUT | `andreavolpato/spektrafilm` via the OFX tree | `gpu/data/spektrafilm/README.md` |
| Arctic 2026 beta reflectance | `gpu/data/arctic2026beta04/README.md` | — |
| Athanor 2027 reflectance | `gpu/data/athanor2027/README.md` | `826272ba372b018f3051003bfff7f5e53a2feefe` |
| stock lists / OFX order | generated from the data (`gpu/tools/`) | — |

Licences: the renderer's own code is GPL-3.0-or-later; the film data is
CC BY-SA 4.0 (darktable-spektrafilm lineage) - keep attribution, see
`THIRD-PARTY-NOTICES.md`. The data tree's full provenance table lives in
`gpu/data/spektrafilm/README.md`.

## What the host still uses from here

- **`gpu/`** is the whole render: the pass order, the parameter surface
  (`RenderParams`) and the data. The host reaches it through the bridge in
  `hosts/ps8bf/src/sf_gpu_params.cpp` and the render driver in
  `sf_gpu_render.cpp`; the Vulkan bootstrap (`sf_vulkan*`) is compiled into
  the plug-in and resolves Vulkan at runtime (decision D8).
- **`sim_port/sp_color.c`** is host-side colour management only (input-space
  decode and output-space encode around the GPU render). Everything the CPU
  chain did - stage order, clamps, JSON keys - is gone with the CPU engine.
- **`shims/portability/`** is header-only now: `assets.h` maps the embedded
  RCDATA resources, `pc_json.h` parses preset JSON. Both are included by the
  host build; neither links anything.

## History: the Phase 0 extraction spike (2026-10)

The text below is the spike's own record, kept because its findings still
constrain the code. The spike proved the engine survives extraction: full
spectral colour chain plus one spatial filter, standalone, deterministic
(two runs byte-identical), no GPU, no OpenCL, no darktable host.

`spektra_sim.c` needed only two coupling changes: a `dt_print` logging stub,
and a JSON layer for pack/profile parsing (since replaced by `json_mini`).
`spektra_core.c` needed four dt shims:

- `dt_alloc_align_float` / `dt_free_align` - `posix_memalign` 64 B;
  `_aligned_malloc` on MSVC.
- `dt_iop_image_copy(out, in, n)` - **takes a float count, not bytes**
  (darktable `imagebuf.c` `nfloats`). A naive byte-memcpy copies a quarter of
  the buffer and silently corrupts the spatial path - this exact bug was
  found and fixed during the spike via the unsharp smoke.
- `dt_gaussian_kernel_1d` / `dt_gaussian_yvv_coeffs` - copied **verbatim**
  from darktable `gaussian.c` (both kernels must stay byte-identical for GPU
  parity).
- `DT_OMP_FOR()` etc. - expand to nothing when not built with `-fopenmp`;
  the parity harness runs single-threaded and deterministic.

Spike results (gcc, 2026-10): full chain at exact spectral resolution
(`lut_steps = 0`), filmic behaviour confirmed (1.0 input rolls off to ~0.72,
black lands at D-min ~0.001-0.002, Portra+2383 cross-channel contamination
visible), spatial smoke correct after the copy fix.

Decisions the spike left open, and where they landed: the pack question was
settled in favour of the darktable pack plus the merged OFX bandpass
(`tools/sync_pack.py`); the RGB->raw method variants (Mallett2019,
Hanatos2026) are implemented in `sp_params`/the engine and covered by the
harness parity checks; the grain render loop was ported (see
`docs/GRAIN_SYSTEM_ROADMAP.md`); `development_min` is a key on the shared
`sp_params` surface (reachable from `refrender` JSON), not a silent constant.
The remaining open item - OFX GPU goldens - is recorded in
`tools/parity/README.md`.

*Note (2026-12-13): the CPU engine described above was retired at the GPU
cutover; `sp_params`, `refrender` and `tools/parity` no longer exist. The
spike record above is historical.*
