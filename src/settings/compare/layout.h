#pragma once

#include <imgui.h>

namespace wet::settings::comparison
{
  struct Layout
  {
    ImVec2 origin, end;
    float scale;
    float top, bottom; // The picture is visible between the bars.
    ImVec2 picture_min, picture_max;

    float X(float part) const { return origin.x + (end.x - origin.x) * part; }
  };

  Layout Arrange(ImVec2 origin, ImVec2 size);
}
