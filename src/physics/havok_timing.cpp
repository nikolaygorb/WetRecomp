#include "generated/default/wetrecomp_pch.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>

REXCVAR_DEFINE_BOOL(wet_physics_timing_fix, true, "Gameplay",
                    "Keep Havok's slow-body damping and sleep checks at the console's 30 Hz "
                    "rate at any frame rate (bodies and dropped weapons no longer freeze in "
                    "mid-air at high FPS)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_INT32(wet_physics_step_mode, -1, "Gameplay",
                     "Engine physics step mode: -1 = game (4), 0 = one step per frame, "
                     "1/2/3 = fixed 1/30, 1/60, 1/120 s steps (bodies move in those steps), "
                     "4/5/6 = steps of at most 1/30, 1/60, 1/120 s")
    .range(-1, 6)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82C1FC48);
REX_EXTERN(__imp__sub_82EE1260);
REX_EXTERN(__imp__sub_82C228C0);

namespace
{
  constexpr float kConsoleStep = 1.0f / 30.0f;

  // PhysicsStepModeController's current value.
  constexpr uint32_t kStepMode = 0x835010AC;

  // physics::World
  constexpr uint32_t kWorldAdaptive = 216;      // u8: adaptive substeps on
  constexpr uint32_t kWorldAdaptiveRef = 220;   // f32: frame time of kWorldAdaptiveCount
  constexpr uint32_t kWorldAdaptiveMin = 224;   // u32
  constexpr uint32_t kWorldAdaptiveMax = 228;   // u32
  constexpr uint32_t kWorldAdaptiveCount = 232; // u32: substeps at or above the threshold
  constexpr uint32_t kWorldAdaptiveLimit = 236; // f32: threshold
  constexpr uint32_t kWorldHavok = 248;         // hkpWorld*

  // hkpWorld: hkpSolverInfo at +416.
  constexpr uint32_t kSolverInfo = 416;
  constexpr uint32_t kSlowMultiplier = kSolverInfo + 100 + 8; // + 28 * class
  constexpr uint32_t kDeactivationClasses = 6;
  constexpr uint32_t kDeactivationInfoBytes = 28;
  constexpr uint32_t kNumSteps = kSolverInfo + 276;      // s32: solver substeps per step
  constexpr uint32_t kIntegrateCounter = kSolverInfo + 295; // u8

  // Solver substeps for a 1/30 s step on the console; 0 = the world's current count.
  std::atomic<int32_t> g_reference_substeps{0};
  // Set while an hkpWorld step must not advance the sleep checks.
  std::atomic<bool> g_hold_sleep_checks{false};

  std::mutex g_mutex;
  struct WorldTiming
  {
    float tick_time = kConsoleStep; // the first step of a new world counts
    // Substep counts already logged (bit n = n substeps). The engine's adaptive count flips
    // between two values around its threshold, so log each count once per world.
    uint32_t logged_substeps = 0;
  };
  std::unordered_map<uint32_t, WorldTiming> g_worlds;

  float LoadFloat(uint8_t *base, uint32_t address)
  {
    return std::bit_cast<float>(uint32_t(REX_LOAD_U32(address)));
  }

  void StoreFloat(uint8_t *base, uint32_t address, float value)
  {
    REX_STORE_U32(address, std::bit_cast<uint32_t>(value));
  }

  // sub_82C1FC48's adaptive substep count, for a 1/30 s frame.
  int32_t ConsoleSubsteps(uint8_t *base, uint32_t world)
  {
    if (!REX_LOAD_U8(world + kWorldAdaptive))
      return 0;
    const float limit = LoadFloat(base, world + kWorldAdaptiveLimit);
    const uint32_t count = REX_LOAD_U32(world + kWorldAdaptiveCount);
    if (!(kConsoleStep < limit))
      return int32_t(count);
    const float reference = LoadFloat(base, world + kWorldAdaptiveRef);
    if (!(reference > 0.f) || !std::isfinite(reference))
      return 0;
    float steps = kConsoleStep / reference * float(count);
    steps = std::max(steps, float(REX_LOAD_U32(world + kWorldAdaptiveMin)));
    uint32_t result = uint32_t(int32_t(steps));
    result = std::min(result, uint32_t(REX_LOAD_U32(world + kWorldAdaptiveMax)));
    return int32_t(std::max<uint32_t>(result, 1));
  }
} // namespace

// sub_82F0E400 (bodies without constraints) and sub_82F0F5A8 (solver islands), right after
// a motion stored its incremented step counter (r11 = counter + 1, check = r11 & 3): undo
// the increment and take the "no check this step" branch while the sleep checks are held.
void WetHavokSleepCheckBodies(PPCRegister &r9, PPCRegister &r11, PPCRegister &r31)
{
  if (!g_hold_sleep_checks.load(std::memory_order_relaxed))
    return;
  uint8_t *base = rex::Runtime::instance()->virtual_membase();
  REX_STORE_U8(r31.u32 + 9, uint8_t(r11.u32 - 1));
  r9.u64 = 1;
}

void WetHavokSleepCheckIslands(PPCRegister &r8, PPCRegister &r11, PPCRegister &r31)
{
  if (!g_hold_sleep_checks.load(std::memory_order_relaxed))
    return;
  uint8_t *base = rex::Runtime::instance()->virtual_membase();
  REX_STORE_U8(r31.u32 + 9, uint8_t(r11.u32 - 1));
  r8.u64 = 1;
}

// physics::World::Step (single-threaded world, this = r3).
REX_HOOK_RAW(sub_82C1FC48)
{
  const uint32_t world = ctx.r3.u32;
  g_reference_substeps.store(REXCVAR_GET(wet_physics_timing_fix) ? ConsoleSubsteps(base, world)
                                                                  : 0,
                             std::memory_order_relaxed);

  const int32_t mode = REXCVAR_GET(wet_physics_step_mode);
  if (mode < 0)
  {
    __imp__sub_82C1FC48(ctx, base);
    return;
  }
  const uint32_t game_mode = REX_LOAD_U32(kStepMode);
  REX_STORE_U32(kStepMode, uint32_t(mode));
  __imp__sub_82C1FC48(ctx, base);
  REX_STORE_U32(kStepMode, game_mode);
}

// hkpWorld::stepDeltaTime (r3 = hkpWorld, f1 = step), only called from the loop above.
REX_HOOK_RAW(sub_82EE1260)
{
  const uint32_t world = ctx.r3.u32;
  const float step = float(ctx.f1.f64);
  if (!REXCVAR_GET(wet_physics_timing_fix) || !(step > 0.f) || !std::isfinite(step))
  {
    __imp__sub_82EE1260(ctx, base);
    return;
  }

  const int32_t substeps = std::max<int32_t>(int32_t(REX_LOAD_U32(world + kNumSteps)), 1);
  int32_t console_substeps = g_reference_substeps.load(std::memory_order_relaxed);
  if (console_substeps <= 0)
    console_substeps = substeps;

  bool tick;
  bool log = false;
  {
    std::lock_guard lock(g_mutex);
    if (g_worlds.size() > 64) // worlds are created per level; drop stale entries
      g_worlds.clear();
    auto &timing = g_worlds[world];
    timing.tick_time += step;
    tick = timing.tick_time >= kConsoleStep * 0.999f;
    if (tick)
      timing.tick_time = std::min(timing.tick_time - kConsoleStep, kConsoleStep);
    timing.tick_time = std::max(timing.tick_time, 0.f);
    const uint32_t bit = 1u << std::min(substeps, 31);
    if (!(timing.logged_substeps & bit))
    {
      timing.logged_substeps |= bit;
      log = true;
    }
  }

  // Raise each class's multiplier to (this substep / console substep).
  const float exponent =
      (step / float(substeps)) / (kConsoleStep / float(console_substeps));
  float original[kDeactivationClasses];
  for (uint32_t i = 0; i < kDeactivationClasses; ++i)
  {
    const uint32_t address = world + kSlowMultiplier + i * kDeactivationInfoBytes;
    original[i] = LoadFloat(base, address);
    if (original[i] > 0.f && original[i] < 1.f)
      StoreFloat(base, address, std::pow(original[i], exponent));
  }
  if (log)
    REXLOG_INFO("WET physics timing: hkpWorld {:08X}, step {:.5f} s, {} solver substeps "
                "(console {}), slow-body multiplier {:.4f} -> {:.4f}",
                world, step, substeps, console_substeps, original[2],
                LoadFloat(base, world + kSlowMultiplier + 2 * kDeactivationInfoBytes));

  // Between ticks the world's counter is set so that this step toggles no select flag
  // (counter + 1 is not a multiple of 4), and every motion skips its check.
  const uint8_t counter = REX_LOAD_U8(world + kIntegrateCounter);
  if (!tick)
  {
    REX_STORE_U8(world + kIntegrateCounter, uint8_t(0));
    g_hold_sleep_checks.store(true, std::memory_order_relaxed);
  }

  __imp__sub_82EE1260(ctx, base);

  if (!tick)
  {
    g_hold_sleep_checks.store(false, std::memory_order_relaxed);
    REX_STORE_U8(world + kIntegrateCounter, counter);
  }
  for (uint32_t i = 0; i < kDeactivationClasses; ++i)
    StoreFloat(base, world + kSlowMultiplier + i * kDeactivationInfoBytes, original[i]);
}

// physics::MultiThreadWorld's step goes through the multithreaded simulation, which this
// file does not cover. The game never selects it; say so if it ever runs.
REX_HOOK_RAW(sub_82C228C0)
{
  static std::atomic<bool> warned{false};
  if (REXCVAR_GET(wet_physics_timing_fix) && !warned.exchange(true))
    REXLOG_WARN("WET physics timing: multithreaded Havok world in use; "
                "wet_physics_timing_fix and wet_physics_step_mode do not apply to it");
  __imp__sub_82C228C0(ctx, base);
}
