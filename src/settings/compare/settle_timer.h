#pragma once

#include <cstdint>
#include <string>

#include "upscaler_status.h"

namespace wet::settings::comparison
{
  // Decides when the frames on screen are drawn with the changed setting alone.
  class SettleTimer
  {
  public:
    enum class State { kWaiting, kSettled, kFailed };
    enum class Picture { kBefore, kAfter, kAfterUpscaler };

    void Start(Picture picture, uint64_t frame, double now);
    State Update(uint64_t frame, double now);
    // What it waits for, or why it failed.
    const std::string &Message() const { return message_; }
    const std::string &UpscalerText() const { return upscaler_.text; }

  private:
    State Fail(std::string reason);

    Picture picture_ = Picture::kBefore;
    uint64_t start_frame_ = 0, last_frame_ = 0;
    double start_time_ = 0, last_progress_ = 0, next_status_ = 0;
    UpscalerStatus upscaler_;
    std::string message_;
  };
}
