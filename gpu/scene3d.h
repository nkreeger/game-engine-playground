#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <optional>
#include <vector>

#include "engine/geometry.h"
#include "engine/matrix.h"
#include "engine/mesh.h"
#include "engine/view3d.h"
#include "gpu/sprite_batch.h"

namespace gpu {

// Draws a frame of 3D meshes in three passes: a shadow map seen from the sun, the
// world itself, and a tone map that fits its brightness to the screen. Meshes are
// uploaded once. After that, a frame only sends where each copy goes.
class Scene3D {
 public:
  // The most lamps one frame can have. Any more are ignored.
  static constexpr std::size_t kMaxLamps = 32;

  // Returns null, and logs, on failure.
  static std::unique_ptr<Scene3D> create(SDL_GPUDevice* device,
                                         SDL_GPUTextureFormat target_format);
  ~Scene3D();
  Scene3D(const Scene3D&) = delete;
  Scene3D& operator=(const Scene3D&) = delete;

  // Keeps a mesh in GPU memory until the scene is destroyed, and returns its
  // number. Returns nothing on failure; SDL_GetError() says why.
  std::optional<int> add_mesh(const engine::Mesh& mesh,
                              const engine::Material& material);

  // Draws the 3D world with at most this many pixels, and enlarges the result to
  // fit. Every pixel costs work, and heat; on a phone's small, sharp screen fewer
  // look nearly the same. 0 means no limit. Sprites and text aren't affected.
  void set_max_pixels(int max_pixels) { max_pixels_ = max_pixels; }

  // These describe one frame, and are forgotten after flush() or discard().
  void begin(const engine::View3D& view) { view_ = view; }
  bool active() const { return view_.has_value(); }
  // The mesh's own colors are multiplied by `tint`.
  void draw(int mesh, const engine::Mat4& world_from_model, engine::Vec3 tint);
  void add_lamp(engine::Vec3 position, float radius, engine::Vec3 color);

  // Draws the 3D scene, then everything in the batch on top of it, and empties
  // both. The parameters are those of SpriteBatch::flush.
  bool flush(SDL_GPUCommandBuffer* commands, SpriteBatch& batch,
             SDL_GPUTexture* target, engine::Vec2 target_size,
             engine::Vec2 view);
  void discard();

  // How much the last flush() asked the GPU to draw, in both passes together.
  int triangles() const { return triangles_; }

 private:
  struct Instance {
    engine::Mat4 world_from_model;
    engine::Vec4 tint;
  };
  struct Range {
    Uint32 first = 0;
    Uint32 count = 0;
  };
  struct StoredMesh {
    SDL_GPUBuffer* vertices = nullptr;
    SDL_GPUBuffer* indices = nullptr;
    Uint32 index_count = 0;
    engine::Material material;
    engine::Vec3 center;  // A ball around the whole mesh, to tell quickly whether
    float radius = 0;     // it can be in view...
    float wind = 0;       // ...plus how far the wind can move it.
    std::vector<Instance> instances;  // This frame's copies.
    // Which of those each pass can see, as ranges in instances_.
    Range in_shadow_map;
    Range in_view;
  };
  struct Lamp {
    engine::Vec3 position;
    float radius;
    engine::Vec3 color;
  };

  explicit Scene3D(SDL_GPUDevice* device) : device_(device) {}
  bool create_pipelines(SDL_GPUTextureFormat target_format);
  bool create_samplers_and_shadow_map();
  bool resize(Uint32 width, Uint32 height);
  void release_targets();
  void select_visible(const engine::Mat4& shadow_from_world,
                      const engine::Mat4& clip_from_world);
  bool upload_instances(SDL_GPUCommandBuffer* commands);
  engine::Mat4 clip_from_world(float aspect) const;
  engine::Mat4 shadow_from_world() const;
  void draw_shadows(SDL_GPUCommandBuffer* commands,
                    const engine::Mat4& shadow_from_world);
  void draw_world(SDL_GPUCommandBuffer* commands,
                  const engine::Mat4& shadow_from_world,
                  const engine::Mat4& clip_from_world);
  void draw_mesh(SDL_GPURenderPass* pass, const StoredMesh& mesh, Range range);

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  SDL_GPUGraphicsPipeline* shadow_pipeline_ = nullptr;
  SDL_GPUGraphicsPipeline* solid_pipeline_ = nullptr;
  SDL_GPUGraphicsPipeline* water_pipeline_ = nullptr;
  SDL_GPUGraphicsPipeline* tonemap_pipeline_ = nullptr;
  SDL_GPUSampler* shadow_sampler_ = nullptr;
  SDL_GPUSampler* nearest_ = nullptr;
  SDL_GPUSampler* linear_ = nullptr;
  SDL_GPUTexture* shadow_map_ = nullptr;

  int max_pixels_ = 0;
  Uint32 width_ = 0;  // Of the three below, in pixels.
  Uint32 height_ = 0;
  SDL_GPUTexture* samples_ = nullptr;  // Four colors per pixel...
  SDL_GPUTexture* depth_ = nullptr;    // ...and four depths...
  SDL_GPUTexture* world_ = nullptr;    // ...averaged into one.

  std::vector<StoredMesh> meshes_;
  int triangles_ = 0;
  std::vector<Instance> visible_;  // Reused every frame.
  Uint32 instance_capacity_ = 0;
  SDL_GPUBuffer* instances_ = nullptr;
  SDL_GPUTransferBuffer* instance_transfer_ = nullptr;

  std::optional<engine::View3D> view_;
  std::vector<Lamp> lamps_;
};

}  // namespace gpu
