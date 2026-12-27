#include "generated/default/wetrecomp_pch.h"
#include "menu/exit_game.h"
#include "pointer.h"
#include "settings/availability.h"
#include "settings/compare/comparison.h"
#include "settings/input/capture.h"
#include "settings/session.h"

#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <charconv>
#include <cstring>
#include <string_view>

REX_EXTERN(__imp__sub_82DCEE20);
REX_EXTERN(sub_82D95C08);
REX_EXTERN(sub_82E6DAF8);
REX_EXTERN(sub_82E6D1B0);

namespace
{
  constexpr uint8_t kAsBoolean = 2;
  constexpr uint8_t kAsString = 4;
  thread_local wet::settings::Session session;
  thread_local std::optional<size_t> binding;
  thread_local bool append_binding;

  std::string_view Argument(PPCContext &ctx, uint8_t *base, uint32_t call, uint32_t index)
  {
    PPCContext argument = ctx;
    argument.r3.u64 = call;
    argument.r4.u64 = index;
    sub_82E6DAF8(argument, base);
    const auto value = argument.r3.u32;
    if (!value || REX_LOAD_U8(value) != kAsString)
      return {};
    const auto node = REX_LOAD_U32(value + 4);
    const auto text = node ? REX_LOAD_U32(node) : 0;
    const auto length = node ? REX_LOAD_U32(node + 20) : 0;
    if (!text || length > 128 ||
        rex::system::kernel_memory()->QueryRangeAccess(text, length) == rex::memory::PageAccess::kNoAccess)
      return {};
    return REX_LOAD_STRING(text, length);
  }

  void StringResult(PPCContext &ctx, uint8_t *base, uint32_t call, uint32_t result, const std::string &text)
  {
    if (text.size() >= UINT32_MAX)
      return;

    constexpr uint32_t kStackBufferSize = 1024;
    constexpr uint32_t kStackPadding = 256;
    constexpr uint32_t kStackReserve = kStackPadding + kStackBufferSize;
    const uint32_t size = uint32_t(text.size()) + 1;
    auto *memory = rex::system::kernel_memory();
    struct HeapBuffer
    {
      rex::memory::Memory *memory;
      uint32_t address = 0;
      ~HeapBuffer() { if (address) memory->SystemHeapFree(address); }
    } scratch{memory};

    PPCContext guest = ctx;
    uint32_t address;
    const uint32_t stack = guest.r1.u32 - kStackReserve;
    if (size <= kStackBufferSize && guest.r1.u32 >= kStackReserve &&
        memory->QueryRangeAccess(stack, kStackReserve) == rex::memory::PageAccess::kReadWrite)
    {
      guest.r1.u64 -= kStackReserve;
      address = stack + kStackPadding;
    }
    else
    {
      // Scaleform interns a copy. The temporary only has to live through the call.
      address = scratch.address = memory->SystemHeapAlloc(size);
      if (!address)
        return;
    }
    std::memcpy(REX_RAW_ADDR(address), text.c_str(), size);
    guest.r3.u64 = result + 4;
    guest.r4.u64 = REX_LOAD_U32(call + 24);
    guest.r5.u64 = address;
    sub_82D95C08(guest, base);
    REX_STORE_U8(result, kAsString);
  }

  std::optional<size_t> Index(std::string_view text)
  {
    if (text.empty()) return std::nullopt;
    size_t index = 0;
    const auto right = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), right, index);
    return parsed.ec == std::errc{} && parsed.ptr == right ? std::optional(index) : std::nullopt;
  }

  bool BindingCommand(PPCContext &ctx, uint8_t *base, uint32_t call, uint32_t count, std::string_view command)
  {
    namespace input = wet::settings::input;
    if (command == "binding_cancel")
    {
      input::Cancel();
      binding.reset();
      return true;
    }
    if (command == "binding_poll")
    {
      if (auto result = input::Take(); result && binding)
      {
        if (result->key) session.SetBinding(*binding, *result->key, append_binding);
        binding.reset();
        return true;
      }
      return false;
    }
    const auto index = count >= 3 ? Index(Argument(ctx, base, call, 2)) : std::nullopt;
    if (!index || !session.CanEditBinding(*index)) return false;
    if (command == "binding_clear") return session.SetBinding(*index, "", false);
    if (command != "binding_begin" || count != 4 || !input::Begin()) return false;
    binding = index;
    append_binding = Argument(ctx, base, call, 3) == "add";
    return true;
  }

  void Dispatch(PPCContext &ctx, uint8_t *base, uint32_t call, uint32_t count)
  {
    const auto command = Argument(ctx, base, call, 1);
    const auto result = REX_LOAD_U32(call + 4);
    if (!result)
      return;
    PPCContext release = ctx;
    release.r3.u64 = result;
    sub_82E6D1B0(release, base);
    REX_STORE_U8(result, kAsBoolean);
    REX_STORE_U8(result + 4, false);

    if (command == "available") REX_STORE_U8(result + 4, wet::settings::Available());
    else if (command == "pointer" && count == 3)
    {
      const auto events = wet::menu::PollPointer(Argument(ctx, base, call, 2));
      if (!events.empty()) StringResult(ctx, base, call, result, events);
    }
    else if (command == "pointer_release" && count == 3)
      wet::menu::ReleasePointer(Argument(ctx, base, call, 2));
    else if (command == "exit") REX_STORE_U8(result + 4, wet::menu::RequestExit());
    else if (command == "open") REX_STORE_U8(result + 4, session.Open());
    else if (command == "dirty") REX_STORE_U8(result + 4, session.Dirty());
    else if (command == "apply") REX_STORE_U8(result + 4, session.Apply());
    else if (command == "discard") { session.Discard(); REX_STORE_U8(result + 4, true); }
    else if (command == "compare") REX_STORE_U8(result + 4, wet::settings::comparison::Open(session));
    else if (command == "compare_poll") REX_STORE_U8(result + 4, wet::settings::comparison::Finish(session));
    else if (command == "status") StringResult(ctx, base, call, result, session.Status());
    else if (command == "page" && count == 3)
      StringResult(ctx, base, call, result, session.Page(Argument(ctx, base, call, 2)));
    else if (command.starts_with("binding_"))
      REX_STORE_U8(result + 4, BindingCommand(ctx, base, call, count, command));
    else if (command == "move" && count == 5)
    {
      const auto page = Argument(ctx, base, call, 2);
      if (const auto index = Index(Argument(ctx, base, call, 3)))
      {
        session.Move(page, *index, Argument(ctx, base, call, 4) == "-1" ? -1 : 1);
        REX_STORE_U8(result + 4, true);
      }
    }
  }
}

REX_HOOK_RAW(sub_82DCEE20)
{
  const auto call = ctx.r3.u32;
  const auto count = call ? REX_LOAD_U32(call + 28) : 0;
  if (count >= 2 && count <= 5 && Argument(ctx, base, call, 0) == "WetPcSettings")
  {
    Dispatch(ctx, base, call, count);
    return;
  }
  __imp__sub_82DCEE20(ctx, base);
}
