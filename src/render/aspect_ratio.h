#pragma once

#include <cstdint>

// Ultrawide (display_aspect): the 3D cameras draw for the wider shape (Hor+), the presenter shows
// the 1280x720 frame at that shape, and 2D drawn for 16:9 (Scaleform HUD and menus, opaque Bink
// movies, frames without 3D) is narrowed back to the centred 16:9 part. The HUD's full-screen
// layers (vignette) and Bink overlays with alpha over the game stay as wide as the frame.
namespace wet::aspect
{
  // A screen camera's projection aspect widened from 16:9 to the frame's shape (Hor+).
  double WidenAspect(double aspect);
  // The shape the presenter shows the guest frame at: the applied display_aspect, or 16:9.
  double FrameAspect();

  // Fed by render/engine/render_hooks.cpp.
  void OnCreateShader(bool pixel, uint32_t object, uint32_t caller);
  // A DrawVerticesUP / DrawIndexedVerticesUP call's vertex data (the HUD draws with these).
  struct Vertices
  {
    uint32_t data = 0, first = 0, count = 0, stride = 0;
  };
  void BeforeDraw(uint8_t *base, uint32_t device, const Vertices &vertices = {});
  // Before D3D Swap: ends the frame and follows display_aspect changes.
  void BeforeSwap();
} // namespace wet::aspect
