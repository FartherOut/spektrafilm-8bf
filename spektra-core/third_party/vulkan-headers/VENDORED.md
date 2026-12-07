# Khronos Vulkan Headers (vendored)

The Vulkan **C** headers, vendored so the plug-in builds self-contained.
mingw-w64 does not ship them and the shipping build must not depend on an
external Vulkan SDK (decision D5 in `docs/VULKAN_GPU_PLAN.md`); the Vulkan API
is reached at runtime through a dynamic loader
(`spektra-core/gpu/sf_vulkan.c`), so no Vulkan import library is linked and the
`.8bf` import-table invariant (KERNEL32 / USER32 / GDI32 only) is preserved.

## Provenance

| | |
|---|---|
| Source | <https://github.com/KhronosGroup/Vulkan-Headers> |
| Tag | `v1.4.370` |
| Commit | `ca4ece43971296ea761ab4d80425b2bdc142db71` |
| Vendored | 2026-12-07 |
| Licence | `Apache-2.0 OR MIT` (this project uses the Apache-2.0 option); see `LICENSE.md` and `LICENSES/` |
| Copyright | 2015-2026 The Khronos Group Inc. |

## What was copied

- `include/vulkan/*.h` — the 22 C headers (`vulkan.h`, `vulkan_core.h`,
  `vk_platform.h`, `vk_icd.h`, `vk_layer.h` and the per-platform headers).
- `include/vk_video/*.h` — the 12 video-codec headers `vulkan_core.h` includes
  for the `VK_KHR_video_*` extensions.
  These are the headers the C build includes, as `<vulkan/vulkan.h>` with
  `-Ispektra-core/third_party/vulkan-headers/include` on the include path.
- `LICENSE.md` and `LICENSES/` — the upstream licence summary and the full
  Apache-2.0 / MIT texts, kept unmodified.

## What was deliberately left out

- The C++ bindings (`vulkan.hpp`, `vulkan_structs.hpp`, `vulkan_funcs.hpp`,
  `vulkan_handles.hpp`, `*.cppm` and friends, ~20 MB). This project is C; the
  renderer and the ImGui Vulkan backend both use the C API, so the RAII
  bindings are never included.
- `registry/`, `tests/`, the build files. Those generate or test the headers;
  they are not needed to consume them.

The headers are otherwise byte-for-byte upstream. To refresh, re-copy
`include/vulkan/*.h`, `include/vk_video/*.h`, `LICENSE.md` and `LICENSES/` from
a new tag and update the table above and `THIRD-PARTY-NOTICES.md`.
