// The loading screen stays until the shaders of the level are compiled.

#include "generated/default/wetrecomp_pch.h"

#include <rex/graphics/title_shader.h>

REX_EXTERN(__imp__sub_828E4748);

namespace
{
  // GSLoading.
  constexpr uint32_t kFadeA = 56, kFadeB = 60;     // Running, null once done.
  constexpr uint32_t kFlags = 168;                 // A bit set.
  constexpr uint32_t kWaitDone = 296;              // A byte, asked with kWaits.

  constexpr uint32_t kDataReadySent = 1u << 3;
  constexpr uint32_t kDataLoaded = 1u << 5;
  constexpr uint32_t kWaits = 1u << 8;
} // namespace

// GSLoading::Update(state). Once these conditions of its own are met it sends "DataReady", which
// lets the screen end. Taken for sent, it doesn't: until they were met before the call, when all of
// the level's shaders are known, and then until those are compiled.
REX_HOOK_RAW(sub_828E4748)
{
  const uint32_t state = ctx.r3.u32;
  const uint32_t flags = REX_LOAD_U32(state + kFlags);
  if (flags & kDataReadySent)
  {
    __imp__sub_828E4748(ctx, base);
    return;
  }
  const bool ready = (flags & kDataLoaded) && !REX_LOAD_U32(state + kFadeA) &&
                     !REX_LOAD_U32(state + kFadeB) &&
                     (!(flags & kWaits) || REX_LOAD_U8(state + kWaitDone));
  if (ready && !rex::graphics::title::HoldLoadingForShaders())
  {
    __imp__sub_828E4748(ctx, base);
    return;
  }
  REX_STORE_U32(state + kFlags, flags | kDataReadySent);
  __imp__sub_828E4748(ctx, base);
  REX_STORE_U32(state + kFlags, REX_LOAD_U32(state + kFlags) & ~kDataReadySent);
}
