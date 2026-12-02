#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>

REXCVAR_DEFINE_BOOL(wet_skip_intro, true, "Gameplay",
                    "Skip startup logo movies (restart required)");

REX_EXTERN(__imp__sub_82514360);

REX_HOOK_RAW(sub_82514360)
{
  if (ctx.lr == 0x828E174C && REXCVAR_GET(wet_skip_intro))
  {
    rex::memory::store_and_swap<uint32_t>(base + ctx.r4.u32, 0);
    REXLOG_INFO("wet_skip_intro: startup logo movies skipped");
    return;
  }
  __imp__sub_82514360(ctx, base);
}
