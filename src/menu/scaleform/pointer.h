#pragma once

#include <string>
#include <string_view>

namespace rex::ui { class Window; }

namespace wet::menu
{
  void AttachPointer(rex::ui::Window *window);
  void DetachPointer();
  std::string PollPointer(std::string_view screen);
  void ReleasePointer(std::string_view screen);
}
