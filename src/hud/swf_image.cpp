// hud::SwfImage::~SwfImage (82B98BC0), issue #17.
//
// The image embeds a GfxTextureClient at +56 with a list node at +60.
// Its constructor (82B983A0) leaves that node detached (next = prev = 0).
// Resource cleanup (82B9EB80) also detaches every client without destroying
// the images. Scaleform can release the last image reference afterwards.
// The retail image destructor unlinks unconditionally, unlike the checked
// node destructor (82D322C0), and writes through a null prev in that state.
// Only skip that already-completed unlink; retain the rest of destruction,
// including clearing the borrowed pixels before the GImage base destructor.
#include "generated/default/wetrecomp_pch.h"

#include <cstdint>

REX_EXTERN(sub_82D322C0);
REX_EXTERN(sub_82D79E20);

REX_HOOK_RAW(sub_82B98BC0)
{
  const uint64_t image = ctx.r3.u64;
  const uint32_t address = uint32_t(image);
  const uint32_t caller = ctx.lr;

  // Match the original 96-byte guest frame and saved return address. The
  // remaining guest destructors must run with their usual stack and LR.
  REX_STORE_U32(ctx.r1.u32 - 8, caller);
  const uint32_t previous_stack = ctx.r1.u32;
  ctx.r1.u32 -= 96;
  REX_STORE_U32(ctx.r1.u32, previous_stack);

  REX_STORE_U32(address, 0x823105C0);      // SwfImage / GImage vtable.
  REX_STORE_U32(address + 56, 0x823105B4); // SwfImage / GfxTextureClient vtable.

  const uint32_t previous = REX_LOAD_U32(address + 64);
  const uint32_t next = REX_LOAD_U32(address + 60);
  REX_STORE_U32(address + 60, 0);
  REX_STORE_U32(address + 64, 0);
  if (previous != 0 || next != 0)
  {
    // A one-sided null is inconsistent, not a detached node. Preserve the
    // original failure for that case, with enough context to distinguish it
    // from the legitimate resource-unloaded state fixed here.
    if (previous == 0 || next == 0)
      REXLOG_ERROR("WET HUD: inconsistent SwfImage client links: image {:08X}, "
                   "next {:08X}, prev {:08X}, caller {:08X}",
                   address, next, previous, caller);
    REX_STORE_U32(previous, next);
    REX_STORE_U32(next + 4, previous);
  }
  else
  {
    REXLOG_DEBUG("WET HUD: destroying detached SwfImage {:08X} (caller {:08X})",
                 address, caller);
  }

  // The pixels belong to the texture resource, so GImage must not free them.
  // Its owned storage and reference-count bookkeeping still need cleanup.
  REX_STORE_U32(address + 32, 0);
  REX_STORE_U32(address + 56, 0x8230FF18); // GfxTextureClient base vtable.
  ctx.r3.u64 = image + 60;
  ctx.r4.s64 = int32_t(0x8230FF18u);
  ctx.r5.u64 = next;
  ctx.r6.u64 = previous;
  ctx.lr = 0x82B98C24;
  sub_82D322C0(ctx, base);

  ctx.r3.u64 = image;
  ctx.lr = 0x82B98C2C;
  sub_82D79E20(ctx, base);

  ctx.r1.s64 += 96;
  ctx.lr = REX_LOAD_U32(ctx.r1.u32 - 8);
}
