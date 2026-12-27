#include "generated/default/wetrecomp_pch.h"
#include "comparison.h"

REX_EXTERN(__imp__sub_8294FE10);
REX_EXTERN(sub_82B23EA0);

namespace
{
  // crc32("graphicstylepause"), pushed by the game's pausemenu.lua. The looks of rage, near death
  // and slow motion are a part of the gameplay picture and stay.
  constexpr uint32_t kPauseLook = 0xFD70352E;

  // The manager keeps a std::map of name hash -> EffectNode; a node owns a full-screen plane.
  uint32_t FindPauseLookPlane(uint8_t *base, uint32_t manager)
  {
    auto entry = REX_LOAD_U32(REX_LOAD_U32(manager + 12) + 4);
    while (!REX_LOAD_U8(entry + 21))
    {
      const auto hash = REX_LOAD_U32(entry + 12);
      if (hash == kPauseLook) return REX_LOAD_U32(REX_LOAD_U32(entry + 16) + 20);
      entry = REX_LOAD_U32(entry + (hash < kPauseLook ? 8 : 0));
    }
    return 0;
  }

  void SetVisible(PPCContext ctx, uint8_t *base, uint32_t object, bool visible)
  {
    ctx.r3.u64 = object;
    ctx.r4.u64 = visible;
    sub_82B23EA0(ctx, base);
  }
}

REX_HOOK_RAW(sub_8294FE10) // wetVisualFX::VisualFXManager's update, on every frame with 3D.
{
  static bool hidden = false;
  if (const bool hide = wet::settings::comparison::Active(); hide != hidden)
  {
    hidden = hide;
    // Popping the look instead would leave the pause menu without it afterwards.
    if (const auto plane = FindPauseLookPlane(base, ctx.r3.u32)) SetVisible(ctx, base, plane, !hide);
  }
  __imp__sub_8294FE10(ctx, base);
}
