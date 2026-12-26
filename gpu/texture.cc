#include "gpu/texture.h"

#include <cstring>

namespace gpu {

Texture upload_texture(SDL_GPUDevice* device, SDL_Surface* source) {
  // Images come in several pixel layouts; convert to the one the texture uses.
  SDL_Surface* image = SDL_ConvertSurface(source, SDL_PIXELFORMAT_RGBA32);
  if (!image) return {};
  const auto bytes = static_cast<Uint32>(image->pitch * image->h);

  SDL_GPUTextureCreateInfo info{};
  info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = static_cast<Uint32>(image->w);
  info.height = static_cast<Uint32>(image->h);
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  SDL_GPUTexture* texture = SDL_CreateGPUTexture(device, &info);

  SDL_GPUTransferBufferCreateInfo transfer_info{};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = bytes;
  SDL_GPUTransferBuffer* transfer =
      SDL_CreateGPUTransferBuffer(device, &transfer_info);
  void* memory =
      transfer ? SDL_MapGPUTransferBuffer(device, transfer, false) : nullptr;

  bool ok = false;
  if (texture && memory) {
    std::memcpy(memory, image->pixels, bytes);
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureTransferInfo from{};
    from.transfer_buffer = transfer;
    from.pixels_per_row = static_cast<Uint32>(image->pitch) / 4;
    SDL_GPUTextureRegion to{};
    to.texture = texture;
    to.w = info.width;
    to.h = info.height;
    to.d = 1;
    SDL_UploadToGPUTexture(copy, &from, &to, false);
    SDL_EndGPUCopyPass(copy);
    ok = SDL_SubmitGPUCommandBuffer(commands);
  }

  if (transfer) SDL_ReleaseGPUTransferBuffer(device, transfer);
  SDL_DestroySurface(image);
  if (!ok) {
    if (texture) SDL_ReleaseGPUTexture(device, texture);
    return {};
  }
  return {.handle = texture,
          .width = static_cast<float>(info.width),
          .height = static_cast<float>(info.height)};
}

}  // namespace gpu
