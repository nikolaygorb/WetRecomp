#include "comparison.h"
#include "text.h"
#include "viewer.h"
#include "settings/session.h"

#include <mutex>
#include <utility>

namespace wet::settings::comparison
{
  namespace
  {
    // Outlives the viewer: the render thread asks about it on every frame.
    SharedState shared;
    std::mutex viewer_mutex;
    std::unique_ptr<Viewer> viewer;
  }

  void AddFonts(ImFontAtlas *atlas) { LoadFonts(atlas); }

  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate,
            std::function<bool()> other_overlay)
  {
    if (!drawer || !immediate) return;
    std::lock_guard lock(viewer_mutex);
    viewer = std::make_unique<Viewer>(drawer, *immediate, shared, std::move(other_overlay));
  }

  void Shutdown()
  {
    std::lock_guard lock(viewer_mutex);
    viewer.reset();
  }

  bool Active() { return shared.active.load(); }

  void OnSwap()
  {
    if (Active()) shared.swaps.fetch_add(1, std::memory_order_relaxed);
  }

  bool Open(const Session &session)
  {
    std::lock_guard lock(viewer_mutex);
    if (!viewer || Active()) return false;
    auto options = CollectOptions(session);
    if (options.empty()) return false;
    viewer->Begin(std::move(options));
    return true;
  }

  bool Finish(Session &session)
  {
    std::lock_guard lock(viewer_mutex);
    if (Active()) return false;
    if (const auto choice = viewer ? viewer->TakeChoice() : std::nullopt)
      session.Select(choice->key, choice->value);
    return true;
  }
}
