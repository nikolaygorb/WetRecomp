#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "launcher/launcher_settings.h"

namespace wet::settings { class Session; }

namespace wet::settings::comparison
{
  struct Option
  {
    std::string key, label;
    std::vector<rex::launcher::Choice> choices;
    size_t before = 0, after = 0;
    bool pending = false;  // after comes from the menu's draft.
    bool temporal = false; // The picture depends on the upscaler running.

    const std::string &Before() const { return choices[before].value; }
    const std::string &After() const { return choices[after].value; }
  };

  std::vector<Option> CollectOptions(const Session &session);
  // The setting just changed in the menu, else texture filtering.
  size_t InitialOption(const std::vector<Option> &options);
}
