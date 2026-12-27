// wetrecomp - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <cstdlib>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>

#include "debug_tools.h"
#include "game_cvars.h"
#include "game_patches.h"
#include "menu/exit_game.h"
#include "menu/scaleform/movie.h"
#include "menu/scaleform/pointer.h"
#include "settings/compare/comparison.h"
#include "settings/input/capture.h"
#include "mod/fov/fov.h"
#include "mod/mouse_look/mouse_look.h"
#include "render/display_refresh.h"
#include "render/engine/engine.h"
#include "render/graphics_backend.h"
#include "utils.h"

#ifdef REXGLUE_ENABLE_PERF_COUNTERS
#include <rex/perf/counter.h>
#endif

class WetrecompApp : public rex::ReXApp
{
public:
  using rex::ReXApp::ReXApp;

  ~WetrecompApp() override { wet::menu::ClearMovieOverrides(); }

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext &ctx)
  {
    return std::unique_ptr<WetrecompApp>(new WetrecompApp(ctx, "wetrecomp",
                                                          PPCImageConfig));
  }

  void OnPreSetup(rex::RuntimeConfig &config) override
  {
    graphics_backend::LoadGpuPlugin(config);
    utils::LoadSettingsFiles();
    display_refresh::MatchDisplayRefreshRate();
    wet::InitializeFrameRate();
    wet::engine::ConfigureRenderer();
  }

  void OnPostSetup() override
  {
    wet::engine::Initialize();

#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    // SDK exposes the perf_log_csv cvar but never wires it up; do it here so
    // --perf_log_csv=<path> actually produces per-frame CSV output.
    // Use GetFlagByName to avoid needing a cross-DLL declaration of the cvar.
    rex::perf::SetCsvLogPath(rex::cvar::GetFlagByName("perf_log_csv"));
#endif

    // Run debug tools only if enabled via hardware.toml (dev_debug_runtime = true)
    if (REXCVAR_GET(dev_debug_runtime))
    {
      debug_tools::PerformMissingFunctionScan();
      debug_tools::PerformStubSweep();
    }
  }

  void OnConfigureFonts(ImFontAtlas *atlas) override
  {
    wet::settings::comparison::AddFonts(atlas);
  }

  void OnCreateDialogs(rex::ui::ImGuiDrawer *drawer) override
  {
    wet::menu::SetExitWindow(window());
    wet::settings::input::Attach(window());
    wet::fov::Init(drawer);
    wet::settings::comparison::Init(drawer, immediate_drawer(), [this]
                                    { return HasInteractiveOverlay(); });
    wet::mouse::MouseLook::Get().Attach(window(), drawer, [this]
                                      { return HasInteractiveOverlay() || wet::settings::comparison::Active(); });
    wet::menu::AttachPointer(window());
  }

  bool HasAppOverlay() const override
  {
    return wet::fov::IsOpen();
  }

  void OnPreTerminateTitle() override
  {
    wet::settings::comparison::Shutdown();
    wet::menu::SetExitWindow(nullptr);
    wet::menu::DetachPointer();
    wet::mouse::MouseLook::Get().Detach();
    wet::settings::input::Detach();
    wet::engine::Shutdown();
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    rex::perf::FlushCsv();
#endif
  }

  void OnShutdown() override
  {
    wet::settings::comparison::Shutdown();
    wet::menu::SetExitWindow(nullptr);
    wet::menu::DetachPointer();
    wet::mouse::MouseLook::Get().Detach();
    wet::settings::input::Detach();
    wet::engine::Shutdown();
    wet::fov::Shutdown();
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    rex::perf::FlushCsv();
#endif
  }

  void OnConfigurePaths(rex::PathConfig &paths) override
  {
    // --game_data_root / REX_GAME_DATA_ROOT still win: this cvar is read
    // before any config file loads, so it's already non-empty here if set.
    if (paths.game_data_root.empty())
    {
      paths.game_data_root = utils::RepoRoot() / "assets";
    }

    // Hardware/rendering settings become the SDK's primary config file, so
    // the in-game Settings overlay's "Save to config" also lands here.
    paths.config_path = utils::SettingsDir() / "hardware.toml";

    // Input mapping lives in its own file, loaded manually below (the SDK
    // only auto-loads the single path above).
    utils::LoadSettingsFiles();
  }

  // Override virtual hooks for customization:
  // void OnPostInitLogging() override {}
  // void OnPreSetup(rex::RuntimeConfig& config) override {}
  // void OnLoadXexImage(std::string& xex_image) override {}
  // void OnPostLoadXexImage() override {}
  // void OnPostSetup() override {}
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override;
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementNotificationDialog() override;
  // void OnShutdown() override {}
  // void OnConfigurePaths(rex::PathConfig& paths) override {}
};
