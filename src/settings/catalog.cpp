#include "session.h"
#include "launcher/launcher_bindings.h"

#include <algorithm>
#include <cmath>
#include <set>

#include <fmt/format.h>
#include <rex/filesystem.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/displays.h>
#include <rex/ui/vulkan/fsr_versions.h>
#include <rex/ui/vulkan/provider.h>

namespace wet::settings
{
  namespace
  {
    using rex::launcher::RowKind;

    bool Include(const Row &row)
    {
      if (row.key == "user_language" || row.page == "Game")
        return true;
      if (row.page == "Display")
        return row.key == "fullscreen" || row.key == "resolution" || row.key == "vsync" ||
               row.key == "display_aspect" || row.key == "present_letterbox";
      if (row.page == "Controls")
        return !row.key.empty() && row.key != "input_backend" && row.action.empty();
      constexpr std::string_view graphics[] = {"native_resolution_scale", "native_temporal_upscaler",
          "native_scene_upscale", "native_fsr_sharpness", "native_frame_generation", "present_effect",
          "present_fsr_sharpness_reduction", "present_cas_additional_sharpness", "swap_post_effect",
          "anisotropic_override"};
      return row.page == "Graphics" && std::ranges::find(graphics, row.key) != std::end(graphics);
    }

    struct Upscalers
    {
      bool fsr3 = false, fsr4 = false, fg3 = false, fg4 = false, xess = false, dlss = false, dlss_fg = false;

      bool Supports(std::string_view name, bool generation) const
      {
        if (name == "fsr3") return generation ? fg3 : fsr3;
        if (name == "fsr4") return generation ? fg4 : fsr4;
        if (name == "xess") return xess;
        if (name == "dlss") return generation ? dlss_fg : dlss;
        return name == "off";
      }
    };

    Upscalers ProbeUpscalers()
    {
      Upscalers result;
      auto *runtime = rex::Runtime::instance();
      auto *graphics = runtime ? runtime->graphics_system() : nullptr;
      auto *provider = graphics ? dynamic_cast<rex::ui::vulkan::VulkanProvider *>(graphics->provider()) : nullptr;
      auto *device = provider ? provider->vulkan_device() : nullptr;
      if (!device)
        return result;
      result.xess = device->xess_ready();
      result.dlss = device->ngx_sr_ready();
      result.dlss_fg = device->ngx_fg_ready();
      rex::ui::vulkan::FsrVersions versions;
      std::string reason;
      if (rex::ui::vulkan::QueryFsrVersions(*device, versions, reason))
      {
        result.fsr3 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 3);
        result.fsr4 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 4);
        result.fg3 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 3);
        result.fg4 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 4);
      }
      return result;
    }

    void FillChoices(Row &row, const Upscalers &upscalers)
    {
      if (row.kind == RowKind::kToggle)
      {
        row.choices = {{row.invert ? "true" : "false", "OFF", ""},
                       {row.invert ? "false" : "true", "ON", ""}};
      }
      else if (row.kind == RowKind::kSlider && row.step > 0)
      {
        const auto count = std::clamp(std::lround((row.max - row.min) / row.step), 0L, 1000L);
        for (long index = 0; index <= count; ++index)
        {
          const double value = row.min + index * row.step;
          row.choices.push_back({row.integer ? fmt::format("{}", std::lround(value)) : fmt::format("{:.6g}", value),
                                 fmt::format("{:.{}f}", value, row.decimals), ""});
        }
      }
      else if (row.source == "display_modes")
      {
        std::set<std::pair<int, int>> sizes;
        for (const auto &display : rex::ui::EnumerateDisplays())
          for (const auto &mode : display.modes)
            sizes.emplace(mode.width, mode.height);
        row.choices = {{"\"\"", "DEFAULT", ""}};
        for (const auto &[width, height] : sizes)
        {
          auto label = fmt::format("{}x{}", width, height);
          row.choices.push_back({rex::launcher::QuoteString(label), std::move(label), ""});
        }
      }
      if (row.key == "native_temporal_upscaler" || row.key == "native_frame_generation")
        std::erase_if(row.choices, [&](const auto &choice) {
          return !upscalers.Supports(CvarValue(choice.value), row.key == "native_frame_generation");
        });
      if (row.key == "user_language")
        std::erase_if(row.choices, [](const auto &choice) {
          return choice.value != "1" && choice.value != "3" && choice.value != "4" &&
                 choice.value != "5" && choice.value != "6";
        });
    }
  }

  std::string CvarValue(std::string_view value)
  {
    if (!value.empty() && value.front() == '"')
    {
      try { return toml::parse("value = " + std::string(value))["value"].value_or(std::string(value)); }
      catch (const toml::parse_error &) {}
    }
    return std::string(value);
  }

  std::vector<Row> LoadCatalog(std::string &error)
  {
    rex::launcher::Manifest manifest;
    if (!rex::launcher::LoadManifest(rex::filesystem::GetExecutableFolder() / "launcher", manifest, error))
      return {};
    const auto upscalers = ProbeUpscalers();
    std::vector<Row> rows;
    for (auto &row : manifest.rows)
    {
      if (!Include(row) || row.key.empty())
        continue;
      if (row.key == "user_language") row.page = "Game";
      if (row.key == "wet_disable_motion_blur" || row.key == "wet_disable_depth_of_field") row.page = "Graphics";
        if (row.key == "wet_disable_motion_blur" || row.key == "wet_disable_depth_of_field" ||
          row.key == "wet_disable_shaky_camera") row.invert = false;
      if (row.key == "resolution") row.restart = true;
      if (row.key == "swap_post_effect") row.enable_if = {"native_temporal_upscaler", "\"off\"", {}};
      FillChoices(row, upscalers);
      if (row.key == "native_resolution_scale") row.choices.insert(row.choices.begin(), {"0", "AUTO", ""});
      if (!row.choices.empty())
        rows.push_back(std::move(row));
    }
    for (const auto &element : rex::launcher::bindings::PadElements())
    {
      for (const auto &key : element.keys)
      {
        Row row;
        row.page = "Bindings";
        row.file = "mapping";
        row.kind = rex::launcher::RowKind::kKeybind;
        row.key = std::string("keybind_") + key.suffix;
        row.label = element.keys.size() > 1 ? fmt::format("{} {}", element.label, key.label) : element.label;
        rows.push_back(std::move(row));
      }
    }
    return rows;
  }
}