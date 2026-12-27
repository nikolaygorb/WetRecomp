#include "live_preview.h"

#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>

namespace wet::settings::comparison
{
  bool LivePreview::Set(const std::string &key, const std::string &value)
  {
    Restore();
    auto original = rex::cvar::GetFlagByName(key);
    if (!rex::cvar::SetFlagByName(key, value)) return false;
    change_ = Change{key, std::move(original), rex::cvar::GetFlagByName(key)};
    if (change_->applied == value) return true;
    Restore();
    return false;
  }

  void LivePreview::Restore()
  {
    if (!change_) return;
    const auto change = *std::exchange(change_, std::nullopt);
    // An edit made elsewhere meanwhile, such as in the F4 overlay, takes precedence.
    if (rex::cvar::GetFlagByName(change.key) == change.applied &&
        !rex::cvar::SetFlagByName(change.key, change.original))
      REXLOG_ERROR("Compare graphics: couldn't restore {}", change.key);
  }
}
