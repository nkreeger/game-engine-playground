// Shows the sprite scene. Space switches between views, Esc quits.

#include <SDL3/SDL.h>

#include <cstdlib>
#include <string_view>

#include "gpu/sprite.h"

namespace {

const char* title(gpu::SpriteView view) {
  switch (view) {
    case gpu::SpriteView::kNormal: return "Normal";
    case gpu::SpriteView::kNoBlending:
      return "No blending: transparent pixels overwrite the grass";
    case gpu::SpriteView::kSmooth:
      return "Linear sampling: neighboring texture pixels are averaged";
    case gpu::SpriteView::kTextureCoordinates:
      return "Texture coordinates: red is u, green is v";
  }
  return "";
}

bool run(SDL_GPUDevice* device, SDL_Window* window, int max_frames) {
  const auto scene = gpu::SpriteScene::create(
      device, SDL_GetGPUSwapchainTextureFormat(device, window));
  if (!scene) return false;

  auto view = gpu::SpriteView::kNormal;
  SDL_SetWindowTitle(window, title(view));

  for (int frame = 0; max_frames == 0 || frame < max_frames; ++frame) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return true;
      if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
      if (event.key.key == SDLK_ESCAPE) return true;
      if (event.key.key == SDLK_SPACE) {
        view = static_cast<gpu::SpriteView>((static_cast<int>(view) + 1) % 4);
        SDL_SetWindowTitle(window, title(view));
      }
    }

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) return false;
    SDL_GPUTexture* screen = nullptr;
    SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, nullptr,
                                          nullptr);
    if (screen) scene->draw(commands, screen, view);
    SDL_SubmitGPUCommandBuffer(commands);
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  int max_frames = 0;
  if (argc == 3 && std::string_view(argv[1]) == "--frames") {
    max_frames = std::atoi(argv[2]);
  }

  bool ok = false;
  if (SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Window* window = SDL_CreateWindow(
        "", 960, 540, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL,
                                                /*debug_mode=*/true, nullptr);
    if (window && device && SDL_ClaimWindowForGPUDevice(device, window)) {
      ok = run(device, window, max_frames);
      SDL_ReleaseWindowFromGPUDevice(device, window);
    }
    if (!ok) SDL_Log("GPU demo failed: %s", SDL_GetError());
    if (device) SDL_DestroyGPUDevice(device);
    if (window) SDL_DestroyWindow(window);
  }
  SDL_Quit();
  return ok ? 0 : 1;
}
