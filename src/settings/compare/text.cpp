#include "text.h"
#include "layout.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <filesystem>

#include <rex/filesystem.h>
#include <rex/logging.h>

namespace wet::settings::comparison
{
  namespace
  {
    // The atlas is built once and a scaled glyph blurs: a font for each range of window sizes.
    constexpr std::array kFontSizes{24.f, 48.f, 96.f};
    constexpr float kTextSize = 20;
    std::array<ImFont *, kFontSizes.size()> fonts{};

    ImFont *FontFor(float size)
    {
      const auto fit = std::ranges::lower_bound(kFontSizes, size);
      auto *font = fonts[std::min<size_t>(fit - kFontSizes.begin(), fonts.size() - 1)];
      return font ? font : ImGui::GetFont();
    }
  }

  void LoadFonts(ImFontAtlas *atlas)
  {
    const auto file = rex::filesystem::GetExecutableFolder() / "launcher" / "fonts" / "AlfaSlabOne-Regular.ttf";
    const auto path = rex::path_to_utf8(file);
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
    {
      REXLOG_WARN("Compare graphics: no {}, the overlay's font is used", path);
      return;
    }
    for (size_t index = 0; index < fonts.size(); ++index)
      fonts[index] = atlas->AddFontFromFileTTF(path.c_str(), kFontSizes[index]);
  }

  void DrawLabel(const Layout &at, float center, float y, float room, ImU32 color, const std::string &text)
  {
    const float full = kTextSize * at.scale;
    const float width = std::max(1.f, FontFor(full)->CalcTextSizeA(full, FLT_MAX, 0, text.c_str()).x);
    const float fit = std::min(1.f, room * (at.end.x - at.origin.x) / width);
    const float size = full * fit;
    ImGui::GetForegroundDrawList()->AddText(FontFor(size), size, {at.X(center) - width * fit / 2, y - size / 2},
                                            color, text.c_str());
  }
}
