#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wet::menu
{
  inline constexpr std::size_t kMaxMovieSize = 1024 * 1024;
  std::vector<uint8_t> PatchOptionsMovie(std::span<const uint8_t> compressed);
  void ClearMovieOverrides();
}
