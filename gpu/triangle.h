#pragma once

#include <SDL3/SDL.h>

#include <memory>

namespace gpu {

enum class Fill { kSolid, kWireframe };

// Draws one triangle: the "hello world" of graphics programming.
class Triangle {
 public:
  // `target_format` is the pixel format of the images we will draw into; a
  // pipeline is compiled for one format. Returns null, and logs, on failure.
  static std::unique_ptr<Triangle> create(SDL_GPUDevice* device,
                                          SDL_GPUTextureFormat target_format);
  ~Triangle();
  Triangle(const Triangle&) = delete;
  Triangle& operator=(const Triangle&) = delete;

  // Records commands that clear `target` and draw the triangle onto it. The GPU
  // does nothing until the command buffer is submitted.
  void draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
            Fill fill) const;

 private:
  explicit Triangle(SDL_GPUDevice* device) : device_(device) {}

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  SDL_GPUGraphicsPipeline* solid_ = nullptr;
  SDL_GPUGraphicsPipeline* wireframe_ = nullptr;
};

}  // namespace gpu
