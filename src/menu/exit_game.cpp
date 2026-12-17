#include "exit_game.h"

#include <mutex>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

namespace wet::menu
{
  namespace
  {
    std::mutex window_mutex;
    rex::ui::Window *exit_window = nullptr;
  }

  void SetExitWindow(rex::ui::Window *window)
  {
    std::lock_guard lock(window_mutex);
    exit_window = window;
  }

  bool RequestExit()
  {
    std::lock_guard lock(window_mutex);
    auto *window = exit_window;
    return window && window->app_context().CallInUIThreadDeferred([window] {
      {
        std::lock_guard lock(window_mutex);
        if (exit_window != window) return;
      }
      window->RequestClose();
    });
  }
}