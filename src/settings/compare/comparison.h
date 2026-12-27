#pragma once

#include <functional>

struct ImFontAtlas;
namespace rex::ui { class ImGuiDrawer; class ImmediateDrawer; }
namespace wet::settings { class Session; }

namespace wet::settings::comparison
{
  // Before Init, while the overlay builds its fonts.
  void AddFonts(ImFontAtlas *atlas);
  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate,
            std::function<bool()> other_overlay);
  void Shutdown();
  bool Active();
  void OnSwap();

  // Called by the guest's Scaleform thread, which owns the session.
  bool Open(const Session &session);
  // True once the viewer is closed. Moves the picked value to the session's draft.
  bool Finish(Session &session);
}
