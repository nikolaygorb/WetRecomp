#pragma once

#include <rex/cvar.h>

REXCVAR_DECLARE(double, wet_fov_scale);

namespace rex::ui
{
  class ImGuiDrawer;
} // namespace rex::ui

namespace wet::fov
{
  constexpr double kScaleMin = 0.75;
  constexpr double kScaleMax = 2.2;

  // The gameplay camera's horizontal FOV in degrees, before / after wet_fov_scale
  // (0 until the first camera update).
  float LastGameFov();
  float LastAppliedFov();

  // Registers the dialog hotkey (bind_fov_settings, default F6).
  void Init(rex::ui::ImGuiDrawer *drawer);

  bool IsOpen();

  // Closes the dialog. Must run while the ImGui drawer is still alive.
  void Shutdown();
} // namespace wet::fov
