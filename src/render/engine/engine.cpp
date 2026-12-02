#include "engine.h"
#include "scene_probe.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

namespace wet::engine
{
  void ConfigureRenderer()
  {
    // Preserve an explicit user choice. Other shader layouts use SDK fallback.
    constexpr const char *identity = "native_scene_object_motion_identity";
    if (rex::cvar::GetFlagByName(identity).empty() && rex::cvar::SetFlagByName(identity, "4-7"))
      REXLOG_INFO("WET engine: {} = 4-7 (default object transform path)", identity);
    // The verified WET scene needs 3.83M capture entries. The SDK's 2M
    // default drops later geometry, including the animated heroine.
    constexpr const char *vertices = "native_scene_object_motion_vertices";
    if (rex::cvar::GetFlagSource(vertices) == rex::cvar::Source::kDefault &&
        rex::cvar::SetFlagByName(vertices, "8388608"))
      REXLOG_INFO("WET engine: {} = 8388608 (default capture budget)", vertices);
  }

  void Initialize()
  {
    auto *runtime = rex::Runtime::instance();
    if (!runtime || !runtime->memory())
      return;
    // The SDK checks the generated XEX identity before OnPostSetup. Check the
    // hook prologues too, before using any title/device offsets.
    if (HookProloguesMatch(*runtime->memory()))
      scene::Initialize(*runtime);
  }
  void Shutdown()
  {
    scene::Shutdown();
  }
} // namespace wet::engine
