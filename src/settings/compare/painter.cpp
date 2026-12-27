#include "painter.h"
#include "layout.h"
#include "options.h"
#include "text.h"

#include <algorithm>

#include <fmt/format.h>

namespace wet::settings::comparison
{
  namespace
  {
    // The launcher's theme (launcher/launcher.toml).
    constexpr auto kBackdrop = IM_COL32(12, 5, 4, 255), kPanel = IM_COL32(23, 11, 9, 245);
    constexpr auto kButton = IM_COL32(74, 36, 25, 240), kHot = IM_COL32(163, 20, 14, 255);
    constexpr auto kInk = IM_COL32(244, 233, 220, 255), kDim = IM_COL32(191, 165, 147, 255);
    constexpr auto kAccent = IM_COL32(238, 90, 62, 255), kGold = IM_COL32(242, 193, 78, 255);

    void PaintPicture(const Layout &at, const Picture &picture, float from, float to)
    {
      if (!picture || from >= to) return;
      auto *draw = ImGui::GetForegroundDrawList();
      // Both pictures keep the same bounds: the divider only moves the clips.
      draw->PushClipRect({from, at.picture_min.y}, {to, at.picture_max.y}, true);
      draw->AddImage(reinterpret_cast<ImTextureID>(picture.get()), at.picture_min, at.picture_max);
      draw->PopClipRect();
    }

    void PaintDivider(const Layout &at, float edge)
    {
      auto *draw = ImGui::GetForegroundDrawList();
      draw->AddLine({edge, at.top}, {edge, at.bottom}, kAccent, std::max(1.f, 2 * at.scale));
      const float radius = 16 * at.scale, room = radius + at.scale;
      const float left = at.picture_min.x + room;
      const ImVec2 grip{std::clamp(edge, left, std::max(left, at.picture_max.x - room)), (at.top + at.bottom) / 2};
      draw->AddCircleFilled(grip, radius, kPanel);
      draw->AddCircle(grip, radius, kAccent, 32, at.scale);
      for (const float side : {-1.f, 1.f})
      {
        const float base = grip.x + side * 3 * at.scale, half = 5 * at.scale;
        draw->AddTriangleFilled({grip.x + side * 10 * at.scale, grip.y}, {base, grip.y - half},
                                {base, grip.y + half}, kAccent);
      }
    }

    void PaintMessage(const Layout &at, const std::string &message)
    {
      const float middle = (at.origin.y + at.end.y) / 2, half = 24 * at.scale;
      ImGui::GetForegroundDrawList()->AddRectFilled({at.origin.x, middle - half}, {at.end.x, middle + half}, kPanel);
      DrawLabel(at, .5f, middle, .95f, kGold, message);
    }

    void PaintHeader(const Layout &at, const View &view)
    {
      const auto &option = view.option;
      const float row = (at.origin.y + at.top) / 2;
      ImGui::GetForegroundDrawList()->AddRectFilled(at.origin, {at.end.x, at.top}, kPanel);
      DrawLabel(at, .21f, row, .4f, kInk, "Before   " + option.choices[option.before].label);
      DrawLabel(at, .5f, row, .14f, kAccent, fmt::format("{:.0f}%", view.split * 100));
      DrawLabel(at, .79f, row, .4f, kGold, "After   " + option.choices[option.after].label +
                                              (view.note.empty() ? "" : ": " + view.note));
    }

    void PaintButtons(const Layout &at, const View &view, bool many_values)
    {
      const float row = at.bottom + 20 * at.scale;
      for (size_t index = 0; index < kButtons.size(); ++index)
      {
        if (!many_values && (index == kLower || index == kHigher)) continue;
        const auto &button = kButtons[index];
        const bool enabled = view.enabled[index];
        ImGui::GetForegroundDrawList()->AddRectFilled(
            {at.X(button.from) + at.scale, at.bottom + at.scale},
            {at.X(button.to) - at.scale, at.bottom + 39 * at.scale},
            enabled && view.hovered == Action(index) ? kHot : kButton, 3 * at.scale);
        DrawLabel(at, (button.from + button.to) / 2, row, button.to - button.from - .01f,
                  !enabled ? kDim : index == kKeepAfter ? kGold : kInk, button.label);
      }
    }

    void PaintFooter(const Layout &at, const View &view)
    {
      const auto &option = view.option;
      const bool many_values = option.choices.size() > 2;
      ImGui::GetForegroundDrawList()->AddRectFilled({at.origin.x, at.bottom}, at.end, kPanel);
      PaintButtons(at, view, many_values);
      const float row = at.bottom + 20 * at.scale;
      DrawLabel(at, .15f, row, .19f, kInk, option.label);
      DrawLabel(at, .425f, row, many_values ? .14f : .23f, kGold, option.choices[option.after].label);
      DrawLabel(at, .5f, at.bottom + 56 * at.scale, .96f, kDim, view.gamepad ?
          "Left/right slide    Up/down setting    LB/RB value    X before    A after    B back" :
          "Drag to slide    Up/down setting    Q/E value    R before    Enter after    Esc back");
    }
  }

  void Paint(const Layout &at, const View &view)
  {
    ImGui::GetForegroundDrawList()->AddRectFilled(at.origin, at.end, kBackdrop);
    if (view.ready)
    {
      const float edge = at.picture_min.x + (at.picture_max.x - at.picture_min.x) * view.split;
      PaintPicture(at, view.before, at.picture_min.x, edge);
      PaintPicture(at, view.after, edge, at.picture_max.x);
      PaintDivider(at, edge);
    }
    else
    {
      PaintPicture(at, view.before, at.picture_min.x, at.picture_max.x);
      PaintMessage(at, view.message);
    }
    PaintHeader(at, view);
    PaintFooter(at, view);
  }
}
