#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <optional>
#include <vector>

#include "engine/geometry.h"
#include "gpu/sprite_batch.h"

namespace gpu {

struct LightColor {
  float r = 0, g = 0, b = 0;  // 0 to 1.
};

// Lights a frame by drawing it in three passes:
//
//   1. scene:    the batch's world sprites      -> a texture as big as the screen
//   2. lights:   ambient color + glowing spots  -> a small texture
//   3. combine:  scene x lights, then overlay   -> the screen
//
// A pass can't read the image it is drawing to, which is why the first two draw
// into textures: the third can then use them as input.
class Lighting {
 public:
  // Returns null, and logs, on failure.
  static std::unique_ptr<Lighting> create(SDL_GPUDevice* device,
                                          SDL_GPUTextureFormat target_format);
  ~Lighting();
  Lighting(const Lighting&) = delete;
  Lighting& operator=(const Lighting&) = delete;

  // These describe one frame, and are forgotten after flush() or discard().
  // Without an ambient color the frame isn't lit at all, and lights do nothing.
  void set_ambient(LightColor color) { ambient_ = color; }
  void add_light(engine::Vec2 center, float radius, LightColor color) {
    lights_.push_back({center, radius, color});
  }

  // Draws and empties the batch. Same parameters and result as
  // SpriteBatch::flush, which is all this does for a frame that isn't lit.
  bool flush(SDL_GPUCommandBuffer* commands, SpriteBatch& batch,
             SDL_GPUTexture* target, engine::Vec2 target_size,
             engine::Vec2 view);
  void discard();

 private:
  struct Light {
    engine::Vec2 center;
    float radius;
    LightColor color;
  };

  Lighting(SDL_GPUDevice* device, SDL_GPUTextureFormat format)
      : device_(device), format_(format) {}
  SDL_GPUGraphicsPipeline* create_light_pipeline() const;
  SDL_GPUGraphicsPipeline* create_combine_pipeline() const;
  bool resize(Uint32 width, Uint32 height);
  void release_textures();
  void draw_lights(SDL_GPUCommandBuffer* commands, engine::Vec2 view) const;

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  SDL_GPUTextureFormat format_;
  SDL_GPUGraphicsPipeline* light_pipeline_ = nullptr;
  SDL_GPUGraphicsPipeline* combine_pipeline_ = nullptr;
  SDL_GPUSampler* nearest_ = nullptr;
  SDL_GPUSampler* linear_ = nullptr;

  Uint32 width_ = 0;  // Of scene_, in pixels.
  Uint32 height_ = 0;
  SDL_GPUTexture* scene_ = nullptr;
  SDL_GPUTexture* light_map_ = nullptr;

  std::optional<LightColor> ambient_;
  std::vector<Light> lights_;
};

}  // namespace gpu
