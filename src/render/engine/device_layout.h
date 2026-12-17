#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace wet::engine
{
  inline constexpr uint32_t kRingCursor = 48, kRingSafeEnd = 56;
  inline constexpr uint32_t kConstantBegin = 1920;
  inline constexpr uint32_t kSurfaceInfo = 10368, kColorInfo = 10372, kDepthInfo = 10376;
  inline constexpr uint32_t kDepthControl = 10548, kTilingFlags = 10940;
  inline constexpr uint32_t kViewport = 12656, kPixelShader = 12700, kVertexShader = 12704;
  inline constexpr uint32_t kTileCount = 12756, kRecording = 13516;
  inline constexpr uint32_t kDeviceBytes = kRecording + 4;
  inline constexpr uint32_t kDisplayWidth = 1280, kDisplayHeight = 720;
  inline constexpr uint32_t kCameraWorld = 16, kCameraProjection = 80;
  inline constexpr uint32_t kCameraView = 512, kCameraViewProjection = 576;
  inline constexpr uint32_t kCameraBytes = 640;
  inline constexpr uint32_t kRenderSimulationTime = 0x83501288;
  // PA_CL_VPORT_XSCALE / XOFFSET as SetViewport (83062D50) computes them, and their dirty bits.
  inline constexpr uint32_t kViewportXScale = 10504, kViewportXOffset = 10508;
  inline constexpr uint32_t kDirtyLow = 20, kViewportDirty = 0x07E00000;
  // The bound surfaces SetViewport clips to; with tiling flag 0x10, the size at kTiledSize.
  inline constexpr uint32_t kColorSurface = 12448, kDepthSurface = 12464, kTiledSize = 13188;

  // Scaleform's shader creation: the HUD renderer (hud::A2MRendererXbox360Impl) creates its
  // vertex shaders in sub_82C7A108 / sub_82C7A088; its pixel shaders are shared with other
  // systems, so its draws are told by the vertex shader. The stock GRendererXbox360Impl creates
  // both in sub_82D739B0 / sub_82D73AC0.
  inline constexpr bool ScaleformShaderCaller(bool pixel, uint32_t caller)
  {
    return pixel ? caller >= 0x82D73AC0 && caller < 0x82D73C60
                 : (caller >= 0x82C7A088 && caller < 0x82C7A220) ||
                       (caller >= 0x82D739B0 && caller < 0x82D73AC0);
  }

  inline uint32_t Be32(const uint8_t *p)
  {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  }
  inline float BeFloat(const uint8_t *p)
  {
    return std::bit_cast<float>(Be32(p));
  }
  inline void PutBe32(uint8_t *p, uint32_t value)
  {
    for (unsigned i = 0; i < 4; ++i)
      p[i] = uint8_t(value >> (24 - 8 * i));
  }

  struct DeviceSnapshot
  {
    uint32_t surface = 0, color = 0, depth = 0, depth_control = 0;
    uint32_t vs = 0, ps = 0;
    uint32_t tiling_flags = 0, tile_count = 0, recording = 0;
    bool tiling = false, viewport_valid = false;
    // A one-tile scene covers the full viewport. Recorded buffers and multi-tile
    // replay must not contain session/frame-specific markers.
    bool CanAnnotate() const { return !recording && (!tiling || tile_count == 1); }
    std::array<uint32_t, 4> viewport{};
    uint64_t Area() const { return uint64_t(viewport[2]) * viewport[3]; }
    bool MainViewport() const
    {
      // WET keeps the main guest viewport at display width, also at native
      // render scales. The 640x360 pass reuses camera constants and depth;
      // accepting it replaces the scene view with a post-process target.
      return viewport_valid && Area() >= 640 * 360 && viewport[2] == kDisplayWidth &&
             uint64_t(viewport[0]) + viewport[2] <= kDisplayWidth &&
             uint64_t(viewport[1]) + viewport[3] <= kDisplayHeight &&
             viewport[2] * 5 >= viewport[3] * 6 && viewport[2] <= viewport[3] * 3;
    }
    bool SameTargets(const DeviceSnapshot &other) const
    {
      // XDK may resolve the scene through a format alias at the same EDRAM
      // base. Pitch/MSAA, depth and viewport must still agree.
      return (surface & 0x3FFFF) == (other.surface & 0x3FFFF) &&
             (color & 0x1FFF) == (other.color & 0x1FFF) && depth == other.depth && viewport_valid &&
             other.viewport_valid && viewport == other.viewport;
    }
  };

  inline bool SnapshotDevice(std::span<const uint8_t> bytes, DeviceSnapshot &out)
  {
    if (bytes.size() < kDeviceBytes)
      return false;
    out.surface = Be32(bytes.data() + kSurfaceInfo);
    out.color = Be32(bytes.data() + kColorInfo);
    out.depth = Be32(bytes.data() + kDepthInfo);
    out.depth_control = Be32(bytes.data() + kDepthControl);
    out.vs = Be32(bytes.data() + kVertexShader);
    out.ps = Be32(bytes.data() + kPixelShader);
    out.tiling_flags = bytes[kTilingFlags];
    out.tiling = (out.tiling_flags & 0x20) != 0;
    out.tile_count = Be32(bytes.data() + kTileCount);
    out.recording = Be32(bytes.data() + kRecording);
    out.viewport_valid = true;
    for (size_t i = 0; i < out.viewport.size(); ++i)
    {
      const float value = BeFloat(bytes.data() + kViewport + i * 4);
      if (!std::isfinite(value) || value < 0 || value > 16384 || value != std::floor(value))
      {
        out.viewport_valid = false;
        out.viewport[i] = 0;
      }
      else
        out.viewport[i] = uint32_t(value);
    }
    out.viewport_valid &= out.viewport[2] != 0 && out.viewport[3] != 0;
    return true;
  }
} // namespace wet::engine
