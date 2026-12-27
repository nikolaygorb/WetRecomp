#pragma once

#include <optional>
#include <string>

namespace wet::settings::comparison
{
  // One live setting changed for the length of a capture.
  class LivePreview
  {
  public:
    LivePreview() = default;
    LivePreview(const LivePreview &) = delete;
    LivePreview &operator=(const LivePreview &) = delete;
    ~LivePreview() { Restore(); }

    bool Set(const std::string &key, const std::string &value);
    void Restore();

  private:
    struct Change
    {
      std::string key, original, applied;
    };
    std::optional<Change> change_;
  };
}
