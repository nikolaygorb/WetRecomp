#include "session.h"
#include "availability.h"
#include "config_transaction.h"
#include "utils.h"

#include <map>
#include <mutex>
#include <rex/cvar.h>

namespace wet::settings
{
  bool Session::Apply()
  {
    static std::mutex apply_mutex;
    std::lock_guard lock(apply_mutex);
    if (!IsNativeRenderer())
    {
      status_ = "SETTINGS UNAVAILABLE";
      return false;
    }
    rex::launcher::Settings files;
    files.Load(utils::SettingsDir(), {"hardware", "mapping"}, true);
    if (!files.Validate({"hardware", "mapping"}, status_)) return false;

    std::map<std::string, std::vector<rex::cvar::ConfigEdit>> edits;
    for (const auto &entry : entries_)
    {
      if (!entry.Changed()) continue;
      edits[entry.row.file].push_back({entry.row.key, entry.selected});
    }

    ConfigTransaction transaction(utils::SettingsDir());
    std::vector<std::pair<std::string, std::string>> applied;
    const auto rollback = [&] {
      for (auto it = applied.rbegin(); it != applied.rend(); ++it)
        if (!rex::cvar::SetFlagByName(it->first, it->second)) status_ += " RESTORE FAILED";
      transaction.Rollback(status_);
    };
    for (const auto &[file, edit] : edits)
    {
      if (!transaction.Write(file, edit, status_)) { rollback(); return false; }
    }
    for (const auto &entry : entries_)
    {
      if (!entry.Changed() || entry.Restart()) continue;
      const auto old = rex::cvar::GetFlagByName(entry.row.key);
      if (!rex::cvar::SetFlagByName(entry.row.key, CvarValue(entry.selected)))
      {
        status_ = "COULD NOT APPLY " + entry.row.label;
        rollback();
        return false;
      }
      applied.emplace_back(entry.row.key, old);
    }
    bool restart = false;
    for (auto &entry : entries_)
    {
      if (entry.Changed()) entry.saved = entry.selected;
      if (!entry.Restart()) entry.running = entry.selected;
      if (!rex::launcher::SameValue(entry.running, entry.saved)) restart = true;
    }
    status_ = edits.empty() ? "NO CHANGES" : restart ? "SAVED - RESTART REQUIRED" : "SETTINGS SAVED";
    return true;
  }
}
