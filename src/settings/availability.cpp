#include "availability.h"
#include "launcher/launcher_settings.h"
#include "utils.h"

#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>

namespace wet::settings
{
  bool IsNativeRenderer()
  {
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    return graphics && graphics->GetTitleSceneProtocolVersion() != 0;
  }

  bool Available()
  {
    if (!IsNativeRenderer())
      return false;

    static const std::vector<std::string> files = {"hardware", "mapping"};
    rex::launcher::Settings settings;
    settings.Load(utils::SettingsDir(), files, true);
    std::string error;
    return settings.Validate(files, error);
  }
}