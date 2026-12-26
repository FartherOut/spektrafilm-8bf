# Third-party notices

spektrafilm-8bf is licensed under **GPL-3.0-or-later**; the full licence is in
[`LICENSE`](LICENSE). This notice accompanies the plug-in and is copied with it
to `hosts/ps8bf/dist/` by `hosts/ps8bf/build.ps1`.

Detailed provenance and reference-only sources are kept in
[`SOURCES.md`](SOURCES.md) and the documents it indexes.

## Manufacturer and physical-product data

Manufacturers retain copyright in items derived from their products, including
lens data, film stock data, camera filters, and other physical products, whether
currently used or added in the future. Such material is cited for provenance;
no endorsement is claimed. Specific manufacturers and product names are not
listed here.

## Software basis and licences

- **spektrafilm** — original film-simulation model and software foundation
  (Andrea Volpato); GPL-3.0 / GPL-3.0-or-later. Upstream data and profile notices
  remain with the vendored data. <https://github.com/andreavolpato/spektrafilm>.
- **spektrafilm OFX** — Vulkan compute renderer, shaders, and parameter
  surface/bridge (Aedan Diez); GPL-3.0. The derived GPU code is distributed under
  GPL-3.0-or-later. <https://github.com/chaert-s/spektrafilm-ofx>.
- **Hanatos / vkdt** — spectral irradiation and sensitivity model
  (Johannes Hanika); BSD-2-Clause. This is a model/reference acknowledgement;
  no vkdt code is linked. <https://github.com/hanatos/vkdt>.
- **darktable** — historical spectral-stage and effects references;
  GPL-3.0-or-later. The retired CPU stage is not shipped.
  <https://github.com/darktable-org/darktable>.
- **spektrafilm-rs** — reference implementation; GPL-3.0; not shipped.
  <https://github.com/turbasvin/spektrafilm-rs>.
- **lensfun** — database and models used for lens-profile fitting; database
  content is CC BY-SA 3.0, and no lensfun code is linked.
  <https://github.com/lensfun/lensfun>.
  <https://creativecommons.org/licenses/by-sa/3.0/>.
- **lenswright** — profile digitisation, fitting, and provenance tool. This
  project licenses lenswright profile data under **CC BY-SA 4.0**; downstream use
  is governed by that licence. See `SOURCES.md` for source details.
  <https://creativecommons.org/licenses/by-sa/4.0/>.
- **colour-science** — build-time spectral tools; BSD-3-Clause; not shipped.
  <https://github.com/colour-science/colour>.
- **Athanor 2027** — reflectance table, CC BY-SA 4.0; no solver code vendored.
  <https://github.com/alchemy-color/athanor>.

Other reference-only implementations and published effects references are
indexed in `SOURCES.md`.

## Bundled software notices

### Dear ImGui — MIT

[Dear ImGui](https://github.com/ocornut/imgui), Copyright (c) 2014-2026 Omar
Cornut, is distributed under the MIT licence. The bundled `imstb_*.h` headers
are dual-licensed MIT or public domain; their headers retain both notices.

```
The MIT License (MIT)

Copyright (c) 2014-2026 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### Khronos Vulkan-Headers — Apache-2.0

[Khronos Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers),
Copyright 2015-2026 The Khronos Group Inc., is used under the **Apache-2.0**
option. Its licence texts are retained in
`spektra-core/third_party/vulkan-headers/LICENSES/`.
Apache-2.0: <https://www.apache.org/licenses/LICENSE-2.0>.

### Athanor 2027 reflectance LUT — CC BY-SA 4.0

By **Paulo Cunha Martins - Alchemy Color (Athanor 2027)**, © 2024–2026;
<https://github.com/alchemy-color/athanor>. Vendored unmodified under
`spektra-core/gpu/data/athanor2027/`; the build converts float16 to float32
without clipping. The table and adapted data are **CC BY-SA 4.0**:
<https://creativecommons.org/licenses/by-sa/4.0/>. Upstream notices are retained
in the data directory; no Athanor solver code is included.
