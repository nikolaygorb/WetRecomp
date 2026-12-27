#include "options.h"
#include "upscaler_status.h"
#include "settings/session.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string_view>

#include <rex/cvar.h>

namespace wet::settings::comparison
{
  namespace
  {
    constexpr std::string_view kFiltering = "anisotropic_override";
    constexpr std::string_view kUpscaler = "native_temporal_upscaler";
    constexpr std::string_view kUpscalerMode = "native_scene_upscale";
    constexpr std::array kCompared{kFiltering, kUpscaler, kUpscalerMode,
                                   std::string_view("wet_disable_depth_of_field")};

    double ResolutionScale()
    {
      const auto value = [](const char *key) { return std::strtod(rex::cvar::GetFlagByName(key).c_str(), nullptr); };
      const double native = value("native_resolution_scale");
      return native > 0 ? native : value("resolution_scale");
    }

    size_t Alternative(const Option &option)
    {
      if (option.before != 0) return 0;
      return option.key == kFiltering ? option.choices.size() - 1 : 1;
    }

    std::optional<Option> MakeOption(const Entry &entry)
    {
      const auto &key = entry.row.key;
      Option option{key, entry.row.label, entry.row.choices};
      for (auto &choice : option.choices) choice.value = CvarValue(choice.value);
      const auto live = std::ranges::find(option.choices, rex::cvar::GetFlagByName(key), &rex::launcher::Choice::value);
      if (live == option.choices.end()) return std::nullopt;
      option.before = size_t(live - option.choices.begin());
      option.after = entry.ChoiceIndex();
      option.pending = option.after != option.before;
      if (!option.pending) option.after = Alternative(option);
      option.temporal = key == kUpscaler || key == kUpscalerMode;
      return option;
    }
  }

  std::vector<Option> CollectOptions(const Session &session)
  {
    // Native AA and Upscale draw the same picture without a scale to upscale to.
    const bool modes = UpscalerOn(rex::cvar::GetFlagByName(kUpscaler)) && ResolutionScale() > 1;
    std::vector<Option> options;
    for (const auto &entry : session.Entries())
    {
      const auto &key = entry.row.key;
      if (std::ranges::find(kCompared, key) == kCompared.end() || (key == kUpscalerMode && !modes) ||
          entry.Restart() || !session.Enabled(entry))
        continue;
      if (auto option = MakeOption(entry)) options.push_back(std::move(*option));
    }
    return options;
  }

  size_t InitialOption(const std::vector<Option> &options)
  {
    auto found = std::ranges::find(options, true, &Option::pending);
    if (found == options.end()) found = std::ranges::find(options, kFiltering, &Option::key);
    return found == options.end() ? 0 : size_t(found - options.begin());
  }
}
