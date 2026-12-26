// Shows the triangle. Space switches between ways of looking at the pipeline.
//
// This is deliberately separate from engine/ for now: everything is out in the
// open so the whole path to the screen can be read top to bottom.

#include <SDL3/SDL.h>

#include <cstdlib>
#include <memory>
#include <string_view>

#include "gpu/triangle.h"

namespace {

enum class View { kSolid, kWireframe, kBigPixels };

const char* title(View view) {
  switch (view) {
    case View::kSolid: return "Solid: colors blended between the corners";
    case View::kWireframe: return "Wireframe: what the vertex shader produced";
    case View::kBigPixels: return "Big pixels: what the rasterizer chose";
  }
  return "";
}

// A tiny image to draw into. Enlarging it makes single pixels visible.
constexpr Uint32 kTinyWidth = 48;
constexpr Uint32 kTinyHeight = 27;

SDL_GPUTexture* create_tiny_target(SDL_GPUDevice* device,
                                   SDL_GPUTextureFormat format) {
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = kTinyWidth;
  info.height = kTinyHeight;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  return SDL_CreateGPUTexture(device, &info);
}

void enlarge(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* tiny,
             SDL_GPUTexture* screen, Uint32 width, Uint32 height) {
  SDL_GPUBlitInfo blit{};
  blit.source.texture = tiny;
  blit.source.w = kTinyWidth;
  blit.source.h = kTinyHeight;
  blit.destination.texture = screen;
  blit.destination.w = width;
  blit.destination.h = height;
  blit.load_op = SDL_GPU_LOADOP_DONT_CARE;  // We cover every pixel anyway.
  blit.filter = SDL_GPU_FILTER_NEAREST;     // Hard edges, no smoothing.
  SDL_BlitGPUTexture(commands, &blit);
}

bool run(SDL_GPUDevice* device, SDL_Window* window, int max_frames) {
  // The swapchain is the set of images that take turns being on screen.
  const SDL_GPUTextureFormat format =
      SDL_GetGPUSwapchainTextureFormat(device, window);
  const auto triangle = gpu::Triangle::create(device, format);
  if (!triangle) return false;
  SDL_GPUTexture* tiny = create_tiny_target(device, format);
  if (!tiny) return false;

  View view = View::kSolid;
  SDL_SetWindowTitle(window, title(view));

  bool running = true;
  for (int frame = 0; running && (max_frames == 0 || frame < max_frames);
       ++frame) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) running = false;
      if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) continue;
      if (event.key.key == SDLK_ESCAPE) running = false;
      if (event.key.key == SDLK_SPACE) {
        view = static_cast<View>((static_cast<int>(view) + 1) % 3);
        SDL_SetWindowTitle(window, title(view));
      }
    }

    // The CPU never draws. It writes a list of commands, submits the list, and
    // the GPU works through it on its own time.
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) break;

    // Wait for a free screen image. It is null if the window is minimized.
    SDL_GPUTexture* screen = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width,
                                          &height);
    if (screen) {
      switch (view) {
        case View::kSolid:
          triangle->draw(commands, screen, gpu::Fill::kSolid);
          break;
        case View::kWireframe:
          triangle->draw(commands, screen, gpu::Fill::kWireframe);
          break;
        case View::kBigPixels:
          triangle->draw(commands, tiny, gpu::Fill::kSolid);
          enlarge(commands, tiny, screen, width, height);
          break;
      }
    }
    SDL_SubmitGPUCommandBuffer(commands);
  }

  SDL_ReleaseGPUTexture(device, tiny);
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
    // Debug mode checks how we use the API and reports mistakes.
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
