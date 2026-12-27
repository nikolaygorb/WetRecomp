#pragma once

#include <cstdint>

namespace wet::button_icons
{
  // Called with each Scaleform image the stream image loader returns.
  void OnImageLoaded(uint32_t image);

  // The mod owns the hook of the stream image loader (82B9AC80). Other code that needs to see
  // the images can register here: it is called after each load, with the stream and the image
  // (0 if the load failed).
  using ImageLoadedObserver = void (*)(uint8_t *base, uint32_t stream, uint32_t image);
  void SetImageLoadedObserver(ImageLoadedObserver observer);
}
