#pragma once

#include <array>
#include <bitset>
#include <cstdint>

#include <imgui.h>

namespace rex::input { class InputSystem; }

namespace wet::settings::comparison
{
  struct Layout;

  enum Action { kBack, kPrevious, kNext, kLower, kHigher, kUseBefore, kKeepAfter, kActions };
  using ActionSet = std::bitset<kActions>;

  struct Button
  {
    float from, to; // Parts of the bar's width.
    const char *label;
    ImGuiKey key;
    uint16_t pad;
  };
  extern const std::array<Button, kActions> kButtons;

  // The guest reads a neutral pad between Begin and End.
  class Controls
  {
  public:
    ~Controls() { End(); }

    void Begin();
    void End();
    Action Read(const Layout &at, ActionSet enabled);
    Action Hovered(const Layout &at) const;
    float Split() const { return split_; }
    bool Gamepad() const { return gamepad_; }

  private:
    uint16_t PadButtons() const;
    void MoveDivider(const Layout &at);

    rex::input::InputSystem *input_ = nullptr;
    float split_ = 0.5f;
    bool drag_ = false, gamepad_ = false;
    uint16_t held_ = 0;
  };
}
