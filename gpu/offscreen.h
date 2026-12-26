#pragma once

#include <SDL3/SDL.h>

#include <functional>
#include <vector>

namespace gpu {

struct Pixel {
  Uint8 r, g, b, a;
};

inline constexpr auto kOffscreenFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

// For tests: lets `draw` record drawing into a texture instead of a window,
// runs it on the real GPU, and copies the pixels back, row by row from the top.
// Returns an empty vector on failure.
std::vector<Pixel> render_offscreen(
    SDL_GPUDevice* device, Uint32 width, Uint32 height,
    const std::function<void(SDL_GPUCommandBuffer*, SDL_GPUTexture*)>& draw);

}  // namespace gpu
