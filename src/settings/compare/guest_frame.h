#pragma once

#include <memory>

#include <rex/ui/immediate_drawer.h>

namespace wet::settings::comparison
{
  using Picture = std::unique_ptr<rex::ui::ImmediateTexture>;

  // Null when the presenter has no usable frame.
  Picture CaptureGuestFrame(rex::ui::ImmediateDrawer &drawer);
}
