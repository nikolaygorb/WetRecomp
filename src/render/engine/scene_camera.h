#pragma once

#include "device_layout.h"

#include <algorithm>
#include <rex/graphics/native/scene_history.h>
#include <rex/graphics/title_scene.h>

namespace wet::engine::camera
{
  namespace math = rex::graphics::native::scene;

  // WET's hg matrices use row vectors. The scene contract uses column vectors.
  inline math::Matrix Read(const uint8_t *bytes)
  {
    math::Matrix result{};
    for (size_t y = 0; y < 4; ++y)
      for (size_t x = 0; x < 4; ++x)
        result[y * 4 + x] = BeFloat(bytes + (x * 4 + y) * 4);
    return result;
  }

  struct Camera
  {
    rex::graphics::title::SceneCamera matrices;
    std::array<double, 3> eye{};
  };

  inline bool ReadCamera(std::span<const uint8_t> bytes, Camera &out)
  {
    if (bytes.size() < kCameraBytes)
      return false;
    const auto world = Read(bytes.data() + kCameraWorld);
    const auto view = Read(bytes.data() + kCameraView);
    const auto projection = Read(bytes.data() + kCameraProjection);
    const auto pv = Read(bytes.data() + kCameraViewProjection);
    for (const auto &matrix : {world, view, projection, pv})
      for (float value : matrix)
        if (!std::isfinite(value))
          return false;
    for (size_t i = 0; i < 4; ++i)
      if (std::abs(view[12 + i] - (i == 3 ? 1.f : 0.f)) > 1e-5f)
        return false;
    // A view rotation is orthonormal. Reject scaled/object matrices and stale
    // camera blocks before asking the SDK to verify the executed draw.
    for (size_t a = 0; a < 3; ++a)
      for (size_t b = 0; b < 3; ++b)
      {
        double dot = 0;
        for (size_t i = 0; i < 3; ++i)
          dot += double(view[a * 4 + i]) * view[b * 4 + i];
        if (std::abs(dot - (a == b ? 1. : 0.)) > 1e-3)
          return false;
      }
    std::copy_n(view.begin(), 12, out.matrices.view.begin());
    out.matrices.projection = projection;
    out.matrices.view_projection = pv;
    if (!math::CameraConsistent(out.matrices.view, projection, pv))
      return false;
    math::View facts;
    facts.projection = projection;
    facts.depth_range = {0, 1};
    facts.ndc_scale = {1, 1, 1};
    if (!math::DeriveCamera(facts).valid || std::abs(projection[15]) > 1e-5f)
      return false; // Perspective main view only; HUD/shadow orthographic cameras are excluded.
    math::DoubleMatrix inverse;
    if (!math::InvertDouble(view, inverse))
      return false;
    for (size_t i = 0; i < 3; ++i)
    {
      out.eye[i] = inverse[i * 4 + 3];
      if (std::abs(out.eye[i] - world[i * 4 + 3]) > 1e-3 * std::max(1., std::abs(out.eye[i])))
        return false;
    }
    return true;
  }

  inline bool ObjectProductMatches(const math::Matrix &clip, const math::Matrix &world,
                                   const Camera &camera)
  {
    for (size_t i = 0; i < 4; ++i)
      if (!std::isfinite(world[12 + i]) || std::abs(world[12 + i] - (i == 3 ? 1.f : 0.f)) > 1e-5f)
        return false;
    const double determinant =
        double(world[0]) * (double(world[5]) * world[10] - double(world[6]) * world[9]) -
        double(world[1]) * (double(world[4]) * world[10] - double(world[6]) * world[8]) +
        double(world[2]) * (double(world[4]) * world[9] - double(world[5]) * world[8]);
    if (!std::isfinite(determinant) || std::abs(determinant) < 1e-12)
      return false;
    for (size_t y = 0; y < 4; ++y)
      for (size_t x = 0; x < 4; ++x)
      {
        double expected = 0, scale = 0;
        for (size_t k = 0; k < 4; ++k)
        {
          const double product =
              double(camera.matrices.view_projection[y * 4 + k]) * world[k * 4 + x];
          expected += product;
          scale += std::abs(product);
        }
        if (!std::isfinite(expected) || !std::isfinite(clip[y * 4 + x]) ||
            std::abs(expected - clip[y * 4 + x]) > 2e-4 * std::max(1., scale))
          return false;
      }
    return true;
  }

  // sub_82CA1190 uploads row-vector ObjToClip to c0-c3 and ObjToWorld to
  // c4-c7. Material matrix binding (sub_82CA1538) transposes ObjToClip before
  // upload. Check both storage layouts, always against the current camera.
  // A distant origin cannot make a bad rotation pass: each component's
  // tolerance follows the products that contributed to that component.
  inline bool ObjectCameraMatches(const uint8_t *constants, const Camera &camera)
  {
    std::array<math::Matrix, 2> clips{}, worlds{};
    clips[0] = Read(constants);
    worlds[0] = Read(constants + 64);
    for (size_t y = 0; y < 4; ++y)
      for (size_t x = 0; x < 4; ++x)
      {
        clips[1][y * 4 + x] = clips[0][x * 4 + y];
        worlds[1][y * 4 + x] = worlds[0][x * 4 + y];
      }
    for (const auto &clip : clips)
      for (const auto &world : worlds)
        if (ObjectProductMatches(clip, world, camera))
          return true;
    return false;
  }
} // namespace wet::engine::camera
