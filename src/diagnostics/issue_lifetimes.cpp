// Temporary WET #16/#17 observation hooks. No new gameplay workaround.
// Add to WetRecomp's sources and enable wet_issue_diagnostics at startup.
// Existing broadphase_pairs.cpp and swf_image.cpp guards stay installed.
#include "generated/default/wetrecomp_pch.h"
#include "mod/button_icons/button_icons.h"

#include <rex/cvar.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>

REXCVAR_DEFINE_BOOL(wet_issue_diagnostics, false, "Debug",
                   "Observe WET issue 16 pair stages and issue 17 image lifetimes")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REX_EXTERN(__imp__sub_82EF0308);
REX_EXTERN(__imp__sub_82F41AD8);
REX_EXTERN(__imp__sub_832054F0);
REX_EXTERN(__imp__sub_82B983A0);
REX_EXTERN(__imp__sub_82B9EB80);
REX_EXTERN(__imp__sub_82B9EDA8);

namespace {
std::atomic<uint64_t> sequence{0};
uint64_t NextEvent() {
  return sequence.fetch_add(1, std::memory_order_relaxed) + 1;
}
bool Enabled() {
  if (!REXCVAR_GET(wet_issue_diagnostics)) return false;
  static std::atomic<bool> announced{false};
  if (!announced.exchange(true, std::memory_order_relaxed))
    REXLOG_INFO("WET issue diagnostics active: pair producer/normalizer and image lifetimes");
  return true;
}

struct Update {
  uint64_t event = 0;
  uint32_t entity = 0, caller = 0;
  std::array<uint32_t, 8> aabb{};
};
thread_local const Update* current_update = nullptr;
struct UpdateScope {
  const Update* previous = current_update;
  explicit UpdateScope(const Update& update) { current_update = &update; }
  ~UpdateScope() { current_update = previous; }
};

bool ObservePairs(uint8_t* base, const char* stage, uint32_t descriptor,
                  uint32_t broadphase, uint32_t caller) {
  const uint32_t data = REX_LOAD_U32(descriptor);
  const int32_t count = int32_t(REX_LOAD_U32(descriptor + 4));
  const uint32_t capacity = REX_LOAD_U32(descriptor + 8) & 0x3FFFFFFF;
  const uint64_t update = current_update ? current_update->event : 0;
  // Do not turn a damaged size into an unbounded diagnostic memory walk.
  if (count < 0 || uint32_t(count) > capacity || count > 1048576 ||
      (count && (!data || uint64_t(data) + uint64_t(count) * 8 > 0x100000000ull))) {
    REXLOG_ERROR("WET issue16 invalid array: stage {}, update {}, caller {:08X}, "
                 "descriptor {:08X}, data {:08X}, size {}, capacity {}",
                 stage, update, caller, descriptor, data, count, capacity);
    return true;
  }
  for (int32_t i = 0; i < count; ++i) {
    const uint32_t pair = data + uint32_t(i) * 8;
    const uint32_t first = REX_LOAD_U32(pair);
    const uint32_t second = REX_LOAD_U32(pair + 4);
    if (first && second) continue;
    REXLOG_ERROR("WET issue16 null pair: stage {}, update {}, entity {:08X}, "
                 "broadphase {:08X}, caller {:08X}, array {:08X}, "
                 "pair {:08X} ({}/{}), handles {:08X}/{:08X}",
                 stage, update, current_update ? current_update->entity : 0,
                 broadphase, caller, descriptor, pair, i, count, first, second);
    if (current_update) {
      const auto& a = current_update->aabb;
      REXLOG_ERROR("WET issue16 AABB raw: update {}, caller {:08X}, "
                   "{:08X} {:08X} {:08X} {:08X} / {:08X} {:08X} {:08X} {:08X}",
                   update, current_update->caller,
                   a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    }
    return true; // First anomaly per stage is enough to locate its origin.
  }
  return false;
}

struct ImageLife {
  uint64_t generation = 0, detach_begin = 0, detach_end = 0;
  uint32_t owner = 0, last_owner = 0, detach_caller = 0;
};
std::mutex image_mutex;
std::unordered_map<uint32_t, ImageLife> images;
constexpr std::size_t kMaxImages = 65536;
} // namespace

REX_HOOK_RAW(sub_82EF0308) {
  if (!Enabled()) { __imp__sub_82EF0308(ctx, base); return; }
  Update update;
  update.event = NextEvent();
  update.entity = ctx.r3.u32;
  update.caller = ctx.lr;
  // The original returns without inspecting the AABB when entity.world is null.
  if (REX_LOAD_U32(update.entity + 8))
    for (uint32_t i = 0; i < 8; ++i)
      update.aabb[i] = REX_LOAD_U32(ctx.r4.u32 + i * 4);
  UpdateScope scope(update);
  __imp__sub_82EF0308(ctx, base);
}

REX_HOOK_RAW(sub_82F41AD8) {
  if (!Enabled()) { __imp__sub_82F41AD8(ctx, base); return; }
  const uint32_t broadphase = ctx.r3.u32, added = ctx.r7.u32, removed = ctx.r8.u32;
  const uint32_t caller = ctx.lr, input = ctx.r4.u32;
  const int32_t input_count = ctx.r6.s32;
  const uint32_t handle = input_count > 0 ? REX_LOAD_U32(input) : 0;
  const uint32_t node_id = handle ? REX_LOAD_U32(handle) : 0;
  __imp__sub_82F41AD8(ctx, base);
  const bool bad_added = ObservePairs(base, "producer added", added, broadphase, caller);
  const bool bad_removed = ObservePairs(base, "producer removed", removed, broadphase, caller);
  if (bad_added || bad_removed) {
    const uint32_t nodes = REX_LOAD_U32(broadphase + 160);
    const uint32_t size = REX_LOAD_U32(broadphase + 164);
    REXLOG_ERROR("WET issue16 producer input: first handle {:08X}, node id {}, "
                 "input count {}, nodes {:08X}, node count {}",
                 handle, node_id, input_count, nodes, size);
    if (handle && nodes && node_id < size &&
        uint64_t(nodes) + uint64_t(node_id) * 16 + 16 <= 0x100000000ull) {
      const uint32_t node = nodes + node_id * 16;
      REXLOG_ERROR("WET issue16 updated node {:08X}: raw coordinates "
                   "{:08X} {:08X} {:08X}, stored handle {:08X}", node,
                   REX_LOAD_U32(node), REX_LOAD_U32(node + 4),
                   REX_LOAD_U32(node + 8), REX_LOAD_U32(node + 12));
    }
  }
}

REX_HOOK_RAW(sub_832054F0) {
  if (!Enabled()) { __imp__sub_832054F0(ctx, base); return; }
  const uint32_t added = ctx.r3.u32, removed = ctx.r4.u32, caller = ctx.lr;
  __imp__sub_832054F0(ctx, base);
  ObservePairs(base, "normalized added", added, 0, caller);
  ObservePairs(base, "normalized removed", removed, 0, caller);
}

REX_HOOK_RAW(sub_82B983A0) {
  if (!Enabled()) { __imp__sub_82B983A0(ctx, base); return; }
  const uint32_t image = ctx.r3.u32;
  __imp__sub_82B983A0(ctx, base);
  const uint64_t event = NextEvent();
  bool full = false;
  {
    std::lock_guard lock(image_mutex);
    if (images.size() < kMaxImages || images.contains(image))
      images[image] = ImageLife{event};
    else
      full = true;
  }
  if (full)
    REXLOG_WARN("WET issue17 lifetime table full: image {:08X} not tracked", image);
}

// The stream image loader (82B9AC80) is hooked by mod/button_icons, which passes on the
// stream and the image it returned.
static void OnStreamImageLoaded(uint8_t* base, uint32_t stream, uint32_t image) {
  if (!Enabled() || !image) return;
  // Successful loads append image+60 to the resource at stream+16, head +20.
  const uint32_t owner = REX_LOAD_U32(stream + 16);
  std::lock_guard lock(image_mutex);
  if (auto it = images.find(image); it != images.end()) {
    it->second.owner = owner;
    it->second.last_owner = owner;
    it->second.detach_begin = it->second.detach_end = 0;
  }
}
[[maybe_unused]] static const bool observing_loads =
    (wet::button_icons::SetImageLoadedObserver(OnStreamImageLoaded), true);

REX_HOOK_RAW(sub_82B9EB80) {
  if (!Enabled()) { __imp__sub_82B9EB80(ctx, base); return; }
  const uint32_t owner = ctx.r3.u32, caller = ctx.lr;
  const uint64_t begin = NextEvent();
  std::size_t count = 0;
  {
    std::lock_guard lock(image_mutex);
    for (auto& [image, life] : images) {
      if (life.owner != owner) continue;
      life.detach_begin = begin;
      life.detach_caller = caller;
      ++count;
    }
  }
  if (count)
    REXLOG_INFO("WET issue17 owner detach begin: event {}, owner {:08X}, "
                "caller {:08X}, tracked images {}", begin, owner, caller, count);
  __imp__sub_82B9EB80(ctx, base);
  const uint64_t end = NextEvent();
  {
    std::lock_guard lock(image_mutex);
    for (auto& [image, life] : images) {
      if (life.detach_begin != begin) continue;
      life.detach_end = end;
      life.owner = 0;
    }
  }
  if (count)
    REXLOG_INFO("WET issue17 owner detach end: event {}, begin {}, owner {:08X}",
                end, begin, owner);
}

REX_HOOK_RAW(sub_82B9EDA8) {
  if (!Enabled()) { __imp__sub_82B9EDA8(ctx, base); return; }
  const uint32_t image = ctx.r3.u32, flags = ctx.r4.u32, caller = ctx.lr;
  const uint32_t next = REX_LOAD_U32(image + 60), prev = REX_LOAD_U32(image + 64);
  ImageLife life;
  {
    std::lock_guard lock(image_mutex);
    if (auto it = images.find(image); it != images.end()) life = it->second;
  }
  if (!next || !prev || life.detach_begin)
    REXLOG_WARN("WET issue17 image destruction: event {}, image {:08X}, generation {}, "
                "caller {:08X}, flags {:08X}, next {:08X}, prev {:08X}, "
                "owner {:08X}, last owner {:08X}, detach begin {}, end {}, "
                "detach caller {:08X}", NextEvent(), image, life.generation,
                caller, flags, next, prev, life.owner, life.last_owner,
                life.detach_begin, life.detach_end, life.detach_caller);
  __imp__sub_82B9EDA8(ctx, base);
  std::lock_guard lock(image_mutex);
  if (auto it = images.find(image); it != images.end() &&
      it->second.generation == life.generation)
    images.erase(it);
}
