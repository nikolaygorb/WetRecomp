#include "engine.h"
#include "device_layout.h"
#include "scene_probe.h"
#include "../aspect_ratio.h"
#include "../../settings/compare/comparison.h"

#include <array>
#include <rex/graphics/title_shader.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>

REX_EXTERN(__imp__sub_8305D9F0);
REX_EXTERN(__imp__sub_8305DDE0);
REX_EXTERN(__imp__sub_8305D3F0);
REX_EXTERN(__imp__sub_8305D950);
REX_EXTERN(__imp__sub_8305CF58);
REX_EXTERN(__imp__sub_8305D438);
REX_EXTERN(__imp__sub_8305CF48);
REX_EXTERN(__imp__sub_830587F8);
REX_EXTERN(__imp__sub_830585D0);
REX_EXTERN(__imp__sub_83058700);
REX_EXTERN(__imp__sub_83056AD0);
REX_EXTERN(__imp__sub_82ADE3E8);
REX_EXTERN(__imp__sub_82AE1E30);
REX_EXTERN(__imp__sub_82CADBD0);
REX_EXTERN(__imp__sub_82CB5A20);
REX_EXTERN(__imp__sub_82CB4DD8);
REX_EXTERN(__imp__sub_8306A738);
REX_EXTERN(__imp__sub_830671B0);

namespace scene = wet::engine::scene;

namespace
{
  // An UP wrapper calls BeginVertices internally. Annotate the completed draw
  // once, after its inline data has been committed. Preserve nested contexts:
  // one host thread may execute more than one guest fiber.
  thread_local const PPCContext *draw_wrapper = nullptr;

  struct Prologue
  {
    uint32_t address;
    std::array<uint32_t, 3> words;
  };
  // The hooked functions' first PPC words in WET's image (fingerprint 36EF7CC67165A011).
  constexpr Prologue kPrologues[] = {
      {0x8305D9F0u, {0x7D8802A6u, 0x4815D241u, 0x9421FF60u}}, // DrawVertices
      {0x8305DDE0u, {0x7D8802A6u, 0x4815CE39u, 0x9421FF30u}}, // DrawIndexedVertices
      {0x8305D3F0u, {0x7D8802A6u, 0x4815D855u, 0x9421FF80u}}, // DrawVerticesUP
      {0x8305D950u, {0x7D8802A6u, 0x4815D2E5u, 0x9421FF50u}}, // DrawIndexedVerticesUP
      {0x8305CF58u, {0x7D8802A6u, 0x4815DCD5u, 0x9421FF50u}}, // BeginVertices
      {0x8305D438u, {0x7D8802A6u, 0x4815D7D9u, 0x9421FF20u}}, // BeginIndexedVertices
      {0x8305CF48u, {0x81633484u, 0x91630030u, 0x4E800020u}}, // EndVertices
      {0x830587F8u, {0x7D8802A6u, 0x48162449u, 0x9421FF80u}}, // CreateVertexShader
      {0x830585D0u, {0x7D8802A6u, 0x48162675u, 0x9421FF80u}}, // CreatePixelShader
      {0x83058700u, {0x7D8802A6u, 0x48162535u, 0x9421FF60u}}, // InitializeVertexShader
      {0x83056AD0u, {0x39600000u, 0x39400007u, 0xF9630000u}}, // InitializePixelShader
      {0x82ADE3E8u, {0x7D8802A6u, 0x9181FFF8u, 0xFBE1FFF0u}}, // GUI render-thread callback
      {0x82AE1E30u, {0x7D8802A6u, 0x486D8E19u, 0x9421FF90u}}, // GUIRenderer::Render
      {0x82CADBD0u, {0x7D8802A6u, 0x9181FFF8u, 0xFBC1FFE8u}}, // GraphicsCamera_BeginOnRenderThread
      {0x82CB5A20u, {0x7D8802A6u, 0x9181FFF8u, 0xFBC1FFE8u}}, // GraphicsCamera_EndOnRenderThread
      {0x82CB4DD8u, {0x7D8802A6u, 0x48505E59u, 0xDBE1FFA8u}}, // AA/DoF post chain
      {0x8306A738u, {0x7D8802A6u, 0x481504D5u, 0xDBE1FF60u}}, // D3D Resolve
      {0x830671B0u, {0x7D8802A6u, 0x48153A71u, 0x9421FE20u}}, // D3D Swap
  };
} // namespace

namespace wet::engine
{
  bool HookProloguesMatch(rex::memory::Memory &memory)
  {
    for (const auto &prologue : kPrologues)
    {
      if (memory.QueryRangeAccess(prologue.address, 12) == rex::memory::PageAccess::kNoAccess)
      {
        REXLOG_ERROR("WET engine: hook {:08X} is not mapped; scene producer disabled",
                     prologue.address);
        return false;
      }
      const auto *bytes = memory.TranslateVirtual<uint8_t *>(prologue.address);
      for (size_t i = 0; i < prologue.words.size(); ++i)
        if (Be32(bytes + i * 4) != prologue.words[i])
        {
          REXLOG_ERROR("WET engine: hook {:08X} signature mismatch; scene producer disabled",
                       prologue.address);
          return false;
        }
    }
    return true;
  }
} // namespace wet::engine

#define WET_SCENE_DRAW(symbol, vertices)                                                           \
  REX_HOOK_RAW(symbol)                                                                             \
  {                                                                                                \
    const uint32_t device = ctx.r3.u32;                                                            \
    const auto *outer = draw_wrapper;                                                              \
    const bool active = scene::Active() && outer != &ctx;                                          \
    draw_wrapper = &ctx;                                                                           \
    if (outer != &ctx)                                                                             \
      wet::aspect::BeforeDraw(base, device, vertices);                                             \
    if (active)                                                                                    \
      scene::BeforeDraw(&ctx, device);                                                             \
    __imp__##symbol(ctx, base);                                                                    \
    if (active)                                                                                    \
      scene::AfterDraw(&ctx, device);                                                              \
    draw_wrapper = outer;                                                                          \
  }
WET_SCENE_DRAW(sub_8305D9F0, {}) // DrawVertices.
WET_SCENE_DRAW(sub_8305DDE0, {}) // DrawIndexedVertices.
// DrawVerticesUP(device, type, count, data, stride): copies data and commits the cursor.
WET_SCENE_DRAW(sub_8305D3F0, (wet::aspect::Vertices{ctx.r6.u32, 0, ctx.r5.u32, ctx.r7.u32}))
// DrawIndexedVerticesUP(device, type, min_index, vertex_count, index_count, indices, format,
// data), the stride the 9th argument in the caller's frame.
WET_SCENE_DRAW(sub_8305D950, (wet::aspect::Vertices{ctx.r10.u32, ctx.r5.u32, ctx.r6.u32,
                                                     wet::engine::Be32(base + ctx.r1.u32 + 84)}))
#undef WET_SCENE_DRAW

#define WET_SCENE_BEGIN(symbol)                                                                    \
  REX_HOOK_RAW(symbol)                                                                             \
  {                                                                                                \
    if (draw_wrapper != &ctx)                                                                      \
      wet::aspect::BeforeDraw(base, ctx.r3.u32);                                                   \
    if (scene::Active() && draw_wrapper != &ctx)                                                   \
      scene::BeforeDraw(&ctx, ctx.r3.u32);                                                         \
    __imp__##symbol(ctx, base);                                                                    \
  }
WET_SCENE_BEGIN(sub_8305CF58) // BeginVertices.
WET_SCENE_BEGIN(sub_8305D438) // BeginIndexedVertices.
#undef WET_SCENE_BEGIN

REX_HOOK_RAW(sub_8305CF48) // EndVertices / EndIndexedVertices.
{
  const uint32_t device = ctx.r3.u32;
  __imp__sub_8305CF48(ctx, base);
  if (scene::Active() && draw_wrapper != &ctx)
    scene::AfterDraw(&ctx, device);
}

#define WET_CREATE_SHADER(symbol, pixel)                                                           \
  REX_HOOK_RAW(symbol)                                                                             \
  {                                                                                                \
    const uint32_t caller = uint32_t(ctx.lr);                                                      \
    __imp__##symbol(ctx, base);                                                                    \
    wet::aspect::OnCreateShader(pixel, ctx.r3.u32, caller);                                        \
    if (scene::Enabled())                                                                          \
      scene::OnCreateShader(pixel, ctx.r3.u32, caller);                                            \
  }
WET_CREATE_SHADER(sub_830587F8, false)
WET_CREATE_SHADER(sub_830585D0, true)
#undef WET_CREATE_SHADER

// WET loads most shaders with InitializeShader, bypassing CreateShader. Track
// those objects too: a freed Scaleform shader's address may be reused by a
// scene shader. These hooks do not modify shaders or device state.
#define WET_INITIALIZE_SHADER(symbol, pixel)                                                       \
  REX_HOOK_RAW(symbol)                                                                             \
  {                                                                                                \
    const uint32_t object = ctx.r3.u32, caller = uint32_t(ctx.lr);                                 \
    rex::graphics::title::OnShaderInitialized(pixel, object, ctx.r4.u32);                          \
    __imp__##symbol(ctx, base);                                                                    \
    wet::aspect::OnCreateShader(pixel, object, caller);                                            \
    if (scene::Enabled())                                                                          \
      scene::OnCreateShader(pixel, object, caller);                                                \
  }
WET_INITIALIZE_SHADER(sub_83058700, false)
WET_INITIALIZE_SHADER(sub_83056AD0, true)
#undef WET_INITIALIZE_SHADER

// gameHud::GUIRenderer's vtable is 822F82B0 (Render = 82AE1E30).
// Its widget dispatcher 82ADF338 enqueues this render-thread callback. Scope
// actual GUI execution, not its game-thread enqueue or shared 2D shaders.
REX_HOOK_RAW(sub_82ADE3E8)
{
  const bool gui = scene::OnGuiBegin(&ctx);
  __imp__sub_82ADE3E8(ctx, base);
  if (gui)
    scene::OnGuiEnd(&ctx);
}

// Skipped as a whole, as the game does for a view without GUI. The callback above can't be:
// it reads its arguments off the render command stream.
REX_HOOK_RAW(sub_82AE1E30)
{
  if (!wet::settings::comparison::Active())
    __imp__sub_82AE1E30(ctx, base);
}

REX_HOOK_RAW(sub_82CADBD0) // GraphicsCamera_BeginOnRenderThread (camera, clear).
{
  const uint32_t camera = ctx.r3.u32;
  __imp__sub_82CADBD0(ctx, base);
  scene::OnCameraBegin(&ctx, camera);
}
REX_HOOK_RAW(sub_82CB5A20) // GraphicsCamera_EndOnRenderThread.
{
  __imp__sub_82CB5A20(ctx, base);
  scene::OnCameraEnd(&ctx);
}

// The camera's final AA/DoF chain. BeforePost checks that this is the render
// job that drew the verified main camera, not an enqueue call.
REX_HOOK_RAW(sub_82CB4DD8)
{
  if (scene::Active())
    scene::BeforePost(&ctx);
  __imp__sub_82CB4DD8(ctx, base);
}

REX_HOOK_RAW(sub_8306A738) // D3D Resolve(device, flags, ...).
{
  const uint32_t device = ctx.r3.u32;
  if (scene::Active())
    scene::BeforeResolve(&ctx, device, ctx.r4.u32);
  __imp__sub_8306A738(ctx, base);
  if (scene::Active())
    scene::AfterResolve(device);
}

REX_HOOK_RAW(sub_830671B0) // D3D Swap.
{
  const uint32_t device = ctx.r3.u32;
  if (scene::Active())
    scene::BeforeSwap(device);
  wet::aspect::BeforeSwap();
  __imp__sub_830671B0(ctx, base);
  wet::settings::comparison::OnSwap();
  if (scene::Enabled())
    scene::OnSwap(device);
}
