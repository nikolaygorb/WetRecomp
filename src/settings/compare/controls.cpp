#include "controls.h"
#include "layout.h"

#include <algorithm>
#include <utility>

#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/ui/window.h>

namespace wet::settings::comparison
{
  using namespace rex::input;

  const std::array<Button, kActions> kButtons{{
      {.86f, 1, "Back", ImGuiKey_Escape, X_INPUT_GAMEPAD_B},
      {0, .05f, "<", ImGuiKey_UpArrow, X_INPUT_GAMEPAD_DPAD_UP},
      {.25f, .30f, ">", ImGuiKey_DownArrow, X_INPUT_GAMEPAD_DPAD_DOWN},
      {.30f, .35f, "<", ImGuiKey_Q, X_INPUT_GAMEPAD_LEFT_SHOULDER},
      {.50f, .55f, ">", ImGuiKey_E, X_INPUT_GAMEPAD_RIGHT_SHOULDER},
      {.55f, .71f, "Use before", ImGuiKey_R, X_INPUT_GAMEPAD_X},
      {.71f, .86f, "Keep after", ImGuiKey_Enter, X_INPUT_GAMEPAD_A},
  }};

  void Controls::Begin()
  {
    End();
    split_ = 0.5f;
    drag_ = gamepad_ = false;
    // The press that opened the viewer isn't one of its actions.
    held_ = UINT16_MAX;
    input_ = static_cast<InputSystem *>(rex::Runtime::instance()->input_system());
    if (input_) input_->AddUIInputBlocker();
  }

  void Controls::End()
  {
    if (auto *input = std::exchange(input_, nullptr)) input->RemoveUIInputBlocker();
  }

  uint16_t Controls::PadButtons() const
  {
    X_INPUT_STATE state{};
    if (!input_ || !input_->window() || !input_->window()->HasFocus() || input_->GetPadStateForUI(&state)) return 0;
    return state.gamepad.buttons;
  }

  void Controls::MoveDivider(const Layout &at)
  {
    const auto &io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    const bool picture = mouse.x >= at.picture_min.x && mouse.x <= at.picture_max.x &&
                         mouse.y > at.top && mouse.y < at.bottom;
    if (ImGui::IsMouseClicked(0)) drag_ = picture;
    if (!ImGui::IsMouseDown(0)) drag_ = false;
    if (drag_) split_ = (mouse.x - at.picture_min.x) / (at.picture_max.x - at.picture_min.x);
    const int step = int(ImGui::IsKeyDown(ImGuiKey_RightArrow) || (held_ & X_INPUT_GAMEPAD_DPAD_RIGHT)) -
                     int(ImGui::IsKeyDown(ImGuiKey_LeftArrow) || (held_ & X_INPUT_GAMEPAD_DPAD_LEFT));
    split_ = std::clamp(split_ + step * std::min(io.DeltaTime, 0.05f) * 0.65f, 0.f, 1.f);
  }

  Action Controls::Hovered(const Layout &at) const
  {
    const auto mouse = ImGui::GetIO().MousePos;
    if (drag_ || mouse.y < at.bottom || mouse.y >= at.bottom + 40 * at.scale) return kActions;
    const auto found = std::ranges::find_if(kButtons, [&](const auto &button) {
      return mouse.x >= at.X(button.from) && mouse.x < at.X(button.to);
    });
    return Action(found - kButtons.begin());
  }

  Action Controls::Read(const Layout &at, ActionSet enabled)
  {
    const auto buttons = PadButtons();
    const uint16_t pressed = buttons & ~std::exchange(held_, buttons);
    const auto &io = ImGui::GetIO();
    if (buttons) gamepad_ = true;
    else if (io.MouseDelta.x || io.MouseDelta.y || ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ||
             ImGui::IsKeyPressed(ImGuiKey_RightArrow))
      gamepad_ = false;
    MoveDivider(at);
    if (ImGui::IsMouseClicked(1)) return kBack;
    const auto clicked = ImGui::IsMouseClicked(0) ? Hovered(at) : kActions;
    for (size_t index = 0; index < kButtons.size(); ++index)
    {
      const auto &button = kButtons[index];
      const bool key = ImGui::IsKeyPressed(button.key, false);
      if (key) gamepad_ = false;
      if (enabled[index] && (key || (pressed & button.pad) || clicked == Action(index))) return Action(index);
    }
    return kActions;
  }
}
