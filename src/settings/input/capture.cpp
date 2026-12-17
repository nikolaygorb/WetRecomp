#include "capture.h"

#include <mutex>
#include <unordered_set>
#include <utility>

#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

namespace wet::settings::input
{
  namespace
  {
    using Key = rex::ui::VirtualKey;
    using Button = rex::ui::MouseEvent::Button;

    bool Modifier(Key key)
    {
      switch (key)
      {
      case Key::kShift: case Key::kLShift: case Key::kRShift:
      case Key::kControl: case Key::kLControl: case Key::kRControl:
      case Key::kMenu: case Key::kLMenu: case Key::kRMenu: return true;
      default: return false;
      }
    }

    class Capture final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      rex::input::InputSystem *blocked = nullptr;
      std::optional<CaptureResult> result;

      void ResetPending()
      {
        candidate.clear();
        key = Key::kNone;
        button.reset();
      }

      void ResetEvents()
      {
        swallowed_keys.clear();
        swallowed_buttons.clear();
      }

      void Finish(std::optional<std::string> value)
      {
        if (!blocked) return;
        std::exchange(blocked, nullptr)->RemoveUIInputBlocker();
        result = CaptureResult{std::move(value)};
        ResetPending();
      }

      void OnKeyDown(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!blocked) return;
        event.set_handled(true);
        const auto pressed = event.virtual_key();
        if (event.prev_state()) return;
        swallowed_keys.insert(pressed);
        if (pressed == Key::kEscape) { Finish(std::nullopt); return; }
        if (button || (key != Key::kNone && !Modifier(key))) return;
        auto name = rex::ui::VirtualKeyToString(pressed);
        if (name.empty()) return;
        if (!Modifier(pressed))
        {
          if (event.is_shift_pressed()) name = "Shift+" + name;
          if (event.is_alt_pressed()) name = "Alt+" + name;
          if (event.is_ctrl_pressed()) name = "Ctrl+" + name;
        }
        key = pressed;
        candidate = std::move(name);
      }

      void OnKeyUp(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto released = event.virtual_key();
        if (!swallowed_keys.erase(released)) return;
        event.set_handled(true);
        if (blocked && key == released) Finish(std::move(candidate));
      }

      void OnKeyChar(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (blocked || !swallowed_keys.empty()) event.set_handled(true);
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!blocked) return;
        event.set_handled(true);
        swallowed_buttons.insert(event.button());
        if (button || (key != Key::kNone && !Modifier(key))) return;
        switch (event.button())
        {
        case Button::kLeft: candidate = "LMB"; break;
        case Button::kRight: candidate = "RMB"; break;
        case Button::kMiddle: candidate = "MMB"; break;
        case Button::kX1: candidate = "MB4"; break;
        case Button::kX2: candidate = "MB5"; break;
        default: return;
        }
        key = Key::kNone;
        button = event.button();
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!swallowed_buttons.erase(event.button())) return;
        event.set_handled(true);
        if (blocked && button == event.button()) Finish(std::move(candidate));
      }

      void OnMouseMove(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (blocked) event.set_handled(true);
      }

      void OnMouseWheel(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!blocked) return;
        event.set_handled(true);
        if (!button && (key == Key::kNone || Modifier(key)) && event.scroll_y())
          Finish(event.scroll_y() > 0 ? "WheelUp" : "WheelDown");
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        Finish(std::nullopt);
        ResetEvents();
      }

      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        Finish(std::nullopt);
        ResetEvents();
        window = nullptr;
      }

    private:
      std::string candidate;
      Key key = Key::kNone;
      std::optional<Button> button;
      std::unordered_set<Key> swallowed_keys;
      std::unordered_set<Button> swallowed_buttons;
    } listener;
  }

  void Attach(rex::ui::Window *window)
  {
    if (!window) return;
    window->AddInputListener(&listener, 1024);
    window->AddListener(&listener);
    std::lock_guard lock(listener.mutex);
    listener.window = window;
  }

  void Detach()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(listener.mutex);
      window = std::exchange(listener.window, nullptr);
      listener.Finish(std::nullopt);
      listener.ResetEvents();
    }
    if (!window) return;
    window->RemoveInputListener(&listener);
    window->RemoveListener(&listener);
  }

  bool Begin()
  {
    std::lock_guard lock(listener.mutex);
    if (!listener.window || listener.blocked) return false;
    auto *runtime = rex::Runtime::instance();
    auto *system = runtime ? dynamic_cast<rex::input::InputSystem *>(runtime->input_system()) : nullptr;
    if (!system) return false;
    listener.result.reset();
    listener.ResetPending();
    system->AddUIInputBlocker();
    listener.blocked = system;
    return true;
  }

  void Cancel()
  {
    std::lock_guard lock(listener.mutex);
    listener.Finish(std::nullopt);
  }

  std::optional<CaptureResult> Take()
  {
    std::lock_guard lock(listener.mutex);
    return std::exchange(listener.result, std::nullopt);
  }
}