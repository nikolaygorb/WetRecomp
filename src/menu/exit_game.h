#pragma once

namespace rex::ui { class Window; }

namespace wet::menu
{
  void SetExitWindow(rex::ui::Window *window);
  bool RequestExit();
}