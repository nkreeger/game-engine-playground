// Shows two cubes in 3D. Arrows move the camera around, W/S closer and further
// away, P pauses, Space switches between views, Esc quits.

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <string_view>

#include "gpu/cube.h"

namespace {

const char* title(gpu::CubeView view) {
  switch (view) {
    case gpu::CubeView::kLit: return "Lit";
    case gpu::CubeView::kUnlit:
      return "No lighting: the 3D shape disappears";
    case gpu::CubeView::kNoDepthTest:
      return "No depth test: whatever is drawn last covers the rest";
    case gpu::CubeView::kDepth: return "Depth: brighter is nearer";
    case gpu::CubeView::kWireframe:
      return "Wireframe: every triangle, even those facing away";
  }
  return "";
}

void move_camera(gpu::OrbitCamera& camera, float dt) {
  const bool* held = SDL_GetKeyboardState(nullptr);
  const auto axis = [held](SDL_Scancode less, SDL_Scancode more) {
    return static_cast<float>(held[more]) - static_cast<float>(held[less]);
  };
  camera.turn += axis(SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT) * 2 * dt;
  camera.tilt += axis(SDL_SCANCODE_DOWN, SDL_SCANCODE_UP) * 1.5f * dt;
  camera.tilt = std::clamp(camera.tilt, -1.5f, 1.5f);
  camera.distance += axis(SDL_SCANCODE_W, SDL_SCANCODE_S) * 5 * dt;
  camera.distance = std::clamp(camera.distance, 5.0f, 14.0f);
}

bool run(SDL_GPUDevice* device, SDL_Window* window, int max_frames) {
  const auto scene = gpu::CubeScene::create(
      device, SDL_GetGPUSwapchainTextureFormat(device, window));
  if (!scene) return false;

  auto view = gpu::CubeView::kLit;
  SDL_SetWindowTitle(window, title(view));
  gpu::OrbitCamera camera;
  bool paused = false;
  float seconds = 0;
  Uint64 previous = SDL_GetTicksNS();

  for (int frame = 0; max_frames == 0 || frame < max_frames; ++frame) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return true;
      if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
      if (event.key.key == SDLK_ESCAPE) return true;
      if (event.key.key == SDLK_P) paused = !paused;
      if (event.key.key == SDLK_SPACE) {
        view = static_cast<gpu::CubeView>((static_cast<int>(view) + 1) %
                                          gpu::kCubeViews);
        SDL_SetWindowTitle(window, title(view));
      }
    }

    // Nothing here can go wrong with uneven steps, so this demo skips the fixed
    // timestep that the engine uses.
    const Uint64 now = SDL_GetTicksNS();
    const float dt = std::min(static_cast<float>(now - previous) / 1e9f, 0.1f);
    previous = now;
    move_camera(camera, dt);
    if (!paused) seconds += dt;

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) return false;
    SDL_GPUTexture* screen = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width,
                                          &height);
    const bool drawn = !screen || scene->draw(commands, screen, width, height,
                                              seconds, camera, view);
    SDL_SubmitGPUCommandBuffer(commands);
    if (!drawn) return false;
    if (!screen) SDL_Delay(10);  // Minimized: there's no display to wait for.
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
