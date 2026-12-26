#pragma once

#include <SDL3/SDL.h>

namespace gpu {

// An image in GPU memory. Whoever uploads it releases `handle`.
struct Texture {
  SDL_GPUTexture* handle = nullptr;  // Null if uploading failed.
  float width = 0;
  float height = 0;
  bool smooth = false;  // Blend neighboring pixels when drawn at another size.
};

// Copies an image to the GPU, with the same steps as SpriteScene::upload. On
// failure SDL_GetError() says why.
Texture upload_texture(SDL_GPUDevice* device, SDL_Surface* source);

}  // namespace gpu
