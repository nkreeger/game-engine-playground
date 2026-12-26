#include "gpu/shader.h"

#include <string>

namespace gpu {

SDL_GPUShader* load_shader(SDL_GPUDevice* device, const ShaderSource& source) {
  const bool vulkan =
      (SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_SPIRV) != 0;
  std::string path = source.path;
  if (vulkan) {
    path.replace(path.rfind('.'), std::string::npos,
                 std::string(".") + source.entrypoint + ".spv");
  }
  size_t size = 0;
  void* code = SDL_LoadFile(path.c_str(), &size);
  if (!code) return nullptr;

  SDL_GPUShaderCreateInfo info{};
  info.code = static_cast<const Uint8*>(code);
  info.code_size = size;
  info.entrypoint = vulkan ? "main" : source.entrypoint;
  info.format = vulkan ? SDL_GPU_SHADERFORMAT_SPIRV : SDL_GPU_SHADERFORMAT_MSL;
  info.stage = source.stage;
  info.num_samplers = source.textures;
  info.num_uniform_buffers = source.uniform_buffers;
  SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
  SDL_free(code);
  return shader;
}

}  // namespace gpu
