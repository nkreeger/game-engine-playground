#include "gpu/offscreen.h"

namespace gpu {

std::vector<Pixel> render_offscreen(
    SDL_GPUDevice* device, Uint32 width, Uint32 height,
    const std::function<void(SDL_GPUCommandBuffer*, SDL_GPUTexture*)>& draw) {
  SDL_GPUTextureCreateInfo texture_info{};
  texture_info.format = kOffscreenFormat;
  texture_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  texture_info.width = width;
  texture_info.height = height;
  texture_info.layer_count_or_depth = 1;
  texture_info.num_levels = 1;
  SDL_GPUTexture* target = SDL_CreateGPUTexture(device, &texture_info);

  SDL_GPUTransferBufferCreateInfo buffer_info{};
  buffer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
  buffer_info.size = width * height * sizeof(Pixel);
  SDL_GPUTransferBuffer* buffer =
      SDL_CreateGPUTransferBuffer(device, &buffer_info);

  std::vector<Pixel> pixels;
  if (target && buffer) {
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    draw(commands, target);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion from{};
    from.texture = target;
    from.w = width;
    from.h = height;
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = buffer;
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);

    // The GPU runs on its own time, so wait until it is really finished.
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (fence && SDL_WaitForGPUFences(device, true, &fence, 1)) {
      if (const auto* data = static_cast<const Pixel*>(
              SDL_MapGPUTransferBuffer(device, buffer, false))) {
        pixels.assign(data, data + width * height);
        SDL_UnmapGPUTransferBuffer(device, buffer);
      }
    }
    if (fence) SDL_ReleaseGPUFence(device, fence);
  }
  if (buffer) SDL_ReleaseGPUTransferBuffer(device, buffer);
  if (target) SDL_ReleaseGPUTexture(device, target);
  return pixels;
}

}  // namespace gpu
