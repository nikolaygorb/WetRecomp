#include "viewer.h"
#include "layout.h"
#include "painter.h"

#include <utility>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>

namespace wet::settings::comparison
{
  Viewer::Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &textures, SharedState &shared,
                 std::function<bool()> other_overlay)
      : ImGuiDialog(drawer), textures_(textures), shared_(shared), other_overlay_(std::move(other_overlay))
  {
    // The base constructor registered the dialog before this class's IsActive was available.
    drawer->RequestActivityUpdate();
  }

  Viewer::~Viewer()
  {
    if (IsActive()) Close();
  }

  void Viewer::Begin(std::vector<Option> options)
  {
    options_ = std::move(options);
    current_ = InitialOption(options_);
    choice_.reset();
    phase_ = Phase::kStart;
    controls_.Begin();
    shared_.active = true;
    imgui_drawer()->RequestActivityUpdate();
  }

  std::optional<Choice> Viewer::TakeChoice() { return std::exchange(choice_, std::nullopt); }

  ActionSet Viewer::EnabledActions() const
  {
    ActionSet enabled;
    enabled.set();
    enabled[kLower] = enabled[kHigher] = before_ && Selected().choices.size() > 2;
    enabled[kUseBefore] = enabled[kKeepAfter] = phase_ == Phase::kReady;
    return enabled;
  }

  // The picture before stays: another value can still be tried against it.
  void Viewer::Fail(std::string reason)
  {
    preview_.Restore();
    after_.reset();
    phase_ = Phase::kFailed;
    message_ = std::move(reason);
    REXLOG_WARN("Compare graphics: {} ({})", message_, Selected().key);
  }

  void Viewer::Render(Phase phase)
  {
    preview_.Restore();
    const auto &option = Selected();
    if (rex::cvar::GetFlagByName(option.key) != option.Before())
      return Fail("Live settings changed. Reopen Compare graphics.");
    if (phase == Phase::kAfter && !preview_.Set(option.key, option.After())) return Fail("Setting unavailable");
    phase_ = phase;
    settle_.Start(phase == Phase::kBefore ? SettleTimer::Picture::kBefore :
                  option.temporal ? SettleTimer::Picture::kAfterUpscaler : SettleTimer::Picture::kAfter,
                  shared_.swaps.load(), ImGui::GetTime());
  }

  void Viewer::Advance()
  {
    if (phase_ != Phase::kBefore && phase_ != Phase::kAfter) return;
    const auto &option = Selected();
    const bool before = phase_ == Phase::kBefore;
    if (rex::cvar::GetFlagByName(option.key) != (before ? option.Before() : option.After()))
      return Fail("Live setting changed");
    const auto state = settle_.Update(shared_.swaps.load(), ImGui::GetTime());
    if (state == SettleTimer::State::kFailed) return Fail(settle_.Message());
    message_ = settle_.Message();
    if (state == SettleTimer::State::kWaiting) return;
    auto picture = CaptureGuestFrame(textures_);
    if (!picture) return Fail("Preview unavailable");
    if (before)
    {
      before_ = std::move(picture);
      return Render(Phase::kAfter);
    }
    after_ = std::move(picture);
    preview_.Restore();
    phase_ = Phase::kReady;
  }

  void Viewer::ChangeSetting(int direction)
  {
    preview_.Restore();
    current_ = (current_ + options_.size() + direction) % options_.size();
    before_.reset();
    after_.reset();
    Render(Phase::kBefore);
  }

  void Viewer::ChangeValue(int direction)
  {
    auto &option = options_[current_];
    const auto count = option.choices.size();
    do option.after = (option.after + count + direction) % count;
    while (option.after == option.before);
    after_.reset();
    Render(Phase::kAfter);
  }

  void Viewer::Close()
  {
    preview_.Restore();
    before_.reset();
    after_.reset();
    controls_.End();
    // Last: from here on the guest thread may open the viewer again.
    shared_.active = false;
  }

  void Viewer::Close(const std::string &value)
  {
    choice_ = Choice{Selected().key, value};
    Close();
  }

  bool Viewer::Handle(Action action)
  {
    switch (action)
    {
    case kBack: Close(); return false;
    case kUseBefore: Close(Selected().Before()); return false;
    case kKeepAfter: Close(Selected().After()); return false;
    case kPrevious: ChangeSetting(-1); break;
    case kNext: ChangeSetting(1); break;
    case kLower: ChangeValue(-1); break;
    case kHigher: ChangeValue(1); break;
    case kActions: break;
    }
    return true;
  }

  void Viewer::OnDraw(ImGuiIO &)
  {
    if (!IsActive()) return;
    const auto *viewport = ImGui::GetMainViewport();
    if (other_overlay_() || viewport->Size.x <= 0 || viewport->Size.y <= 0) return Close();
    // The click that opened the viewer may still arrive in its first frame.
    if (phase_ == Phase::kStart) return Render(Phase::kBefore);

    const auto at = Arrange(viewport->Pos, viewport->Size);
    // Before painting: an action may free a picture the draw list would keep.
    if (!Handle(controls_.Read(at, EnabledActions()))) return;
    Advance();
    // Such as FSR 4 falling back to FSR 3, or a scale too large to upscale to.
    const auto &status = settle_.UpscalerText();
    const bool note = phase_ == Phase::kReady && Selected().temporal && status.find('(') != std::string::npos;
    Paint(at, {Selected(), before_, after_, phase_ == Phase::kReady, message_, note ? status : std::string{},
               EnabledActions(), controls_.Hovered(at), controls_.Split(), controls_.Gamepad()});
  }
}
