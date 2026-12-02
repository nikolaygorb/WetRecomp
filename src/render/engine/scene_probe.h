#pragma once

#include <cstdint>

namespace rex
{
  class Runtime;
}

namespace wet::engine::scene
{
  void Initialize(rex::Runtime &runtime);
  void Shutdown();
  bool Enabled();
  bool Active();
  // A shader object created or initialized; caller tells Scaleform (HUD) shaders.
  void OnCreateShader(bool pixel, uint32_t object, uint32_t caller);
  void OnCameraBegin(const void *context, uint32_t camera);
  void OnCameraEnd(const void *context);
  bool OnGuiBegin(const void *context);
  void OnGuiEnd(const void *context);
  void BeforePost(const void *context);
  void BeforeDraw(const void *context, uint32_t device);
  void AfterDraw(const void *context, uint32_t device);
  void BeforeResolve(const void *context, uint32_t device, uint32_t flags);
  void AfterResolve(uint32_t device);
  void BeforeSwap(uint32_t device);
  void OnSwap(uint32_t device);
} // namespace wet::engine::scene
