#pragma once

namespace rex::memory
{
  class Memory;
}

namespace wet::engine
{
  void ConfigureRenderer();
  void Initialize();
  void Shutdown();
  // render_hooks.cpp: the hooked functions' first instructions are this XEX's.
  bool HookProloguesMatch(rex::memory::Memory &memory);
} // namespace wet::engine
