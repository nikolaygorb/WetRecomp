#include "config_transaction.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>

namespace wet::settings
{
  namespace
  {
    constexpr int kWriteAttempts = 3;
    enum class Commit { kWritten, kChanged, kFailed };

    Commit WriteSnapshot(const rex::launcher::SettingsFile &snapshot,
                         const std::string &name,
                         const std::vector<rex::cvar::ConfigEdit> &edits,
                         const std::vector<std::string> &removals,
                         std::string &error)
    {
      namespace fs = std::filesystem;
      static std::atomic<uint64_t> serial{0};
      const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
      const auto directory = snapshot.path.parent_path() /
          (".wet-settings-" + std::to_string(now) + "-" +
           std::to_string(serial.fetch_add(1, std::memory_order_relaxed)));
      const auto staged = directory / snapshot.path.filename();
      std::error_code ec;
      if (!fs::create_directory(directory, ec))
      {
        error = "COULD NOT STAGE " + name;
        return Commit::kFailed;
      }
      struct Cleanup
      {
        const fs::path &directory;
        const fs::path &staged;
        ~Cleanup()
        {
          std::error_code ec;
          auto temporary = staged;
          temporary += ".tmp";
          fs::remove(temporary, ec);
          fs::remove(staged, ec);
          fs::remove(directory, ec);
        }
      } cleanup{directory, staged};

      // Edit the exact snapshot whose values we compared. Stage the completed file
      // before rechecking the live file, then replace it with a single rename.
      rex::launcher::Settings staging;
      staging.Load(directory, {name});
      if (!staging.Write(name, edits, error, removals, &snapshot.text))
        return Commit::kFailed;

      {
        std::ifstream file(snapshot.path, std::ios::binary);
        if (!file)
          return Commit::kChanged;
        const std::string current{std::istreambuf_iterator<char>(file), {}};
        if (file.bad() || current != snapshot.text)
          return Commit::kChanged;
      }
      fs::rename(staged, snapshot.path, ec);
      if (ec)
      {
        error = "COULD NOT REPLACE " + name + " (" + ec.message() + ")";
        return Commit::kFailed;
      }
      return Commit::kWritten;
    }
  }

  bool ConfigTransaction::Write(const std::string &file, const std::vector<rex::cvar::ConfigEdit> &changes,
                                std::string &error)
  {
    for (int attempt = 0; attempt < kWriteAttempts; ++attempt)
    {
      rex::launcher::Settings latest;
      latest.Load(directory_, {file}, true);
      if (!latest.Validate({file}, error)) return false;
      std::vector<KeyChange> keys;
      for (const auto &change : changes)
        keys.push_back({change, latest.Get(file, change.name)});
      const auto commit = WriteSnapshot(*latest.File(file), file, changes, {}, error);
      if (commit == Commit::kChanged) continue;
      if (commit == Commit::kFailed) return false;
      written_.emplace_back(file, std::move(keys));
      return true;
    }
    error = "SETTINGS CHANGED WHILE SAVING";
    return false;
  }

  void ConfigTransaction::Rollback(std::string &status)
  {
    for (auto file = written_.rbegin(); file != written_.rend(); ++file)
    {
      const auto &[name, keys] = *file;
      auto commit = Commit::kChanged;
      for (int attempt = 0; attempt < kWriteAttempts && commit == Commit::kChanged; ++attempt)
      {
        rex::launcher::Settings latest;
        latest.Load(directory_, {name}, true);
        std::string error;
        if (!latest.Validate({name}, error))
        {
          commit = Commit::kFailed;
          break;
        }

        std::vector<rex::cvar::ConfigEdit> restores;
        std::vector<std::string> removals;
        bool conflict = false;
        for (const auto &key : keys)
        {
          const auto current = latest.Get(name, key.written.name);
          if (!current || !rex::launcher::SameValue(*current, key.written.value))
          {
            conflict = true;
            continue;
          }
          if (key.before) restores.push_back({key.written.name, *key.before});
          else removals.push_back(key.written.name);
        }
        commit = restores.empty() && removals.empty() ? Commit::kWritten :
            WriteSnapshot(*latest.File(name), name, restores, removals, error);
        if (conflict && commit != Commit::kChanged) status += " EXTERNAL EDIT KEPT";
      }
      if (commit != Commit::kWritten) status += " RESTORE FAILED";
    }
    written_.clear();
  }
}
