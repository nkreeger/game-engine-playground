#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "engine/geometry.h"
#include "gpu/quad_buffer.h"
#include "gpu/texture.h"

namespace gpu {

enum class DrawMode {
  kBatched,   // One draw call for everything.
  kOneByOne,  // One draw call per sprite. Only here for comparison.
};

// Collects a frame's sprites, then draws them all together.
//
// Each draw call costs the CPU some work, however small the draw. Two triangles
// are nothing to a GPU, so drawing sprites one by one means the CPU can't issue
// work as fast as the GPU finishes it. Merging them fixes that. The catch: one
// draw call uses one set of textures, so each time the texture changes from one
// sprite to the next, a new draw call begins.
class SpriteBatch {
 public:
  // Multiplied with the image's own color, so white leaves it unchanged.
  struct Tint {
    Uint8 r = 255, g = 255, b = 255, a = 255;
  };

  // Everything queued before begin_overlay(), and everything after it.
  enum class Layer { kWorld, kOverlay };

  // Returns null, and logs, on failure.
  static std::unique_ptr<SpriteBatch> create(
      SDL_GPUDevice* device, SDL_GPUTextureFormat target_format);
  ~SpriteBatch();
  SpriteBatch(const SpriteBatch&) = delete;
  SpriteBatch& operator=(const SpriteBatch&) = delete;

  // Gives the batch an image to draw from, and returns its number: 0 for the
  // first, then 1, and so on. The batch keeps it until it is destroyed. Returns
  // nothing on failure; SDL_GetError() says why.
  // Pixel art should keep its hard edges. Pass `smooth` for anything else.
  std::optional<int> add_texture(SDL_Surface* image, bool smooth = false);
  std::optional<int> load_texture(const char* png_path);

  // For drawing with the same images elsewhere.
  const Texture& texture(int number) const {
    return textures_[static_cast<std::size_t>(number)];
  }

  // Queues the `source` part of a texture (in its pixels) to be drawn at `dest`.
  // Later sprites cover earlier ones. No GPU work happens yet.
  void add(int texture, const engine::Rect& source, const engine::Rect& dest,
           bool flip_x = false, Tint tint = {255, 255, 255, 255});

  // Sprites added from now until the end of the frame go on the overlay, which
  // Lighting leaves alone. For text and the like.
  void begin_overlay() { overlay_start_ = runs_.size(); }

  // Clears `target` to black, draws everything queued since the last flush, and
  // empties the queue. `view` is the size of the visible area in the units used
  // by add(). It is scaled to fit the target, whose size is in pixels, keeping
  // its proportions. Must be called outside any render pass. Returns false, and
  // logs, on failure.
  bool flush(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
             engine::Vec2 target_size, engine::Vec2 view,
             DrawMode mode = DrawMode::kBatched);

  // The two halves of flush(), for drawing in several passes. First upload(),
  // outside any pass, then draw() inside each pass, then discard().
  bool upload(SDL_GPUCommandBuffer* commands);
  void draw(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass,
            engine::Vec2 view, Layer layer, DrawMode mode = DrawMode::kBatched);

  // Empties the queue without drawing it.
  void discard();

  // How many draw calls the last frame needed.
  int draw_calls() const { return draw_calls_; }

 private:
  struct Vertex {
    float x, y;
    float u, v;
    Tint tint;
  };

  // Consecutive sprites that share a texture: one draw call.
  struct Run {
    int texture;
    Uint32 first_sprite;
    Uint32 sprites;
  };

  explicit SpriteBatch(SDL_GPUDevice* device)
      : device_(device), buffer_(device, sizeof(Vertex)) {}
  void bind_texture(SDL_GPURenderPass* pass, int texture) const;

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
  SDL_GPUSampler* sampler_ = nullptr;
  SDL_GPUSampler* smooth_sampler_ = nullptr;
  std::vector<Texture> textures_;
  QuadBuffer buffer_;

  std::vector<Vertex> queued_;  // 4 per sprite.
  std::vector<Run> runs_;
  std::optional<std::size_t> overlay_start_;  // Its first run, if there is one.
  int draw_calls_ = 0;
};

}  // namespace gpu
