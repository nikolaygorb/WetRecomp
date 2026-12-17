#include "aspect_ratio.h"
#include "engine/device_layout.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <mutex>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ui/display_aspect.h>

REX_EXTERN(__imp__sub_83062D50); // D3DDevice_SetViewport(device, x, y, width, height, min_z, max_z)
REX_EXTERN(__imp__sub_82C6E010); // The movie player's frame draw.
REX_EXTERN(__imp__sub_82D38890); // SetPerspectiveProjectionOffCenter(projection, l, r, b, t, n, f)
REX_EXTERN(__imp__sub_82D388F0); // SetPerspectiveProjectionOffCenter, built by sub_82CBEE00
REX_EXTERN(__imp__sub_82D38950); // SetPerspectiveProjectionFov(projection, fov_y, aspect, n, f)

namespace
{
  namespace engine = wet::engine;
  namespace display_aspect = rex::ui::display_aspect;

  constexpr double kConsoleAspect = 16.0 / 9.0;
  // Screen cameras have the screen's shape (16:9 or a letterboxed cutscene's); lights, shadows and
  // cube maps pass 1.0, the cutscene animation's film gate 1.5.
  constexpr double kScreenShape = 1.7;

  // Set at swaps; read by the cameras (game thread) and the draws (render thread).
  std::atomic<double> projection_scale{1.0}, frame_aspect{kConsoleAspect};
  std::atomic<float> hud_scale{1.0f};
  std::atomic<bool> narrowed{false};
  uint32_t applied_generation = 0;           // BeforeSwap only
  display_aspect::Ratio applied_ratio{1, 1}; // BeforeSwap only; 1:1 before the first

  std::mutex mutex;
  std::unordered_set<uint32_t> scaleform_shaders;
  // Texture fetch constants: 32 of 6 dwords, register 0x4800.
  constexpr uint32_t kFetchConstants = 1152;
  // A frame is 3D when something in it writes depth (Z enable + Z write in RB_DEPTHCONTROL).
  bool depth_this_frame = false, depth_last_frame = true;

  // The size SetViewport clips the viewport to: the bound surfaces, or the tiling size.
  bool TargetSize(const uint8_t *base, const uint8_t *d, uint32_t &width, uint32_t &height)
  {
    const uint32_t color = engine::Be32(d + engine::kColorSurface);
    const uint32_t surface = color ? color : engine::Be32(d + engine::kDepthSurface);
    if (!surface)
      return false;
    const uint8_t flags = d[engine::kTilingFlags];
    bool tiled = flags & 0x10;
    if (!tiled && (flags & 0x20))
    {
      // The tiling surfaces are the bound ones: 12736..12752 against 12448..12464.
      tiled = true;
      for (uint32_t i = 0; i < 5 && tiled; ++i)
      {
        const uint32_t bound = engine::Be32(d + engine::kColorSurface + i * 4);
        tiled = !bound || engine::Be32(d + 12736 + i * 4) == bound;
      }
    }
    if (tiled)
    {
      width = engine::Be32(d + engine::kTiledSize);
      height = engine::Be32(d + engine::kTiledSize + 4);
    }
    else
    {
      const uint32_t size = engine::Be32(base + surface + 36);
      width = (size >> 18 & 0x3FFF) + 1;
      height = (size >> 3 & 0x7FFF) + 1;
    }
    return width && height;
  }

  // A 16:9 or wider target large enough to be the screen.
  bool ScreenTarget(const uint8_t *base, const uint8_t *d, uint32_t &width, uint32_t &height)
  {
    return TargetSize(base, d, width, height) && width >= 640 &&
           uint64_t(width) * 9 >= uint64_t(height) * 16;
  }

  // Fetch constant 0's size when it is a 2D texture.
  bool Texture2D(const uint8_t *d, uint32_t &width, uint32_t &height)
  {
    const uint8_t *fetch = d + kFetchConstants;
    if ((engine::Be32(fetch) & 3) != 2 || (engine::Be32(fetch + 20) >> 9 & 3) != 1)
      return false;
    const uint32_t size = engine::Be32(fetch + 8);
    width = (size & 0x1FFF) + 1;
    height = (size >> 13 & 0x1FFF) + 1;
    return true;
  }

  // The texture is a picture of the whole screen: as large as the target, or 16:9 and at least
  // 320 wide.
  bool ScreenArt(const uint8_t *base, const uint8_t *d)
  {
    uint32_t width = 0, height = 0, texture_width = 0, texture_height = 0;
    if (!Texture2D(d, texture_width, texture_height) || !TargetSize(base, d, width, height))
      return false;
    if (uint64_t(texture_width) * 10 >= uint64_t(width) * 9 &&
        uint64_t(texture_height) * 10 >= uint64_t(height) * 9)
      return true;
    const double shape = double(texture_width) / texture_height;
    return texture_width >= 320 && std::abs(shape / kConsoleAspect - 1.0) <= 0.03;
  }

  // A draw's extent in clip space.
  struct Box
  {
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    bool valid = false;
  };

  // HUD positions are float2 (bitmaps) or short2 (shapes) at the vertex's start, placed by
  // x = dot(pos, c0), y = dot(pos, c1). Positions taken as they are (shaders without a matrix)
  // stay within a few units, or a shape's own coordinates would pass for a full-screen layer.
  constexpr uint32_t kMaxVertices = 32768;
  constexpr float kCoverEdge = 0.95f, kMaxPlaced = 64.0f, kMaxRaw = 3.0f;

  bool Covers(const Box &box, float limit = kMaxPlaced)
  {
    return box.valid && box.x0 <= -kCoverEdge && box.x1 >= kCoverEdge && box.y0 <= -kCoverEdge &&
           box.y1 >= kCoverEdge && box.x0 >= -limit && box.x1 <= limit && box.y0 >= -limit &&
           box.y1 <= limit;
  }

  // The extent of the first format that covers the screen, or else the placed extent of the
  // first that reads as finite.
  Box Extent(const uint8_t *base, const uint8_t *d, const wet::aspect::Vertices &v)
  {
    Box found;
    if (!v.data || !v.count || v.count > kMaxVertices || v.stride < 4 || v.stride > 64 ||
        uint64_t(v.data) + uint64_t(v.first + v.count) * v.stride > 0x100000000ull)
      return found;
    float c[8];
    for (int i = 0; i < 8; ++i)
      c[i] = engine::BeFloat(d + engine::kConstantBegin + i * 4);
    for (int format = 0; format < 2; ++format)
    {
      const bool floats = format == 0;
      if (floats && v.stride < 8)
        continue;
      Box placed{1e30f, -1e30f, 1e30f, -1e30f, true}, raw = placed;
      bool finite = true;
      for (uint32_t i = v.first; i < v.first + v.count && finite; ++i)
      {
        const uint8_t *p = base + v.data + i * v.stride;
        float x, y;
        if (floats)
        {
          x = engine::BeFloat(p);
          y = engine::BeFloat(p + 4);
        }
        else
        {
          x = float(int16_t(p[0] << 8 | p[1]));
          y = float(int16_t(p[2] << 8 | p[3]));
        }
        const float px = x * c[0] + y * c[1] + c[3], py = x * c[4] + y * c[5] + c[7];
        finite = std::isfinite(x) && std::isfinite(y) && std::isfinite(px) && std::isfinite(py);
        for (auto [box, bx, by] : {std::tuple{&placed, px, py}, std::tuple{&raw, x, y}})
        {
          box->x0 = std::min(box->x0, bx);
          box->x1 = std::max(box->x1, bx);
          box->y0 = std::min(box->y0, by);
          box->y1 = std::max(box->y1, by);
        }
      }
      if (!finite)
        continue;
      if (Covers(placed))
        return placed;
      if (Covers(raw, kMaxRaw))
        return raw;
      if (!found.valid)
        found = placed;
    }
    return found;
  }

  // The HUD's vignette is four corner pieces of one picture, each its own draw. A corner piece
  // touches a side edge and the top or bottom edge without crossing the centre line; it is a
  // full-screen layer when pictures of its size sit in corners on both sides (this frame or the
  // last). A screen picture split into tiles has one tile of each size.
  enum : uint8_t
  {
    kLeftCorner = 1,
    kRightCorner = 2,
  };
  std::unordered_map<uint32_t, uint8_t> corner_sides, corner_sides_last; // Under `mutex`.

  uint8_t CornerSide(const Box &box)
  {
    if (!box.valid || box.x0 < -kMaxPlaced || box.x1 > kMaxPlaced || box.y0 < -kMaxPlaced ||
        box.y1 > kMaxPlaced || !(box.y0 <= -kCoverEdge || box.y1 >= kCoverEdge) ||
        box.y1 <= -kCoverEdge || box.y0 >= kCoverEdge)
      return 0;
    if (box.x0 <= -kCoverEdge && box.x1 > -kCoverEdge && box.x1 <= 0.0f)
      return kLeftCorner;
    if (box.x1 >= kCoverEdge && box.x0 < kCoverEdge && box.x0 >= 0.0f)
      return kRightCorner;
    return 0;
  }

  // Call with `mutex` held.
  bool CornerLayer(const uint8_t *d, const Box &box)
  {
    const uint8_t side = CornerSide(box);
    if (!side)
      return false;
    uint32_t width = 0, height = 0;
    Texture2D(d, width, height);
    const uint32_t key = width << 16 | height;
    uint8_t &sides = corner_sides[key];
    sides |= side;
    const auto last = corner_sides_last.find(key);
    return (sides | (last != corner_sides_last.end() ? last->second : 0)) ==
           (kLeftCorner | kRightCorner);
  }

  // PA_CL_VPORT_XSCALE / XOFFSET as SetViewport computes them from the stored viewport,
  // narrowed to the centred 16:9 part when `narrow`. Call with `mutex` held.
  void WriteViewport(uint8_t *base, uint32_t device, bool narrow)
  {
    uint8_t *d = base + device;
    const float k = hud_scale.load(std::memory_order_relaxed);
    const float x = engine::BeFloat(d + engine::kViewport);
    const float half = engine::BeFloat(d + engine::kViewport + 8) * 0.5f;
    float scale = half, offset = half + x;
    uint32_t width = 0, height = 0;
    narrow = narrow && k != 1.0f && ScreenTarget(base, d, width, height);
    if (narrow)
    {
      const float center = float(width) * 0.5f;
      scale = half * k;
      offset = center + (offset - center) * k;
    }
    narrowed.store(narrow, std::memory_order_relaxed);
    const uint32_t scale_bits = std::bit_cast<uint32_t>(scale);
    const uint32_t offset_bits = std::bit_cast<uint32_t>(offset);
    if (engine::Be32(d + engine::kViewportXScale) == scale_bits &&
        engine::Be32(d + engine::kViewportXOffset) == offset_bits)
      return;
    engine::PutBe32(d + engine::kViewportXScale, scale_bits);
    engine::PutBe32(d + engine::kViewportXOffset, offset_bits);
    engine::PutBe32(d + engine::kDirtyLow, engine::Be32(d + engine::kDirtyLow) | engine::kViewportDirty);
  }

  void Apply(const display_aspect::Request &request)
  {
    const auto ratio = request.ratio.valid()
                           ? display_aspect::Clamp(request.ratio, {16, 9}, {32, 9})
                           : display_aspect::Ratio{};
    const bool wide = ratio.valid() && ratio.value() > kConsoleAspect * 1.001;
    const double aspect = wide ? ratio.value() : kConsoleAspect;
    projection_scale.store(aspect / kConsoleAspect, std::memory_order_relaxed);
    frame_aspect.store(aspect, std::memory_order_relaxed);
    hud_scale.store(float(kConsoleAspect / aspect), std::memory_order_relaxed);
    const auto frame = wide ? ratio : display_aspect::Ratio{};
    display_aspect::SetTitleFrameAspect(frame);
    if (frame == applied_ratio)
      return;
    applied_ratio = frame;
    if (wide)
      REXLOG_INFO("WET aspect: 3D drawn for {}:{} ({:.4f}), HUD and menus in the centred 16:9",
                  ratio.x, ratio.y, aspect);
    else
      REXLOG_INFO("WET aspect: original 16:9");
  }

  // An off-centre frustum's left and right planes (f1, f2) widened around its centre.
  void WidenOffCenter(PPCContext &ctx)
  {
    const double scale = projection_scale.load(std::memory_order_relaxed);
    if (scale == 1.0)
      return;
    const double l = ctx.f1.f64, r = ctx.f2.f64, b = ctx.f3.f64, t = ctx.f4.f64;
    const double shape = std::abs(t - b) > 0.0 ? std::abs(r - l) / std::abs(t - b) : 0.0;
    if (!std::isfinite(l) || !std::isfinite(r) || !std::isfinite(shape) || shape <= kScreenShape)
      return;
    const double center = (l + r) * 0.5;
    // The guest passes floats: round like lfs would.
    ctx.f1.f64 = double(float(center + (l - center) * scale));
    ctx.f2.f64 = double(float(center + (r - center) * scale));
  }
} // namespace

namespace wet::aspect
{
  double WidenAspect(double aspect)
  {
    const double scale = projection_scale.load(std::memory_order_relaxed);
    if (scale == 1.0 || !std::isfinite(aspect) || aspect <= kScreenShape)
      return aspect;
    return double(float(aspect * scale));
  }

  double FrameAspect() { return frame_aspect.load(std::memory_order_relaxed); }

  void OnCreateShader(bool pixel, uint32_t object, uint32_t caller)
  {
    if (!object)
      return;
    std::lock_guard lock(mutex);
    // CreateShader calls InitializeShader internally: the outer call comes last.
    if (engine::ScaleformShaderCaller(pixel, caller))
      scaleform_shaders.insert(object);
    else
      scaleform_shaders.erase(object);
  }

  void BeforeDraw(uint8_t *base, uint32_t device, const Vertices &vertices)
  {
    if (hud_scale.load(std::memory_order_relaxed) == 1.0f &&
        !narrowed.load(std::memory_order_relaxed))
      return;
    std::lock_guard lock(mutex);
    const uint8_t *d = base + device;
    if ((engine::Be32(d + engine::kDepthControl) & 6) == 6)
      depth_this_frame = true;
    // Frames without 3D (front end, loading screens) are all 2D; over the 3D, the HUD is narrowed
    // but for its full-screen layers.
    bool narrow = !depth_this_frame && !depth_last_frame;
    if (!narrow && (scaleform_shaders.contains(engine::Be32(d + engine::kVertexShader)) ||
                    scaleform_shaders.contains(engine::Be32(d + engine::kPixelShader))))
    {
      const Box box = Extent(base, d, vertices);
      narrow = !Covers(box) && !CornerLayer(d, box) && !ScreenArt(base, d);
    }
    WriteViewport(base, device, narrow);
  }

  void BeforeSwap()
  {
    {
      std::lock_guard lock(mutex);
      depth_last_frame = depth_this_frame;
      depth_this_frame = false;
      corner_sides_last.swap(corner_sides);
      corner_sides.clear();
    }
    const uint32_t generation = display_aspect::GetGeneration();
    if (generation != applied_generation)
    {
      applied_generation = generation;
      Apply(display_aspect::GetRequest());
    }
  }
} // namespace wet::aspect

// The movie player's frame (sub_82C6E010: device, movie, f1 x, f2 y, f3 x scale, ...) is drawn in
// pixels with the viewport transform off, so its x and x scale are narrowed instead. Movies with
// an alpha plane over the 3D (film burn, glitches) stay as wide as the frame.
REX_HOOK_RAW(sub_82C6E010)
{
  const float k = hud_scale.load(std::memory_order_relaxed);
  if (k != 1.0f)
  {
    const uint32_t movie = ctx.r4.u32;
    // The current frame's planes: Y, Cr, Cb, A at +136.. of its slot.
    const uint32_t slot = movie ? movie + (engine::Be32(base + movie + 20) << 5) : 0;
    const bool alpha = slot && engine::Be32(base + slot + 148) != 0;
    bool over_3d;
    {
      std::lock_guard lock(mutex);
      over_3d = depth_this_frame || depth_last_frame;
    }
    uint32_t width = 0, height = 0;
    if (!(alpha && over_3d) && ScreenTarget(base, base + ctx.r3.u32, width, height))
    {
      const double center = double(width) * 0.5;
      ctx.f1.f64 = double(float(center + (ctx.f1.f64 - center) * k));
      ctx.f3.f64 = double(float(ctx.f3.f64 * k));
    }
  }
  __imp__sub_82C6E010(ctx, base);
}

// SetViewport writes the unnarrowed registers: narrow them again while 2D is drawn.
REX_HOOK_RAW(sub_83062D50)
{
  const uint32_t device = ctx.r3.u32;
  __imp__sub_83062D50(ctx, base);
  if (narrowed.load(std::memory_order_relaxed))
  {
    std::lock_guard lock(mutex);
    WriteViewport(base, device, narrowed.load(std::memory_order_relaxed));
  }
}

REX_HOOK_RAW(sub_82D38890)
{
  WidenOffCenter(ctx);
  __imp__sub_82D38890(ctx, base);
}

REX_HOOK_RAW(sub_82D388F0)
{
  WidenOffCenter(ctx);
  __imp__sub_82D388F0(ctx, base);
}

REX_HOOK_RAW(sub_82D38950)
{
  ctx.f2.f64 = wet::aspect::WidenAspect(ctx.f2.f64);
  __imp__sub_82D38950(ctx, base);
}
