#include "settle_timer.h"

#include <chrono>
#include <utility>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/ui/shader_compile_activity.h>

namespace wet::settings::comparison
{
  namespace
  {
    // The longest jitter sequence of FSR, XeSS and DLSS (72 phases at 3x):
    // after it, no history from the previous setting is left.
    constexpr uint64_t kHistoryFrames = 72, kFrames = 8;
    constexpr double kStartLimit = 60, kFrameLimit = 10, kStatusInterval = 0.1;
    // The indicator reports shaders only once making them has taken this long.
    constexpr double kShadersKnown =
        std::chrono::duration<double>(rex::ui::ShaderCompileFilter::kShowAfter).count() + 0.25;
  }

  void SettleTimer::Start(Picture picture, uint64_t frame, double now)
  {
    picture_ = picture;
    start_frame_ = last_frame_ = frame;
    start_time_ = last_progress_ = now;
    next_status_ = 0;
    upscaler_ = {};
    message_.clear();
  }

  SettleTimer::State SettleTimer::Fail(std::string reason)
  {
    message_ = std::move(reason);
    return State::kFailed;
  }

  SettleTimer::State SettleTimer::Update(uint64_t frame, double now)
  {
    const auto provider = rex::cvar::GetFlagByName("native_temporal_upscaler");
    const bool history = UpscalerOn(provider);
    if (history && now >= next_status_)
    {
      next_status_ = now + kStatusInterval;
      upscaler_ = ReadUpscalerStatus(provider);
    }
    const bool starting = history && upscaler_.state == UpscalerStatus::State::kStarting;
    if (starting || rex::ui::IsShaderCompileIndicatorShown())
    {
      if (now - start_time_ > kStartLimit)
        return Fail(starting ? "The upscaler didn't start" : "Shaders are still compiling. Try again later.");
      message_ = fmt::format("{}... {} s", starting ? "Starting the upscaler" : "Compiling shaders",
                             int(now - start_time_));
      // These frames may still show the plain or the previous picture.
      start_frame_ = last_frame_ = frame;
      last_progress_ = now;
      return State::kWaiting;
    }
    if (history && picture_ == Picture::kAfterUpscaler && upscaler_.state == UpscalerStatus::State::kFailed)
      return Fail(upscaler_.text);

    message_ = picture_ == Picture::kBefore ? "Rendering before..." : "Rendering after...";
    if (frame != last_frame_)
    {
      last_frame_ = frame;
      last_progress_ = now;
    }
    if (frame - start_frame_ >= (history ? kHistoryFrames : kFrames) &&
        (picture_ == Picture::kBefore || now - start_time_ >= kShadersKnown))
      return State::kSettled;
    return now - last_progress_ > kFrameLimit ? Fail("No new game frames") : State::kWaiting;
  }
}
