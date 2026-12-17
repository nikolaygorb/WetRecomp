#include "pointer.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <mutex>
#include <utility>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/ui/flags.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include "mod/mouse_look/mouse_look.h"
#include "render/aspect_ratio.h"

REXCVAR_DEFINE_BOOL(wet_mouse_menu_pointer, true, "Mouse", "Enable mouse navigation in WET menus")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace wet::menu
{
  namespace
  {
    using Button = rex::ui::MouseEvent::Button;
    using Clock = std::chrono::steady_clock;
    constexpr auto kEventLifetime = std::chrono::milliseconds(300);

    struct Event
    {
      char action;
      int x, y;
      Clock::time_point time;
    };

    class Pointer final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      std::string screen;
      std::deque<Event> events;
      Clock::time_point last_poll{};
      int wheel_remainder = 0;

      void Reset()
      {
        SetScreen({});
        mouse::MouseLook::Get().ReleaseMenuPointer();
      }

      void SetScreen(std::string_view next)
      {
        screen = next;
        right_screen.clear();
        events.clear();
        wheel_remainder = 0;
      }

      void OnMouseMove(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (Active()) Push('m', event);
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!Active()) return;
        if (event.button() == Button::kLeft)
        {
          left = true;
          Push('d', event);
        }
        else if (event.button() == Button::kRight)
        {
          right = true;
          right_screen = screen;
        }
        else
          return;
        event.set_handled(true);
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto button = event.button();
        if ((button == Button::kLeft && std::exchange(left, false)) ||
            (button == Button::kRight && std::exchange(right, false)))
        {
          if (Active())
          {
            if (button == Button::kLeft) Push('u', event);
            else if (right_screen == screen) Push('b', event);
          }
          event.set_handled(true);
        }
      }

      void OnMouseWheel(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!Active() || !event.scroll_y()) return;
        constexpr int detent = rex::ui::MouseEvent::kScrollPerDetent;
        const int scroll = wheel_remainder + std::clamp(event.scroll_y(), -8 * detent, 8 * detent);
        wheel_remainder = scroll % detent;
        const int steps = scroll / detent;
        for (int step = 0; step < std::abs(steps); ++step)
          Push(steps > 0 ? '+' : '-', event);
        event.set_handled(true);
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        Reset();
        left = right = false;
      }

      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        Reset();
        window = nullptr;
        left = right = false;
      }

    private:
      bool left = false;
      bool right = false;
      std::string right_screen;

      bool Active() const
      {
        return window && window->HasFocus() && !screen.empty() &&
               Clock::now() - last_poll < kEventLifetime && REXCVAR_GET(wet_mouse_menu_pointer) &&
               !mouse::MouseLook::Get().RefreshOverlayOnUiThread();
      }

      void Push(char action, const rex::ui::MouseEvent &event)
      {
        const double width = window->GetActualPhysicalWidth();
        const double height = window->GetActualPhysicalHeight();
        if (!width || !height) return;

        // The front-end and pause movies use a 1280 x 720 stage in the 16:9 video output.
        // With display_aspect the frame is shown wider and the stage stays 16:9 in its centre.
        constexpr double stage_width = 1280;
        constexpr double stage_height = 720;
        const double frame_width = stage_height * aspect::FrameAspect();
        double scale_x = width / frame_width;
        double scale_y = height / stage_height;
        const bool overscan = REXCVAR_GET(present_allow_overscan_cutoff);
        const int safe_x = REXCVAR_GET(present_safe_area_x);
        const int safe_y = REXCVAR_GET(present_safe_area_y);
        const double max_x = scale_x * (overscan && safe_x > 0 && safe_x < 100 ? 100.0 / safe_x : 1.0);
        const double max_y = scale_y * (overscan && safe_y > 0 && safe_y < 100 ? 100.0 / safe_y : 1.0);
        if (REXCVAR_GET(present_letterbox))
          scale_x = scale_y = std::min(std::max(scale_x, scale_y), std::min(max_x, max_y));
        else
        {
          const double scale = std::max(scale_x, scale_y);
          scale_x = std::min(scale, max_x);
          scale_y = std::min(scale, max_y);
        }
        const double image_width = stage_width * scale_x;
        const double image_height = stage_height * scale_y;
        const double x = (event.x() - (width - image_width) / 2) * stage_width / image_width;
        const double y = (event.y() - (height - image_height) / 2) * stage_height / image_height;
        const bool inside = x >= 0 && y >= 0 && x < stage_width && y < stage_height;
        const Event sample{action, inside ? int(x) : -1, inside ? int(y) : -1, Clock::now()};
        if (action == 'm' && !events.empty() && events.back().action == 'm')
          events.back() = sample;
        else if (events.size() < 32)
          events.push_back(sample);
      }
    } pointer;
  }

  void AttachPointer(rex::ui::Window *window)
  {
    if (!window) return;
    std::lock_guard lock(pointer.mutex);
    pointer.window = window;
    // Let binding capture handle the event before menu navigation and mnk.
    window->AddInputListener(&pointer, 512);
    window->AddListener(&pointer);
  }

  void DetachPointer()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(pointer.mutex);
      pointer.Reset();
      window = std::exchange(pointer.window, nullptr);
    }
    if (!window) return;
    window->RemoveInputListener(&pointer);
    window->RemoveListener(&pointer);
  }

  std::string PollPointer(std::string_view screen)
  {
    std::lock_guard lock(pointer.mutex);
    if (!pointer.window || screen.empty() || !REXCVAR_GET(wet_mouse_menu_pointer) ||
        !mouse::MouseLook::Get().RefreshMenuPointer())
    {
      pointer.Reset();
      return "!";
    }
    const auto now = Clock::now();
    const bool reset = pointer.screen != screen || now - pointer.last_poll >= kEventLifetime;
    pointer.last_poll = now;
    if (reset)
    {
      pointer.SetScreen(screen);
      return "!";
    }
    std::string result;
    for (const auto &event : pointer.events)
      if (now - event.time < kEventLifetime)
        fmt::format_to(std::back_inserter(result), "{},{},{};", event.action, event.x, event.y);
    pointer.events.clear();
    return result;
  }

  void ReleasePointer(std::string_view screen)
  {
    std::lock_guard lock(pointer.mutex);
    if (pointer.screen == screen) pointer.Reset();
  }
}
