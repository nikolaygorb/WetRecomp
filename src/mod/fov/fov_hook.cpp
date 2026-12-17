#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include "fov.h"
#include "render/aspect_ratio.h"

REXCVAR_DEFINE_DOUBLE(wet_fov_scale, 1.0, "Gameplay",
                      "Field of view: the gameplay camera's view width and height times this "
                      "(1 = original). Zoom keeps its ratio.")
    .range(wet::fov::kScaleMin, wet::fov::kScaleMax)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82D36550);

namespace
{
  constexpr double kDegrees = 3.14159265358979323846 / 180.0;
  // Return address of the gameplay camera's SetPerspectiveProjectionFilm call in sub_82AEE8C8.
  constexpr uint32_t kGameplayCameraReturn = 0x82AEEA80;

  std::atomic<float> g_game_fov{0.f};
  std::atomic<float> g_applied_fov{0.f};

  double HorizontalFov(double focal, double film, double aspect)
  {
    return 2.0 * std::atan(film * aspect / (2.0 * focal));
  }
} // namespace

namespace wet::fov
{
  float LastGameFov() { return g_game_fov.load(std::memory_order_relaxed); }
  float LastAppliedFov() { return g_applied_fov.load(std::memory_order_relaxed); }
} // namespace wet::fov

REX_HOOK_RAW(sub_82D36550)
{
  ctx.f3.f64 = wet::aspect::WidenAspect(ctx.f3.f64);

  if (uint32_t(ctx.lr) == kGameplayCameraReturn)
  {
    const double focal = ctx.f1.f64, film = ctx.f2.f64, aspect = ctx.f3.f64;
    if (std::isfinite(focal) && std::isfinite(film) && std::isfinite(aspect) && focal > 0.0 &&
        film > 0.0 && aspect > 0.0)
    {
      const double scale =
          std::clamp(REXCVAR_GET(wet_fov_scale), wet::fov::kScaleMin, wet::fov::kScaleMax);
      // The guest passes floats: round like lfs would so the matrix matches the shown value.
      const double applied = scale == 1.0 ? focal : double(float(focal / scale));
      g_game_fov.store(float(HorizontalFov(focal, film, aspect) / kDegrees),
                       std::memory_order_relaxed);
      g_applied_fov.store(float(HorizontalFov(applied, film, aspect) / kDegrees),
                          std::memory_order_relaxed);
      ctx.f1.f64 = applied;
    }
  }
  __imp__sub_82D36550(ctx, base);
}
