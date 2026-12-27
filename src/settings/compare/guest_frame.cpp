#include "guest_frame.h"

#include <cstring>
#include <exception>

#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/presenter.h>

namespace wet::settings::comparison
{
  namespace
  {
    constexpr uint32_t kMaxSide = 8192;
    constexpr uint64_t kMaxPixels = 24u * 1024 * 1024;
    constexpr size_t kPixelBytes = 4;

    bool Usable(const rex::ui::RawImage &frame)
    {
      const size_t row = size_t(frame.width) * kPixelBytes;
      return frame.width && frame.height && frame.width <= kMaxSide && frame.height <= kMaxSide &&
             uint64_t(frame.width) * frame.height <= kMaxPixels && frame.stride >= row &&
             frame.data.size() >= frame.stride * (size_t(frame.height) - 1) + row;
    }

    // CreateTexture takes tightly packed RGBA, the presenter gives padded RGBX.
    void PackOpaque(rex::ui::RawImage &frame)
    {
      const size_t row = size_t(frame.width) * kPixelBytes;
      for (size_t y = 0; y < frame.height; ++y)
      {
        auto *packed = frame.data.data() + row * y;
        if (frame.stride != row) std::memmove(packed, frame.data.data() + frame.stride * y, row);
        for (size_t alpha = kPixelBytes - 1; alpha < row; alpha += kPixelBytes) packed[alpha] = 255;
      }
    }
  }

  Picture CaptureGuestFrame(rex::ui::ImmediateDrawer &drawer)
  {
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    auto *presenter = graphics ? graphics->presenter() : nullptr;
    if (!presenter) return {};
    try
    {
      rex::ui::RawImage frame;
      if (!presenter->CaptureGuestOutput(frame) || !Usable(frame)) return {};
      PackOpaque(frame);
      return drawer.CreateTexture(frame.width, frame.height, rex::ui::ImmediateTextureFilter::kLinear, false,
                                  frame.data.data());
    }
    catch (const std::exception &error)
    {
      REXLOG_WARN("Compare graphics: {}", error.what());
      return {};
    }
  }
}
