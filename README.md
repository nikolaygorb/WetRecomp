# WetRecomp

<div align="center">
  <img src="assets/icon.png" alt="WetRecomp" width="480">
</div>

A static recompilation of [**WET**](https://en.wikipedia.org/wiki/Wet_(video_game)) (2009, Xbox 360, Title ID `425307DB`) to native Windows/Linux x86-64, built on the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk).

## Status

Fully playable: video, audio, gameplay, achievements, and progression all work.

The game's physics is fixed for frame rates above the console's 30 FPS: bodies and dropped weapons no longer hang in mid-air at high FPS (tested at 144 FPS). Running without vsync at very high frame rates is still untested, so do that at your own risk.

## Mods

- **Field of view slider**: press **F6** in game to widen or narrow the view (75–220% of the original). Cutscenes keep their original framing. Use Save to config in the F4 Settings overlay to keep the value.
- **Mouse look**: the mouse turns the camera directly, with adjustable sensitivity and inversion in `settings/mapping.toml`.
- **Mouse in menus**: in the main and pause menus, left-click selects, right-click goes back, and the wheel scrolls lists and turns the main menu carousel.
- **PC Settings menu**: **Options > PC Settings** in the main or pause menu edits game, controls (key bindings), graphics and display settings from inside the game; screen mode applies at once, most other changes after a restart. See [`settings/README.md`](settings/README.md#in-game-pc-settings).
- **Ultrawide**: `display_aspect` (`auto` by default) shows more at the sides on 21:9 and 32:9 screens in gameplay and cutscenes. The HUD, menus, movies and loading screens stay 16:9 in the centre. See [`settings/README.md`](settings/README.md).
- **Button icons**: `wet_button_icons` in `settings/mapping.toml` (or Options > PC Settings > Controls) swaps the Xbox button icons in menus and prompts for an **icon set** of PNG files: **PlayStation** (✕ ○ □ △, L1/R1/L2/R2, a new D-pad), the **keyboard and mouse keys** you bound, or your own set for any other controller, with no rebuild. Works with both renderers. See [`settings/button_icons`](settings/button_icons/README.md).

## Project completion

The project has reached its intended final state and is playable from start to finish.

As a personal hobby project, it is maintained on a best-effort basis, with fixes and improvements made as time permits.

Bug reports are welcome. Please follow the README instructions before reporting an issue and include relevant logs, reproduction steps, and system specifications. Individual technical support is not provided.

## Requirements

- CMake 3.25+, Ninja, Clang/LLVM (clang-cl works too)
- [extract-xiso](https://github.com/XboxDev/extract-xiso/releases) and your own legally-owned copy of WET:
  Title ID `425307DB` (disc XA-2498), Media ID `666E3BB8`, Module hash `9A084828F85F951B`

## Game data installation

1. Verify your own legal copy of game by [ABGX360](https://github.com/BakasuraRCE/abgx360) with provided hashes.
2. Extract the Xbox 360 ISO with [extract-xiso](https://github.com/XboxDev/extract-xiso/releases) `-x disk.iso`, then copy the contents into `assets/` (gitignored), so `default.xex` sits at `assets/default.xex` alongside the rest of the disc's files.

## Build

```bash
git clone --recurse-submodules <repo-url>
```

The ReXGlue SDK is built from the `thirdparty/rexglue-sdk` submodule; no prebuilt SDK is needed.

```powershell
cmake --preset win-amd64-relwithdebinfo
cmake --build out\build\win-amd64-relwithdebinfo
```

```bash
cmake --preset linux-amd64-relwithdebinfo
cmake --build out/build/linux-amd64-relwithdebinfo
```

Optional, for a second build beside the baseline one: `-DREXGLUE_RECOMP_ISA=x86-64-v3` (or `fma`) builds the generated code for AVX2/FMA CPUs (checked at start), `-DREXGLUE_RECOMP_PGO=generate` / `=<file>.profdata` does profile-guided optimization with clang. See [`codegen-performance.md`](thirdparty/rexglue-sdk/docs/codegen-performance.md).

## Run

```powershell
cd out\build\win-amd64-relwithdebinfo
.\wetrecomp_launcher.exe   # or .\wetrecomp.exe to start the game directly
```

The launcher picks the main settings (display, renderer, upscaling, controls, language, the game's own patches), writes them to `settings/*.toml` and starts the game with Play; after a crash it reopens with Safe mode (emulated renderer, scale 1). Its page is [`launcher/launcher.toml`](launcher/launcher.toml) (format: [`launcher.md`](thirdparty/rexglue-sdk/docs/launcher.md)), fonts in [`launcher/fonts/`](launcher/fonts/).

Logs land in `out\build\<preset>\logs\*.log`.

## Configuration

`settings/hardware.toml` (rendering/perf, including `gpu_plugin` — `"native"` for the SDK's native Vulkan renderer (the file's choice) or `"xenos"` for GPU emulation on D3D12/Vulkan/D3D11 — `wet_gpu_wait_mode` for GPU-wait CPU usage and `user_language` for the game language: 1 English, 3 German, 4 French, 5 Spanish, 6 Italian) and `settings/mapping.toml` (input) load automatically. CLI flags and `REX_*` env vars override them. See [`settings/README.md`](settings/README.md) for the reference, [`settings/faq.md`](settings/faq.md) for every graphics option (including the experimental `graphics_backend = "d3d11"`) and [`settings/texture-replacement.md`](settings/texture-replacement.md) for HD texture packs.

## Credits

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)
- [extract-xiso](https://github.com/XboxDev/extract-xiso)
- [xenia](https://github.com/xenia-project/xenia) / [xenia-canary](https://github.com/xenia-canary/xenia-canary)
