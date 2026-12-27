#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <rex/ui/imgui_dialog.h>

#include "controls.h"
#include "guest_frame.h"
#include "live_preview.h"
#include "options.h"
#include "settle_timer.h"

namespace wet::settings::comparison
{
  struct SharedState
  {
    // Hands the viewer's data over: to the UI thread when set, back to the guest when cleared.
    std::atomic<bool> active{false};
    std::atomic<uint64_t> swaps{0};
  };

  struct Choice
  {
    std::string key, value;
  };

  class Viewer final : public rex::ui::ImGuiDialog
  {
  public:
    Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &textures, SharedState &shared,
           std::function<bool()> other_overlay);
    ~Viewer() override;

    void Begin(std::vector<Option> options);
    std::optional<Choice> TakeChoice();

    bool IsActive() const override { return shared_.active.load(); }
    bool WantsContinuousRepaint() const override { return IsActive(); }

  protected:
    void OnDraw(ImGuiIO &io) override;

  private:
    enum class Phase { kStart, kBefore, kAfter, kReady, kFailed };

    const Option &Selected() const { return options_[current_]; }
    ActionSet EnabledActions() const;
    void Render(Phase phase);
    void Advance();
    void Fail(std::string reason);
    void ChangeSetting(int direction);
    void ChangeValue(int direction);
    // False once the viewer is closed.
    bool Handle(Action action);
    void Close();
    void Close(const std::string &value);

    rex::ui::ImmediateDrawer &textures_;
    SharedState &shared_;
    std::function<bool()> other_overlay_;
    std::vector<Option> options_;
    size_t current_ = 0;
    Phase phase_ = Phase::kStart;
    Picture before_, after_;
    Controls controls_;
    LivePreview preview_;
    SettleTimer settle_;
    std::string message_;
    std::optional<Choice> choice_;
  };
}
