#include "layout.h"
#include "render/aspect_ratio.h"

#include <algorithm>

#include <rex/ui/flags.h>

namespace wet::settings::comparison
{
  Layout Arrange(ImVec2 origin, ImVec2 size)
  {
    Layout at{};
    at.origin = origin;
    at.end = {origin.x + size.x, origin.y + size.y};
    at.scale = std::min(size.x / 960, size.y / 510);
    at.top = origin.y + 38 * at.scale;
    at.bottom = at.end.y - 74 * at.scale;
    auto picture = size;
    if (REXCVAR_GET(present_letterbox))
    {
      const float ratio = float(aspect::FrameAspect());
      picture = {std::min(size.x, size.y * ratio), std::min(size.y, size.x / ratio)};
    }
    at.picture_min = {origin.x + (size.x - picture.x) / 2, origin.y + (size.y - picture.y) / 2};
    at.picture_max = {at.picture_min.x + picture.x, at.picture_min.y + picture.y};
    return at;
  }
}
