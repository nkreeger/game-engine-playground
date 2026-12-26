// The smallest useful Android program: fills the screen with a color, using
// Vulkan. Drag a finger to change it. Proves that the compiler, the packaging,
// the GPU and touch all work, before the game depends on them.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>  // Renames main(), so that SDL's Java code finds it.

#include <cmath>

#include "gpu/device.h"

namespace {

// Whether this GPU can do what the 3D renderer asks for.
void log_capabilities(SDL_GPUDevice* device) {
  const SDL_PropertiesID info = SDL_GetGPUDeviceProperties(device);
  SDL_Log("GPU: %s, driver %s %s",
          SDL_GetStringProperty(info, SDL_PROP_GPU_DEVICE_NAME_STRING, "?"),
          SDL_GetGPUDeviceDriver(device),
          SDL_GetStringProperty(info, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, ""));
  constexpr auto kDepth = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
  constexpr auto kHdr = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
  const auto yes_no = [](bool ok) { return ok ? "yes" : "NO"; };
  SDL_Log("Shadow map: %s",
          yes_no(SDL_GPUTextureSupportsFormat(
              device, kDepth, SDL_GPU_TEXTURETYPE_2D,
              SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                  SDL_GPU_TEXTUREUSAGE_SAMPLER)));
  SDL_Log("HDR target: %s",
          yes_no(SDL_GPUTextureSupportsFormat(
              device, kHdr, SDL_GPU_TEXTURETYPE_2D,
              SDL_GPU_TEXTUREUSAGE_COLOR_TARGET |
                  SDL_GPU_TEXTUREUSAGE_SAMPLER)));
  SDL_Log("4x MSAA: color %s, depth %s",
          yes_no(SDL_GPUTextureSupportsSampleCount(device, kHdr,
                                                   SDL_GPU_SAMPLECOUNT_4)),
          yes_no(SDL_GPUTextureSupportsSampleCount(device, kDepth,
                                                   SDL_GPU_SAMPLECOUNT_4)));
}

bool run(SDL_GPUDevice* device, SDL_Window* window) {
  float hue = 0.55f;
  float brightness = 0.7f;
  bool first_frame = true;
  while (true) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return true;
      if (event.type == SDL_EVENT_FINGER_DOWN ||
          event.type == SDL_EVENT_FINGER_MOTION) {
        hue = event.tfinger.x;  // Both go from 0 to 1 across the screen.
        brightness = 1 - 0.8f * event.tfinger.y;
        if (event.type == SDL_EVENT_FINGER_DOWN) {
          SDL_Log("Touch at %.2f, %.2f", event.tfinger.x, event.tfinger.y);
        }
      }
    }

    if (!gpu::has_surface(window)) {
      SDL_Delay(10);
      continue;
    }

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) return false;
    SDL_GPUTexture* screen = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width,
                                          &height);
    if (screen) {
      const auto channel = [&](float shift) {
        return brightness * (0.5f + 0.5f * std::cos(6.2832f * (hue + shift)));
      };
      SDL_GPUColorTargetInfo color{};
      color.texture = screen;
      color.load_op = SDL_GPU_LOADOP_CLEAR;
      color.store_op = SDL_GPU_STOREOP_STORE;
      color.clear_color = {channel(0), channel(0.33f), channel(0.67f), 1};
      SDL_EndGPURenderPass(
          SDL_BeginGPURenderPass(commands, &color, 1, nullptr));
      if (first_frame) SDL_Log("First frame: %ux%u", width, height);
      first_frame = false;
    } else {
      SDL_Delay(10);  // Nothing to draw on this time.
    }
    SDL_SubmitGPUCommandBuffer(commands);
  }
}

}  // namespace

int main(int /*argc*/, char** /*argv*/) {
  bool ok = false;
  if (SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Window* window = SDL_CreateWindow("Hello", 0, 0, SDL_WINDOW_FULLSCREEN);
    SDL_GPUDevice* device = gpu::create_device(/*debug=*/false);
    if (window && device && SDL_ClaimWindowForGPUDevice(device, window)) {
      log_capabilities(device);
      ok = run(device, window);
      SDL_ReleaseWindowFromGPUDevice(device, window);
    }
    if (!ok) SDL_Log("Hello failed: %s", SDL_GetError());
    if (device) SDL_DestroyGPUDevice(device);
    if (window) SDL_DestroyWindow(window);
  }
  SDL_Quit();
  return ok ? 0 : 1;
}
