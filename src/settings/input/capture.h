#pragma once

#include <optional>
#include <string>

namespace rex::ui { class Window; }

namespace wet::settings::input
{
  struct CaptureResult
  {
    std::optional<std::string> key;
  };

  void Attach(rex::ui::Window *window);
  void Detach();
  bool Begin();
  void Cancel();
  std::optional<CaptureResult> Take();
}