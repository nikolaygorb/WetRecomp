#include "movie.h"
#include "generated/default/wetrecomp_pch.h"

#include <rex/cvar.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <unordered_map>

REXCVAR_DEFINE_BOOL(wet_dev_pc_settings, true, "Debug", "Enable WET PC Settings and Exit Game menu integration");

REX_EXTERN(__imp__sub_82DEE598);
REX_EXTERN(__imp__sub_82B96AC0);
REX_EXTERN(__imp__sub_82B96B10);
REX_EXTERN(__imp__sub_82B96B50);
REX_EXTERN(__imp__sub_82B9C050);
REX_EXTERN(__imp__sub_82B9C060);
REX_EXTERN(__imp__sub_82B9BF88);

namespace
{
  constexpr uint32_t kResourceFileVtable = 0x823103BC;
  constexpr uint32_t kPosition = 24;
  std::mutex movies_mutex;
  std::unordered_map<uint32_t, std::vector<uint8_t>> movies;

  bool Readable(uint32_t address, uint32_t length)
  {
    return address && rex::system::kernel_memory()->QueryRangeAccess(address, length) !=
                          rex::memory::PageAccess::kNoAccess;
  }
}

void wet::menu::ClearMovieOverrides()
{
  std::lock_guard lock(movies_mutex);
  movies.clear();
}

REX_HOOK_RAW(sub_82DEE598)
{
  const auto file = ctx.r4.u32;
  bool inserted = false;
  if (REXCVAR_GET(wet_dev_pc_settings) && Readable(file, kPosition + 8) &&
      REX_LOAD_U32(file) == kResourceFileVtable &&
      REX_LOAD_U64(file + kPosition) == 0)
  {
    const auto resource = REX_LOAD_U32(file + 16);
    if (Readable(resource, 24))
    {
      const auto data = REX_LOAD_U32(resource + 16);
      const auto length = REX_LOAD_U32(resource + 20);
      if (length <= wet::menu::kMaxMovieSize && Readable(data, length))
      {
        auto movie = wet::menu::PatchOptionsMovie({REX_RAW_ADDR(data), length});
        if (!movie.empty())
        {
          std::lock_guard lock(movies_mutex);
          inserted = movies.try_emplace(file, std::move(movie)).second;
        }
      }
    }
  }
  __imp__sub_82DEE598(ctx, base);
  if (inserted && !ctx.r3.u32)
  {
    std::lock_guard lock(movies_mutex);
    movies.erase(file);
  }
  else if (inserted)
    REXLOG_DEBUG("WET PC Settings: patched Options movie");
}

REX_HOOK_RAW(sub_82B96AC0)
{
  const auto file = ctx.r3.u32;
  {
    std::lock_guard lock(movies_mutex);
    if (const auto movie = movies.find(file); movie != movies.end())
    {
      const auto position = std::min<uint64_t>(REX_LOAD_U64(file + kPosition), movie->second.size());
      const auto length = std::min<uint64_t>(std::max(ctx.r5.s32, 0), movie->second.size() - position);
      const auto destination = ctx.r4.u32;
      if (!length || !destination ||
          rex::system::kernel_memory()->QueryRangeAccess(destination, uint32_t(length)) !=
              rex::memory::PageAccess::kReadWrite)
      {
        ctx.r3.u64 = 0;
        return;
      }
      std::memcpy(REX_RAW_ADDR(destination), movie->second.data() + position, size_t(length));
      REX_STORE_U64(file + kPosition, position + length);
      ctx.r3.u64 = length;
      return;
    }
  }
  __imp__sub_82B96AC0(ctx, base);
}

REX_HOOK_RAW(sub_82B96B10)
{
  const auto file = ctx.r3.u32;
  {
    std::lock_guard lock(movies_mutex);
    if (const auto movie = movies.find(file); movie != movies.end())
    {
      const auto position = std::min<uint64_t>(REX_LOAD_U64(file + kPosition), movie->second.size());
      const auto skipped = std::min<uint64_t>(std::max(ctx.r4.s32, 0), movie->second.size() - position);
      REX_STORE_U64(file + kPosition, position + skipped);
      ctx.r3.u64 = skipped;
      return;
    }
  }
  __imp__sub_82B96B10(ctx, base);
}

REX_HOOK_RAW(sub_82B96B50)
{
  const auto file = ctx.r3.u32;
  {
    std::lock_guard lock(movies_mutex);
    if (const auto movie = movies.find(file); movie != movies.end())
    {
      uint64_t origin = 0;
      if (ctx.r5.u32 == 1)
        origin = REX_LOAD_U64(file + kPosition);
      else if (ctx.r5.u32 == 2)
        origin = movie->second.size();
      const auto position = std::min<uint64_t>(origin + ctx.r4.u64, movie->second.size());
      REX_STORE_U64(file + kPosition, position);
      ctx.r3.u64 = position;
      return;
    }
  }
  __imp__sub_82B96B50(ctx, base);
}

REX_HOOK_RAW(sub_82B9C050)
{
  {
    std::lock_guard lock(movies_mutex);
    if (const auto movie = movies.find(ctx.r3.u32); movie != movies.end())
    {
      ctx.r3.u64 = movie->second.size();
      return;
    }
  }
  __imp__sub_82B9C050(ctx, base);
}

REX_HOOK_RAW(sub_82B9C060)
{
  {
    std::lock_guard lock(movies_mutex);
    if (const auto movie = movies.find(ctx.r3.u32); movie != movies.end())
    {
      ctx.r3.u64 = movie->second.size() - REX_LOAD_U64(ctx.r3.u32 + kPosition);
      return;
    }
  }
  __imp__sub_82B9C060(ctx, base);
}

REX_HOOK_RAW(sub_82B9BF88)
{
  {
    std::lock_guard lock(movies_mutex);
    movies.erase(ctx.r3.u32);
  }
  __imp__sub_82B9BF88(ctx, base);
}
