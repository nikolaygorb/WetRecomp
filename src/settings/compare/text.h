#pragma once

#include <string>

#include <imgui.h>

namespace wet::settings::comparison
{
  struct Layout;

  void LoadFonts(ImFontAtlas *atlas);
  // Centred at (center, y); center and room are parts of the width. Shrinks to fit the room.
  void DrawLabel(const Layout &at, float center, float y, float room, ImU32 color, const std::string &text);
}
