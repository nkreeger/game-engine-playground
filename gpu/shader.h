#pragma once

#include <SDL3/SDL.h>

namespace gpu {

struct ShaderSource {
  // A .metal file, compiled when loaded. On Android, its translation is loaded
  // instead, compiled when we built the app: a.metal's f is in a.f.spv.
  const char* path;
  const char* entrypoint;  // Which function in it to use.
  SDL_GPUShaderStage stage;
  Uint32 textures = 0;  // How many of each the function takes as input.
  Uint32 uniform_buffers = 0;
};

// Returns null on failure; SDL_GetError() says why, including compile errors.
SDL_GPUShader* load_shader(SDL_GPUDevice* device, const ShaderSource& source);

}  // namespace gpu
