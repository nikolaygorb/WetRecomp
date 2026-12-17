#pragma once

#include <cstdint>

namespace wet
{
  constexpr int32_t kConsoleFps = 30;
  constexpr int32_t kDefaultFps = 60;
  constexpr int32_t kMaxFps = 240;

  void InitializeFrameRate();
}
