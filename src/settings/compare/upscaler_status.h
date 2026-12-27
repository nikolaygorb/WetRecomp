#pragma once

#include <string>
#include <string_view>

namespace wet::settings::comparison
{
  struct UpscalerStatus
  {
    enum class State { kStarting, kRunning, kFailed };
    State state = State::kStarting;
    std::string text;
  };

  bool UpscalerOn(std::string_view provider);
  UpscalerStatus ReadUpscalerStatus(std::string_view provider);
}
