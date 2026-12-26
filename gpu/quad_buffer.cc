#include "gpu/quad_buffer.h"

#include <algorithm>
#include <cstring>

namespace gpu {

void QuadBuffer::release() {
  if (transfer_) SDL_ReleaseGPUTransferBuffer(device_, transfer_);
  if (vertices_) SDL_ReleaseGPUBuffer(device_, vertices_);
  if (indices_) SDL_ReleaseGPUBuffer(device_, indices_);
  transfer_ = nullptr;
  vertices_ = nullptr;
  indices_ = nullptr;
  capacity_ = 0;
}

// Makes sure the GPU buffers have room for this many quads.
bool QuadBuffer::reserve(Uint32 quads) {
  if (quads <= capacity_) return true;
  // Grow to at least double, so a rising count doesn't reallocate every frame.
  const Uint32 new_capacity = std::max({quads, capacity_ * 2, Uint32{256}});
  release();

  const Uint32 vertex_bytes = new_capacity * kVertices * vertex_size_;
  const auto index_bytes =
      static_cast<Uint32>(new_capacity * kIndices * sizeof(Uint32));

  SDL_GPUBufferCreateInfo info{};
  info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  info.size = vertex_bytes;
  vertices_ = SDL_CreateGPUBuffer(device_, &info);
  info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
  info.size = index_bytes;
  indices_ = SDL_CreateGPUBuffer(device_, &info);

  SDL_GPUTransferBufferCreateInfo transfer_info{};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = vertex_bytes;
  transfer_ = SDL_CreateGPUTransferBuffer(device_, &transfer_info);
  transfer_info.size = index_bytes;
  SDL_GPUTransferBuffer* index_transfer =
      SDL_CreateGPUTransferBuffer(device_, &transfer_info);

  // Two triangles need 6 corners, but a rectangle has only 4 different ones. An
  // index buffer lets triangles refer to corners by number, so we send 4 per
  // quad instead of 6. The pattern never changes, so upload it only once.
  auto* index = index_transfer && transfer_ && vertices_ && indices_
                    ? static_cast<Uint32*>(SDL_MapGPUTransferBuffer(
                          device_, index_transfer, false))
                    : nullptr;
  if (index) {
    for (Uint32 quad = 0; quad < new_capacity; ++quad) {
      const Uint32 first = quad * kVertices;
      for (const Uint32 corner : {0, 1, 2, 1, 3, 2}) *index++ = first + corner;
    }
    SDL_UnmapGPUTransferBuffer(device_, index_transfer);

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTransferBufferLocation from{};
    from.transfer_buffer = index_transfer;
    SDL_GPUBufferRegion to{};
    to.buffer = indices_;
    to.size = index_bytes;
    SDL_UploadToGPUBuffer(copy, &from, &to, false);
    SDL_EndGPUCopyPass(copy);
    if (SDL_SubmitGPUCommandBuffer(commands)) capacity_ = new_capacity;
  }
  if (index_transfer) SDL_ReleaseGPUTransferBuffer(device_, index_transfer);
  if (capacity_ == 0) release();
  return capacity_ != 0;
}

bool QuadBuffer::upload(SDL_GPUCommandBuffer* commands, const void* data,
                        Uint32 quads) {
  if (quads == 0) return true;
  if (!reserve(quads)) return false;
  const Uint32 bytes = quads * kVertices * vertex_size_;

  // The GPU may still be reading last frame's corners, so we mustn't overwrite
  // them. "Cycling" makes SDL hand us a different piece of memory if the current
  // one is in use, so neither side has to wait for the other.
  constexpr bool kCycle = true;
  void* memory = SDL_MapGPUTransferBuffer(device_, transfer_, kCycle);
  if (!memory) return false;
  std::memcpy(memory, data, bytes);
  SDL_UnmapGPUTransferBuffer(device_, transfer_);

  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
  SDL_GPUTransferBufferLocation from{};
  from.transfer_buffer = transfer_;
  SDL_GPUBufferRegion to{};
  to.buffer = vertices_;
  to.size = bytes;
  SDL_UploadToGPUBuffer(copy, &from, &to, kCycle);
  SDL_EndGPUCopyPass(copy);
  return true;
}

void QuadBuffer::bind(SDL_GPURenderPass* pass) const {
  SDL_GPUBufferBinding vertices{};
  vertices.buffer = vertices_;
  SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
  SDL_GPUBufferBinding indices{};
  indices.buffer = indices_;
  SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
}

}  // namespace gpu
