// sub_83066340 is the XDK poll behind BlockUntilRingSpace: it returns nonzero to keep
// waiting for the GPU to free command-ring space and zero once the wait is over. The
// original poll is a few nops, so the render thread spins flat out while the emulated
// GPU is behind. Only the pause between polls changes; the result is untouched.
#include <rex/cvar.h>
#include <rex/system/gpu_ring_wait.h>

REXCVAR_DEFINE_INT32(wet_gpu_wait_mode, 1, "Performance",
                     "Pause between polls while the game waits for free command-buffer space: "
                     "0 = busy spin (original), 1 = yield the core, 2 = sleep 200us, "
                     "3 = 64 CPU pauses (stays on the core, sees the free space soonest)")
    .range(0, 3)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// The SDK's hook (rex/system/gpu_ring_wait.h): the original poll, then the pause.
REX_GPU_RING_WAIT_HOOK(sub_83066340, REXCVAR_GET(wet_gpu_wait_mode))
