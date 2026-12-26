// Measures one draw call against one per sprite, without a window or VSync.
// Run optimized: bazel run -c opt //gpu:batch_benchmark

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <vector>

#include "gpu/sprite_batch.h"

namespace {

constexpr int kFrames = 60;
constexpr auto kFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

double median(std::vector<double> values) {
  std::ranges::sort(values);
  return values[values.size() / 2];
}

double ms_since(Uint64 start) {
  return static_cast<double>(SDL_GetTicksNS() - start) / 1e6;
}

bool measure(SDL_GPUDevice* device, gpu::SpriteBatch& batch, int sheet,
             SDL_GPUTexture* target, int sprites, gpu::DrawMode mode) {
  std::vector<double> cpu;
  std::vector<double> total;
  for (int frame = 0; frame < kFrames; ++frame) {
    const Uint64 start = SDL_GetTicksNS();
    for (int i = 0; i < sprites; ++i) {
      batch.add(sheet, {.x = 0, .y = 32, .w = 16, .h = 16},
                {.x = static_cast<float>(i * 37 % 944),
                 .y = static_cast<float>(i * 53 % 524),
                 .w = 16,
                 .h = 16});
    }
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands || !batch.flush(commands, target, {960, 540}, {960, 540}, mode)) {
      return false;
    }
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (!fence) return false;
    cpu.push_back(ms_since(start));
    SDL_WaitForGPUFences(device, true, &fence, 1);
    total.push_back(ms_since(start));
    SDL_ReleaseGPUFence(device, fence);
  }
  std::printf("%8d  %-10s  %8.3f  %12.3f\n", sprites,
              mode == gpu::DrawMode::kBatched ? "batched" : "one by one",
              median(cpu), median(total));
  return true;
}

}  // namespace

int main() {
  bool ok = false;
  if (SDL_Init(SDL_INIT_VIDEO)) {
    SDL_GPUDevice* device =
        SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
    if (device) {
      SDL_GPUTextureCreateInfo info{};
      info.format = kFormat;
      info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
      info.width = 960;
      info.height = 540;
      info.layer_count_or_depth = 1;
      info.num_levels = 1;
      SDL_GPUTexture* target = SDL_CreateGPUTexture(device, &info);
      auto batch = gpu::SpriteBatch::create(device, kFormat);
      const auto sheet =
          batch ? batch->load_texture("assets/sprites.png") : std::nullopt;
      ok = target && sheet;
      std::printf(" sprites  mode          CPU ms  until GPU done ms\n");
      for (const int sprites : {100, 1000, 10000, 100000}) {
        for (const auto mode :
             {gpu::DrawMode::kBatched, gpu::DrawMode::kOneByOne}) {
          ok = ok && measure(device, *batch, *sheet, target, sprites, mode);
        }
      }
      batch.reset();
      if (target) SDL_ReleaseGPUTexture(device, target);
      SDL_DestroyGPUDevice(device);
    }
    if (!ok) SDL_Log("Benchmark failed: %s", SDL_GetError());
  }
  SDL_Quit();
  return ok ? 0 : 1;
}
