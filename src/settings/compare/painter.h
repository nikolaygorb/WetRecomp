#pragma once

#include <string>

#include "controls.h"
#include "guest_frame.h"

namespace wet::settings::comparison
{
  struct Layout;
  struct Option;

  struct View
  {
    const Option &option;
    const Picture &before, &after;
    bool ready;
    const std::string &message;
    const std::string &note; // Says how the picture after differs from its label.
    ActionSet enabled;
    Action hovered;
    float split;
    bool gamepad;
  };

  void Paint(const Layout &at, const View &view);
}
