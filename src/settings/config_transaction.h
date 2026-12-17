#pragma once

#include "launcher/launcher_settings.h"

namespace wet::settings
{
  class ConfigTransaction
  {
  public:
    explicit ConfigTransaction(std::filesystem::path directory) : directory_(std::move(directory)) {}
    bool Write(const std::string &file, const std::vector<rex::cvar::ConfigEdit> &changes, std::string &error);
    void Rollback(std::string &status);

  private:
    struct KeyChange
    {
      rex::cvar::ConfigEdit written;
      std::optional<rex::launcher::ValueText> before;
    };
    std::filesystem::path directory_;
    std::vector<std::pair<std::string, std::vector<KeyChange>>> written_;
  };
}