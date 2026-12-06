// WET's hkpTypedBroadPhaseDispatcher: addPairs (832053C8), removePairs (83205480).
// Issue #16 passes a pair with a null second handle to addPairs, which reads
// handle + 5 before calling the collision filter. An incomplete pair cannot
// describe a collision. Ignore that entry, including on the removal path,
// while retaining the guest filter, listeners, pair addresses and call order.
#include "generated/default/wetrecomp_pch.h"

#include <atomic>
#include <cstdint>

namespace
{
  void ReportIncompletePair(const char *phase, uint32_t caller, uint32_t dispatcher,
                            uint32_t pair, int32_t index, int32_t count,
                            uint32_t first, uint32_t second)
  {
    static std::atomic<uint64_t> occurrences{0};
    const uint64_t occurrence = occurrences.fetch_add(1, std::memory_order_relaxed) + 1;
    // Keep diagnostics useful even if a damaged scene produces these every frame.
    if (occurrence <= 8 || (occurrence & (occurrence - 1)) == 0)
      REXLOG_WARN("WET physics: ignored incomplete broadphase pair during {}: "
                  "caller {:08X}, dispatcher {:08X}, pair {:08X} ({}/{}), "
                  "handles {:08X}/{:08X}, occurrence {}",
                  phase, caller, dispatcher, pair, index, count, first, second, occurrence);
  }

  void DispatchPairs(PPCContext &ctx, uint8_t *base, bool adding)
  {
    const uint32_t caller = ctx.lr;
    const uint32_t dispatcher = ctx.r3.u32;
    const uint64_t pairs = ctx.r4.u64;
    const int32_t count = ctx.r5.s32;
    const uint64_t filter = ctx.r6.u64;

    // Use the original guest frames, including addPairs' hkBool return slot at
    // r1 + 80. The callbacks are guest code and may use their caller's stack.
    rex::ppc::stack_guard stack(ctx);
    const uint32_t previous_stack = ctx.r1.u32;
    ctx.r1.u32 -= adding ? 128 : 112;
    REX_STORE_U32(ctx.r1.u32, previous_stack);
    ctx.lr = adding ? 0x832053D0 : 0x83205488;

    for (int32_t index = 0; index < count; ++index)
    {
      const uint64_t pair_value = pairs + uint64_t(index) * 8;
      const uint32_t pair = uint32_t(pair_value);
      uint32_t first = REX_LOAD_U32(pair);
      uint32_t second = REX_LOAD_U32(pair + 4);
      if (first == 0 || second == 0)
      {
        ReportIncompletePair(adding ? "add" : "remove", caller, dispatcher,
                             pair, index, count, first, second);
        continue;
      }

      if (adding)
      {
        // Signed offsets in the typed handles recover the owning collidables.
        const int8_t first_offset = int8_t(REX_LOAD_U8(first + 5));
        const int8_t second_offset = int8_t(REX_LOAD_U8(second + 5));
        const uint32_t filter_vtable = REX_LOAD_U32(uint32_t(filter));
        const uint32_t filter_function = REX_LOAD_U32(filter_vtable + 4);
        ctx.r3.s64 = ctx.r1.s64 + 80;
        ctx.r4.u64 = filter;
        ctx.r5.u64 = uint64_t(int64_t(first_offset)) + first;
        ctx.r6.u64 = uint64_t(int64_t(second_offset)) + second;
        ctx.lr = 0x83205420;
        REX_CALL_INDIRECT_FUNC(filter_function);
        // hkBool is returned indirectly; r3 may name a different return slot.
        if (REX_LOAD_U8(ctx.r3.u32) == 0)
          continue;

        // The original reloads the pair after the filter callback. Retain that
        // behavior: neither the pointers nor their type bytes can be cached
        // across guest code. Check again if the callback invalidated a handle.
        first = REX_LOAD_U32(pair);
        second = REX_LOAD_U32(pair + 4);
        if (first == 0 || second == 0)
        {
          ReportIncompletePair("after filter", caller, dispatcher,
                               pair, index, count, first, second);
          continue;
        }
      }

      const int32_t first_type = int8_t(REX_LOAD_U8(first + 4));
      const int32_t second_type = int8_t(REX_LOAD_U8(second + 4));
      const uint32_t slot = uint32_t(first_type * 8 + second_type) * 4;
      const uint32_t listener = REX_LOAD_U32(dispatcher + slot);
      const uint32_t listener_vtable = REX_LOAD_U32(listener);
      const uint32_t listener_function = REX_LOAD_U32(listener_vtable + (adding ? 4 : 8));
      ctx.r3.u64 = listener;
      ctx.r4.u64 = pair_value;
      ctx.lr = adding ? 0x83205468 : 0x832054D8;
      REX_CALL_INDIRECT_FUNC(listener_function);
    }
  }
} // namespace

REX_HOOK_RAW(sub_832053C8)
{
  DispatchPairs(ctx, base, true);
}

REX_HOOK_RAW(sub_83205480)
{
  DispatchPairs(ctx, base, false);
}
