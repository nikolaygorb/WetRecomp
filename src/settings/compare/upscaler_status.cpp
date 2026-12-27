#include "upscaler_status.h"

#include <fstream>

#include <rex/filesystem.h>

namespace wet::settings::comparison
{
  namespace
  {
    using State = UpscalerStatus::State;

    std::string_view DisplayName(std::string_view provider)
    {
      if (provider == "xess") return "Intel XeSS";
      if (provider == "dlss") return "NVIDIA DLSS";
      return "AMD FSR";
    }
  }

  bool UpscalerOn(std::string_view provider) { return !provider.empty() && provider != "off"; }

  // The renderer silently keeps the plain picture while a provider starts or when it can't run.
  // Only upscaler.log tells.
  UpscalerStatus ReadUpscalerStatus(std::string_view provider)
  {
    std::ifstream file(rex::filesystem::GetExecutableFolder() / "logs" / "upscaler.log");
    if (!file) return {State::kRunning, {}};
    std::string line;
    // The file is rewritten in place: a line without its end is still being written.
    if (!std::getline(file, line) || file.eof()) return {};
    const auto name = DisplayName(provider);
    if (!line.starts_with(name)) return {};
    const auto state = std::string_view(line).substr(name.size());
    if (state.starts_with(" on, not used")) return {};
    const bool failed = state.starts_with(" unavailable") || state.starts_with(" failed");
    // The GPU's name follows the last comma.
    return {failed ? State::kFailed : State::kRunning, line.substr(0, line.rfind(", "))};
  }
}
