/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SpektraVulkanRenderer.h — the VulkanRenderer declaration (see the .cpp for
 * the port's origin and adaptations). Derived from chaert-s/spektrafilm-ofx
 * (GPL-3.0-or-later), pinned at upstream/spektrafilm-ofx (86476afc).
 * THIRD-PARTY-NOTICES.md section 4.
 */
#pragma once

#include <memory>
#include <string>

#include "SpektraRenderer.h"

namespace spektrafilm {

using VulkanPassDiagnostics = RendererPassDiagnostics;
using VulkanRenderDiagnostics = RendererDiagnostics;

class VulkanRenderer final : public Renderer {
public:
  VulkanRenderer();
  ~VulkanRenderer() override;

  VulkanRenderer(const VulkanRenderer &) = delete;
  VulkanRenderer &operator=(const VulkanRenderer &) = delete;

  bool isAvailable() const override;
  const VulkanRenderDiagnostics &lastDiagnostics() const override;
  const std::string &lastError() const override;
  void releaseTransientResources() override;

  bool render(
    const ImageView &source,
    const MutableImageView &destination,
    const RenderWindow &window,
    const RenderParams &params,
    double time
  ) override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  VulkanRenderDiagnostics lastRenderDiagnostics_;
  std::string lastRenderError_;
};

} // namespace spektrafilm
