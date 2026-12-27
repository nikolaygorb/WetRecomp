#pragma once

#include <string_view>

#include "launcher/launcher_settings.h"

namespace wet::settings
{
  using rex::launcher::Row;
  using rex::launcher::ValueText;

  std::vector<Row> LoadCatalog(std::string &error);
  std::string CvarValue(std::string_view value);

  struct Entry
  {
    Row row;
    ValueText running, saved, selected;
    bool Restart() const;
    bool Changed() const;
    size_t ChoiceIndex() const;
  };

  class Session
  {
  public:
    bool Open();
    bool Dirty() const;
    bool Apply();
    void Discard();
    std::string Page(std::string_view page) const;
    void Move(std::string_view page, size_t index, int direction);
    const std::vector<Entry> &Entries() const { return entries_; }
    bool Enabled(const Entry &entry) const;
    void Select(std::string_view key, std::string_view value);
    bool CanEditBinding(size_t index) const;
    bool SetBinding(size_t index, std::string_view key, bool append);
    const std::string &Status() const { return status_; }

  private:
    std::string_view UnavailableReason(const Entry &entry) const;
    bool Matches(const rex::launcher::Condition &condition) const;
    std::string Describe(const Entry &entry) const;
    std::vector<size_t> PageEntries(std::string_view page) const;
    std::vector<Entry> entries_;
    std::string status_;
  };
}