#include "session.h"
#include "availability.h"
#include "launcher/launcher_bindings.h"
#include "utils.h"

#include <algorithm>
#include <fmt/format.h>
#include <rex/cvar.h>

namespace wet::settings
{
  bool Entry::Restart() const
  {
    const auto *flag = rex::cvar::GetFlagInfo(row.key);
    // Applied while the game runs: render/aspect_ratio.cpp follows display_aspect at the next frame.
    constexpr std::string_view live_keys[] = {"fullscreen", "present_letterbox", "display_aspect",
        "anisotropic_override", "native_temporal_upscaler", "native_scene_upscale", "wet_disable_depth_of_field"};
    const bool live = row.kind == rex::launcher::RowKind::kKeybind ||
                      std::ranges::find(live_keys, row.key) != std::end(live_keys);
    return !live || row.restart || (flag && flag->lifecycle != rex::cvar::Lifecycle::kHotReload);
  }

  bool Entry::Changed() const { return !rex::launcher::SameValue(saved, selected); }

  size_t Entry::ChoiceIndex() const
  {
    const auto found = std::ranges::find_if(row.choices, [&](const auto &choice) {
      return rex::launcher::SameValue(choice.value, selected);
    });
    return size_t(found - row.choices.begin());
  }

  bool Session::Open()
  {
    entries_.clear();
    status_.clear();
    if (!IsNativeRenderer()) return false;
    rex::launcher::Settings files;
    files.Load(utils::SettingsDir(), {"hardware", "mapping"}, true);
    if (!files.Validate({"hardware", "mapping"}, status_)) return false;
    for (auto &row : LoadCatalog(status_))
    {
      const auto *flag = rex::cvar::GetFlagInfo(row.key);
      if (!flag) continue;
      const auto raw = rex::cvar::GetFlagByName(row.key);
      auto running = flag->type == rex::cvar::FlagType::String ? rex::launcher::QuoteString(raw) : raw;
      auto stored = files.Get(row.file, row.key).value_or(running);
      Entry entry{std::move(row), running, stored, stored};
      if (!entry.Restart()) entry.saved = entry.selected = std::move(running);
      if (entry.row.kind != rex::launcher::RowKind::kKeybind && entry.ChoiceIndex() == entry.row.choices.size())
        entry.row.choices.push_back({entry.selected, CvarValue(entry.selected), ""});
      entries_.push_back(std::move(entry));
    }
    return !entries_.empty();
  }

  bool Session::Dirty() const { return std::ranges::any_of(entries_, &Entry::Changed); }

  void Session::Discard()
  {
    for (auto &entry : entries_) entry.selected = entry.saved;
    status_ = "DISCARDED";
  }

  bool Session::Matches(const rex::launcher::Condition &condition) const
  {
    if (!condition.any.empty())
      return std::ranges::any_of(condition.any, [&](const auto &item) { return Matches(item); });
    if (condition.key.empty()) return true;
    if (condition.key == "gpu_plugin") return CvarValue(condition.value) == "native";
    const auto entry = std::ranges::find_if(entries_, [&](const auto &item) { return item.row.key == condition.key; });
    const auto current = entry == entries_.end() ? rex::cvar::GetFlagByName(condition.key) : CvarValue(entry->selected);
    return current == CvarValue(condition.value);
  }

  bool Session::Enabled(const Entry &entry) const
  {
    return UnavailableReason(entry).empty();
  }

  std::string_view Session::UnavailableReason(const Entry &entry) const
  {
    if (entry.row.disabled) return "UNAVAILABLE IN THIS BUILD";
    if (entry.row.kind == rex::launcher::RowKind::kKeybind) return {};
    if (entry.row.choices.size() < 2) return "NO OTHER SUPPORTED MODE";
    if (!Matches(entry.row.enable_if))
    {
      if (entry.row.key == "native_fsr_sharpness") return "SELECT FSR FIRST";
      if (entry.row.key == "native_scene_upscale") return "SELECT AN UPSCALER FIRST";
      if (entry.row.key == "present_fsr_sharpness_reduction") return "SELECT SIMPLE FSR 1 FIRST";
      if (entry.row.key == "present_cas_additional_sharpness") return "SELECT SIMPLE CAS FIRST";
      if (entry.row.key == "swap_post_effect") return "TEMPORAL UPSCALER HANDLES AA";
      return "LOCKED BY CURRENT SETTINGS";
    }
    if (entry.row.lock_if.set() && Matches(entry.row.lock_if)) return "LOCKED BY CURRENT SETTINGS";
    return {};
  }

  std::vector<size_t> Session::PageEntries(std::string_view page) const
  {
    std::vector<size_t> indices;
    for (size_t index = 0; index < entries_.size(); ++index)
      if (entries_[index].row.page == page && Matches(entries_[index].row.visible_if) &&
          (!entries_[index].row.hide_if.set() || !Matches(entries_[index].row.hide_if)))
        indices.push_back(index);
    return indices;
  }

  std::string Session::Describe(const Entry &entry) const
  {
    const auto index = entry.ChoiceIndex();
    const auto &choices = entry.row.choices;
    auto label = index < choices.size() ? choices[index].label : CvarValue(entry.selected);
    if (const auto times = label.find("\xC3\x97"); times != std::string::npos)
      label.replace(times, 2, "X");
    const auto kind = entry.row.kind;
    if (kind == rex::launcher::RowKind::kKeybind && label.empty()) label = "UNBOUND";
    const auto control = kind == rex::launcher::RowKind::kToggle ? 't' :
                         kind == rex::launcher::RowKind::kSlider ? 's' :
                         kind == rex::launcher::RowKind::kKeybind ? 'b' : 'c';
    const auto level = control == 's' ? std::min<size_t>(10, (index * 10 + choices.size() / 2) / std::max<size_t>(1, choices.size() - 1)) : index;
    const bool pending = entry.Restart() && !rex::launcher::SameValue(entry.selected, entry.running);
    const auto restart = entry.Restart() ? (pending ? "**" : "*") : "";
    const auto unavailable = UnavailableReason(entry);
    const auto status = !unavailable.empty() ? unavailable : pending ?
      (entry.Changed() ? "APPLY THEN RESTART" : "RESTART GAME TO APPLY") :
      entry.Restart() ? "TAKES EFFECT ON RESTART" :
      kind == rex::launcher::RowKind::kKeybind && entry.Changed() ? "TAKES EFFECT ON APPLY" : "";
    return fmt::format("{}\t{}\t{}\t{}\t{}{}\t{}", entry.row.label, control, label, level,
               unavailable.empty() ? 1 : 0, restart, status);
  }

  std::string Session::Page(std::string_view page) const
  {
    std::string result;
    for (const auto index : PageEntries(page))
    {
      if (!result.empty()) result += '\n';
      result += Describe(entries_[index]);
    }
    return result;
  }

  void Session::Move(std::string_view page, size_t index, int direction)
  {
    const auto entries = PageEntries(page);
    if (index >= entries.size()) return;
    auto &entry = entries_[entries[index]];
    if (entry.row.kind != rex::launcher::RowKind::kKeybind && Enabled(entry))
    {
      const auto count = entry.row.choices.size();
      const auto current = entry.ChoiceIndex();
      const auto next = entry.row.kind == rex::launcher::RowKind::kSlider
                ? (direction < 0 ? (current == 0 ? 0 : current - 1) : std::min(current + 1, count - 1))
                : (current + (direction < 0 ? count - 1 : 1)) % count;
      entry.selected = entry.row.choices[next].value;
    }
  }

  void Session::Select(std::string_view key, std::string_view value)
  {
    const auto entry = std::ranges::find_if(entries_, [&](const auto &item) { return item.row.key == key; });
    if (entry == entries_.end()) return;
    for (const auto &choice : entry->row.choices)
      if (CvarValue(choice.value) == value) entry->selected = choice.value;
  }

  bool Session::CanEditBinding(size_t index) const
  {
    const auto rows = PageEntries("Bindings");
    return index < rows.size() && entries_[rows[index]].row.key.starts_with("keybind_");
  }

  bool Session::SetBinding(size_t index, std::string_view key, bool append)
  {
    const auto rows = PageEntries("Bindings");
    if (index >= rows.size()) return false;
    auto &entry = entries_[rows[index]];
    if (!entry.row.key.starts_with("keybind_")) return false;
    auto keys = append ? rex::launcher::bindings::KeyList(entry.selected) : std::vector<std::string>{};
    if (!key.empty() && std::ranges::find(keys, key) == keys.end())
    {
      if (keys.size() >= 8)
      {
        status_ = "BINDING LIST FULL";
        return false;
      }
      keys.emplace_back(key);
    }
    entry.selected = rex::launcher::bindings::KeyListValue(keys);
    status_.clear();
    return true;
  }
}