#include "scene_probe.h"
#include "device_layout.h"
#include "scene_camera.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>

REXCVAR_DEFINE_DOUBLE(wet_engine_scene_cut_distance, 0.0, "Render/Engine",
                      "Teleport threshold in WET metres; 0 disables translation cuts. "
                      "Rotation, clock and SDK history resets still apply.")
    .range(0.0, 100000.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
// physics::World defaults to (0,-9.81,0)
// The same world/view units therefore use the SI physics scale, one metre.
REXCVAR_DEFINE_DOUBLE(wet_engine_scene_meters_per_unit, 1.0, "Render/Engine",
                      "Metres per WET world unit (SI physics, unscaled Havok transforms); 0 "
                      "suppresses frame generation.")
    .range(0.0, 1000.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(wet_engine_scene_auto_opaque, false, "Render/Engine",
                    "Ask the SDK for an automatic opaque snapshot for reactive masks; enable after "
                    "checking the scene's blend ordering.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace wet::engine::scene
{
  namespace
  {
    using namespace rex::graphics::title;
    std::atomic<bool> enabled{false}, active{false};
    std::mutex mutex;
    rex::memory::Memory *memory = nullptr;
    uint64_t session = 0, frame = 1;

    // Shader object -> created by Scaleform (HUD). Address reuse overwrites.
    std::unordered_map<uint32_t, bool> hud_shaders;

    struct CameraState
    {
      camera::Camera camera;
      bool valid = false;
      float time = 0;
      bool time_valid = false;
    };
    // Render jobs can move between host threads. Their PPCContext, unlike a host
    // thread_local, identifies the guest job that consumed the camera command.
    std::unordered_map<const void *, std::vector<CameraState>> cameras;
    std::unordered_map<const void *, uint32_t> gui_scopes;
    const void *draw_context = nullptr;
    uint32_t draw_device = 0;
    DeviceSnapshot observed_state, view_state, last_draw_state;
    uint64_t last_draw_frame = 0;
    camera::Camera current_camera, previous_camera;
    uint64_t observed_view = 0, marked_view = 0, scene_end_frame = 0, post_end_frame = 0;
    uint64_t previous_view = 0;
    bool post_started = false, hud_seen = false;
    uint32_t camera_draws = 0;
    float simulation_time = 0, previous_time = 0, frame_seconds = 0;
    bool time_valid = false, previous_time_valid = false;
    uint32_t reset_reason = 0;
    bool scene_retry = false, frame_retry = false;
    DeviceSnapshot retry_state;

    // WET's ObjToClip at c0-c3 equals PV for objects at the world origin.
    constexpr uint32_t kCameraRegister = 0;

    uint8_t *Access(uint32_t address, uint32_t bytes, bool write = false)
    {
      if (!memory || !address || !bytes || uint64_t(address) + bytes > 0x100000000ull)
        return nullptr;
      const auto access = memory->QueryRangeAccess(address, bytes);
      if (access == rex::memory::PageAccess::kNoAccess || (write && !(uint32_t(access) & 2)))
        return nullptr;
      return memory->TranslateVirtual<uint8_t *>(address);
    }
    bool Snapshot(uint32_t device, DeviceSnapshot &state)
    {
      const auto *bytes = Access(device, kDeviceBytes);
      return bytes && SnapshotDevice({bytes, kDeviceBytes}, state);
    }
    bool Hud(uint32_t object)
    {
      const auto found = hud_shaders.find(object);
      return found != hud_shaders.end() && found->second;
    }
    bool HudDraw(const void *context, const DeviceSnapshot &state)
    {
      return gui_scopes.contains(context) || Hud(state.vs) || Hud(state.ps);
    }
    bool ConsumerWanted()
    {
      const auto frames = rex::cvar::GetFlagByName("native_scene_frames");
      const auto sr = rex::cvar::GetFlagByName("native_temporal_upscaler");
      const auto fg = rex::cvar::GetFlagByName("native_frame_generation");
      return frames == "true" || frames == "1" || (!sr.empty() && sr != "off") ||
             (!fg.empty() && fg != "off");
    }

    enum class Queued
    {
      kYes,
      kNoRingSpace,
      kNo,
    };
    Queued Queue(uint32_t device_address, ScenePoint point, const DeviceSnapshot &state,
                 const camera::Camera *camera = nullptr, uint32_t camera_register = kNoRegister)
    {
      if (!state.CanAnnotate())
        return Queued::kNo;
      auto *device = Access(device_address, kDeviceBytes, true);
      if (!device)
        return Queued::kNo;
      SceneMarker marker;
      marker.point = point;
      marker.frame = frame;
      marker.session = session;
      marker.device = device_address;
      marker.width = state.viewport_valid ? state.viewport[2] : kDisplayWidth;
      marker.height = state.viewport_valid ? state.viewport[3] : kDisplayHeight;
      if (point == ScenePoint::kView)
      {
        if (camera)
        {
          marker.flags |= kSceneCamera;
          marker.camera = camera->matrices;
          marker.camera_register = camera_register;
          marker.delta_time = frame_seconds;
          marker.meters_per_unit = float(REXCVAR_GET(wet_engine_scene_meters_per_unit));
          if (REXCVAR_GET(wet_engine_scene_auto_opaque))
            marker.flags |= kSceneAutoOpaque;
          marker.reset_reason = reset_reason;
          if (reset_reason)
            marker.flags |= kSceneReset;
          // WET's guest composition is 1280x720. No stretch/crop claim is made:
          // a verified viewport maps 1:1, including its letterbox origin.
          marker.frame_x = uint16_t(state.viewport[0]);
          marker.frame_y = uint16_t(state.viewport[1]);
          marker.frame_width = uint16_t(state.viewport[2]);
          marker.frame_height = uint16_t(state.viewport[3]);
        }
        if (!camera || !frame_seconds || !marker.meters_per_unit)
          marker.flags |= kSceneNoFrameGeneration;
      }
      const uint32_t cursor = Be32(device + kRingCursor), safe_end = Be32(device + kRingSafeEnd);
      constexpr uint32_t bytes = (uint32_t(kSceneWords) + 1) * 4;
      // The XDK cursor points at the LAST written word (stwu). Append only in
      // already reserved space; do not call the title's reserve helper or replay work.
      if (!cursor || (cursor & 3) || uint64_t(cursor) + bytes > safe_end ||
          uint64_t(cursor) + bytes + 4 > 0x100000000ull)
        return Queued::kNoRingSpace;
      auto *output = Access(cursor + 4, bytes, true);
      if (!output)
        return Queued::kNo;
      const auto words = EncodeScene(marker);
      PutBe32(output, SceneHeader());
      for (size_t i = 0; i < words.size(); ++i)
        PutBe32(output + 4 + i * 4, words[i]);
      PutBe32(device + kRingCursor, cursor + bytes);
      return Queued::kYes;
    }
    bool MarkView(uint32_t device, const DeviceSnapshot &state, uint32_t camera_register)
    {
      if (Queue(device, ScenePoint::kView, state, &current_camera, camera_register) != Queued::kYes)
        return false;
      view_state = state;
      marked_view = frame;
      return true;
    }
    void DeferredView(const void *context, uint32_t device, const DeviceSnapshot &state)
    {
      if (observed_view == frame && draw_context == context && scene_end_frame != frame &&
          state.CanAnnotate() && state.SameTargets(observed_state) &&
          (marked_view != frame || !state.SameTargets(view_state)))
      {
        // The camera was proved against a logical draw in the recorded buffer.
        // After replay, constants/shader may have changed; the SDK checks the
        // executed draw's viewport and attachments rather than stale registers.
        MarkView(device, state, kNoRegister);
      }
    }
    Queued EndScene(uint32_t device, const DeviceSnapshot &state)
    {
      if (marked_view != frame || scene_end_frame == frame || !state.SameTargets(view_state))
        return Queued::kNo;
      const Queued queued = Queue(device, ScenePoint::kSceneEnd, state);
      if (queued == Queued::kYes)
        scene_end_frame = frame;
      return queued;
    }
    void MarkPostEnd(const void *context, uint32_t device, const DeviceSnapshot &state)
    {
      if (scene_end_frame != frame || draw_context != context || !state.MainViewport())
        return;
      const bool first_hud = !hud_seen;
      hud_seen = true;
      // Only annotate a color attachment already bound by the preceding draw.
      const bool bound = last_draw_frame == frame && state.viewport == last_draw_state.viewport &&
                         state.surface == last_draw_state.surface &&
                         state.color == last_draw_state.color;
      if (first_hud && post_end_frame != frame && state.CanAnnotate() && bound &&
          Queue(device, ScenePoint::kPostEnd, state) == Queued::kYes)
        post_end_frame = frame;
    }
    void NoteClock(const CameraState &state)
    {
      time_valid = state.time_valid;
      simulation_time = state.time_valid ? state.time : 0.f;
      frame_seconds = 0;
      if (!time_valid || !previous_time_valid)
        return;
      const double delta = double(simulation_time) - previous_time;
      if (delta < 0 || delta > .25)
      {
        reset_reason = 1; // Clock discontinuity: load, seek or a long pause.
        return;
      }
      frame_seconds = float(delta);
    }
    // A cut between consecutive views: teleport, turn-around or an abrupt FOV change.
    void NoteCut(const camera::Camera &cam)
    {
      if (previous_view + 1 != frame)
        return;
      double jump = 0, forward = 0;
      for (size_t i = 0; i < 3; ++i)
      {
        jump += std::pow(cam.eye[i] - previous_camera.eye[i], 2);
        forward += double(cam.matrices.view[8 + i]) * previous_camera.matrices.view[8 + i];
      }
      const double cut = REXCVAR_GET(wet_engine_scene_cut_distance);
      if (cut > 0 && jump > cut * cut)
        reset_reason = 2;
      else if (forward < .5)
        reset_reason = 3;
      else
      {
        const double old_fov = std::abs(previous_camera.matrices.projection[5]);
        const double new_fov = std::abs(cam.matrices.projection[5]);
        if (old_fov > 0 && (new_fov > old_fov * 1.5 || new_fov < old_fov / 1.5))
          reset_reason = 4; // Abrupt FOV cut; smooth camera zooms retain history.
      }
    }
  } // namespace

  void Initialize(rex::Runtime &runtime)
  {
    std::lock_guard lock(mutex);
    auto *graphics = runtime.graphics_system();
    if (!graphics || graphics->GetTitleSceneProtocolVersion() < kSceneProtocolVersion)
    {
      REXLOG_INFO("WET engine: scene protocol {} unavailable on this backend",
                  kSceneProtocolVersion);
      return;
    }
    memory = runtime.memory();
    session = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count());
    active.store(ConsumerWanted(), std::memory_order_release);
    enabled.store(true, std::memory_order_release);
    REXLOG_INFO("WET engine: protocol {}, session {}", kSceneProtocolVersion, session);
  }
  bool Enabled()
  {
    return enabled.load(std::memory_order_acquire);
  }
  bool Active()
  {
    return active.load(std::memory_order_acquire);
  }

  void OnCreateShader(bool pixel, uint32_t object, uint32_t caller)
  {
    if (!Enabled() || !object)
      return;
    std::lock_guard lock(mutex);
    // Scaleform's D3D creation wrappers are sub_831ADB10 / sub_831ADB58.
    // CreateShader calls InitializeShader internally: the outer call comes
    // last and supplies the Scaleform provenance.
    hud_shaders[object] = pixel ? (caller >= 0x831ADB58 && caller < 0x831ADBA0)
                                : (caller >= 0x831ADB10 && caller < 0x831ADB58);
  }
  void OnCameraBegin(const void *context, uint32_t address)
  {
    if (!Enabled() || !Active())
      return;
    std::lock_guard lock(mutex);
    if (cameras.size() >= 32 && !cameras.contains(context))
      return;
    CameraState state;
    if (const auto *bytes = Access(address, kCameraBytes))
      state.valid = camera::ReadCamera({bytes, kCameraBytes}, state.camera);
    if (const auto *clock = Access(kRenderSimulationTime, 4))
    {
      state.time = BeFloat(clock);
      state.time_valid = std::isfinite(state.time) && state.time >= 0;
    }
    auto &stack = cameras[context];
    if (stack.size() >= 16)
    {
      stack.clear();
      state.valid = false;
    }
    stack.push_back(state);
  }
  void OnCameraEnd(const void *context)
  {
    if (!Enabled())
      return;
    std::lock_guard lock(mutex);
    if (const auto found = cameras.find(context); found != cameras.end())
    {
      found->second.pop_back();
      if (found->second.empty())
        cameras.erase(found);
    }
  }
  bool OnGuiBegin(const void *context)
  {
    if (!Active())
      return false;
    std::lock_guard lock(mutex);
    if (gui_scopes.size() >= 32 && !gui_scopes.contains(context))
      return false;
    ++gui_scopes[context];
    // The widget callback queues 2D batches; its GPU draws execute after it
    // returns. At entry, the preceding post draw is still bound and no GUI
    // batch has been submitted. Do not wait for an inline GUI draw.
    if (scene_end_frame == frame)
    {
      DeviceSnapshot state;
      if (Snapshot(draw_device, state))
        MarkPostEnd(context, draw_device, state);
    }
    return true;
  }
  void OnGuiEnd(const void *context)
  {
    std::lock_guard lock(mutex);
    const auto found = gui_scopes.find(context);
    if (found != gui_scopes.end() && !--found->second)
      gui_scopes.erase(found);
  }
  void BeforePost(const void *context)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    if (observed_view != frame || draw_context != context)
      return; // A game-thread request is not the render job that executes it.
    DeviceSnapshot state;
    if (!Snapshot(draw_device, state))
      return;
    // The final AA/DoF chain (82CB4DD8) establishes the scene end. The earlier
    // HDR/image post (82CB5FB0) can run at full viewport before actors are
    // drawn: retaining there captured an environment-only image.
    if (!state.MainViewport() || !state.SameTargets(observed_state) || post_started)
      return;
    DeferredView(context, draw_device, state);
    post_started = true;
    // This stage may flush more draws before resolving the main scene. Retain
    // at that resolve, not at this entry or an earlier environment-only resolve.
  }
  void BeforeDraw(const void *context, uint32_t device)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    DeviceSnapshot state;
    if (!Snapshot(device, state))
      return;
    if (HudDraw(context, state))
      MarkPostEnd(context, device, state);
  }
  void AfterDraw(const void *context, uint32_t device)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    DeviceSnapshot state;
    if (!Snapshot(device, state))
      return;
    last_draw_state = state;
    last_draw_frame = frame;
    // The menu has a depth-tested quad with valid camera constants, but it
    // writes no scene depth. Treating it as a scene toggles scaled targets as
    // the SDK's view expires. Establish the camera on depth-writing geometry.
    if (HudDraw(context, state) || post_started || scene_end_frame == frame ||
        (state.tiling && state.tile_count != 1) || !state.MainViewport() ||
        !(state.depth_control & 2) || !(state.depth_control & 4))
      return;
    const auto found = cameras.find(context);
    const auto *constants = Access(device + kConstantBegin, 4096);
    if (found == cameras.end() || found->second.empty() || !found->second.back().valid || !constants)
      return;
    const auto &cam = found->second.back().camera;
    std::array<uint32_t, 16> words{};
    for (size_t i = 0; i < words.size(); ++i)
      words[i] = Be32(constants + kCameraRegister * 16 + i * 4);
    uint32_t camera_register = kNoRegister;
    if (camera::math::CameraRegistersMatch(words, cam.matrices.view_projection))
      camera_register = kCameraRegister;
    else if (!camera::ObjectCameraMatches(constants, cam))
      return;
    if (observed_view != frame)
    {
      NoteClock(found->second.back());
      NoteCut(cam);
    }
    current_camera = cam;
    observed_state = state;
    observed_view = frame;
    draw_context = context;
    draw_device = device;
    // Several views a frame: a draw the backend skips (pipeline still building)
    // must not lose the view; a later accepted one replaces an earlier one.
    const uint32_t ordinal = ++camera_draws;
    if ((ordinal == 1 || ordinal == 8 || ordinal == 32 || marked_view != frame ||
         !state.SameTargets(view_state)) &&
        state.CanAnnotate())
      MarkView(device, state, camera_register);
  }
  void BeforeResolve(const void *context, uint32_t device, uint32_t flags)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    DeviceSnapshot state;
    if (!Snapshot(device, state))
      return;
    DeferredView(context, device, state);
    const bool color = (flags & 7) == 0;
    // The first color resolve of the view's targets after the final post chain.
    if (!color || draw_context != context || !post_started || scene_end_frame == frame ||
        !state.SameTargets(view_state))
      return;
    if (EndScene(device, state) == Queued::kNoRingSpace && !(flags & ~7u))
    {
      // No ring space before the resolve: mark right after it.
      scene_retry = true;
      retry_state = state;
    }
  }
  void AfterResolve(uint32_t device)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    if (!scene_retry)
      return;
    scene_retry = false;
    DeviceSnapshot now;
    if (Snapshot(device, now) && now.SameTargets(retry_state))
      EndScene(device, now);
  }
  void BeforeSwap(uint32_t device)
  {
    if (!Active())
      return;
    std::lock_guard lock(mutex);
    DeviceSnapshot state;
    if (!Snapshot(device, state))
      return;
    if (marked_view != frame)
      Queue(device, ScenePoint::kView, state); // No camera: cancels the frame's view.
    // A swap target may already contain the HUD. Only the actual pre-HUD draw
    // boundary can produce kPostEnd; do not invent a HUDless image at Swap.
    frame_retry = Queue(device, ScenePoint::kFrameEnd, state) != Queued::kYes;
  }
  void OnSwap(uint32_t device)
  {
    if (!Enabled())
      return;
    std::lock_guard lock(mutex);
    if (frame_retry)
    {
      frame_retry = false;
      DeviceSnapshot state;
      if (Snapshot(device, state))
        Queue(device, ScenePoint::kFrameEnd, state);
    }
    if (Active())
    {
      if (observed_view == frame)
      {
        previous_camera = current_camera;
        previous_view = frame;
        previous_time = simulation_time;
        previous_time_valid = time_valid;
      }
      else
        previous_time_valid = false;
    }
    ++frame;
    post_started = hud_seen = scene_retry = false;
    camera_draws = reset_reason = 0;
    active.store(ConsumerWanted(), std::memory_order_release);
  }
  void Shutdown()
  {
    std::lock_guard lock(mutex);
    enabled.store(false, std::memory_order_release);
    active.store(false, std::memory_order_release);
  }
} // namespace wet::engine::scene
