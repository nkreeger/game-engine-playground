#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

namespace gpu {

// Each view changes one thing, to show what it does.
enum class CubeView { kLit, kUnlit, kNoDepthTest, kDepth, kWireframe };
inline constexpr int kCubeViews = 5;

// Circles around the center of the scene, always looking at it.
struct OrbitCamera {
  float turn = 0;       // Sideways, in radians.
  float tilt = 0.4f;    // Up, in radians; 0 is level with the cubes.
  float distance = 7;
};

// A big cube with a small one circling around it.
class CubeScene {
 public:
  // Returns null, and logs, on failure.
  static std::unique_ptr<CubeScene> create(SDL_GPUDevice* device,
                                           SDL_GPUTextureFormat target_format);
  ~CubeScene();
  CubeScene(const CubeScene&) = delete;
  CubeScene& operator=(const CubeScene&) = delete;

  // Draws the scene as it is `seconds` after the start. `width` and `height` are
  // the target's, in pixels. Returns false, and logs, on failure.
  bool draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
            Uint32 width, Uint32 height, float seconds,
            const OrbitCamera& camera, CubeView view);

 private:
  explicit CubeScene(SDL_GPUDevice* device) : device_(device) {}
  bool create_pipelines(SDL_GPUTextureFormat target_format);
  bool upload();
  bool resize_depth(Uint32 width, Uint32 height);

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  std::array<SDL_GPUGraphicsPipeline*, kCubeViews> pipelines_{};
  SDL_GPUBuffer* vertices_ = nullptr;
  SDL_GPUBuffer* indices_ = nullptr;

  SDL_GPUTexture* depth_ = nullptr;  // Always the same size as the target.
  Uint32 depth_width_ = 0;
  Uint32 depth_height_ = 0;
};

}  // namespace gpu
