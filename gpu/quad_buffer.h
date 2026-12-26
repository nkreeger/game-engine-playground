#pragma once

#include <SDL3/SDL.h>

namespace gpu {

// GPU memory for four-cornered shapes that change every frame. It grows as
// needed. Each quad is 4 vertices, in the order: top left, top right, bottom
// left, bottom right.
class QuadBuffer {
 public:
  static constexpr Uint32 kVertices = 4;  // Per quad.
  static constexpr Uint32 kIndices = 6;

  // `vertex_size` is in bytes.
  QuadBuffer(SDL_GPUDevice* device, Uint32 vertex_size)
      : device_(device), vertex_size_(vertex_size) {}
  ~QuadBuffer() { release(); }
  QuadBuffer(const QuadBuffer&) = delete;
  QuadBuffer& operator=(const QuadBuffer&) = delete;

  // Replaces the contents. Must be called outside any render pass. On failure
  // SDL_GetError() says why.
  bool upload(SDL_GPUCommandBuffer* commands, const void* vertices,
              Uint32 quads);

  // Makes a render pass read from here. Quad n is then the 6 indices from n * 6.
  void bind(SDL_GPURenderPass* pass) const;

 private:
  bool reserve(Uint32 quads);
  void release();

  SDL_GPUDevice* device_;  // Not owned; must outlive us.
  Uint32 vertex_size_;
  Uint32 capacity_ = 0;  // In quads.
  SDL_GPUTransferBuffer* transfer_ = nullptr;
  SDL_GPUBuffer* vertices_ = nullptr;
  SDL_GPUBuffer* indices_ = nullptr;
};

}  // namespace gpu
