#pragma once

#include <SDL3/SDL.h>

#include <memory>

namespace gpu {

// Each view changes one thing about the pipeline, to show what it does.
enum class SpriteView { kNormal, kNoBlending, kSmooth, kTextureCoordinates };

// Draws the hero standing on grass, from assets/sprites.png.
class SpriteScene {
 public:
  // The scene is this many units across, whatever the size of the target.
  static constexpr float kViewWidth = 32;
  static constexpr float kViewHeight = 18;

  // Returns null, and logs, on failure.
  static std::unique_ptr<SpriteScene> create(
      SDL_GPUDevice* device, SDL_GPUTextureFormat target_format);
  ~SpriteScene();
  SpriteScene(const SpriteScene&) = delete;
  SpriteScene& operator=(const SpriteScene&) = delete;

  void draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
            SpriteView view) const;

 private:
  explicit SpriteScene(SDL_GPUDevice* device) : device_(device) {}
  bool create_pipelines(SDL_GPUTextureFormat target_format);
  bool create_samplers();
  bool upload();

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  SDL_GPUGraphicsPipeline* blended_ = nullptr;
  SDL_GPUGraphicsPipeline* unblended_ = nullptr;
  SDL_GPUGraphicsPipeline* show_uv_ = nullptr;
  SDL_GPUSampler* nearest_ = nullptr;
  SDL_GPUSampler* linear_ = nullptr;
  SDL_GPUTexture* texture_ = nullptr;
  SDL_GPUBuffer* vertices_ = nullptr;
};

}  // namespace gpu
