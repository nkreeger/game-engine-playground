// Fills the screen with bouncing chickens to see how many we can draw.
//
//   Up / Down   twice / half as many
//   Space       switch between one draw call and one per sprite
//   Esc         quit

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "gpu/sprite_batch.h"

namespace {

using engine::Rect;
using engine::Vec2;

constexpr Vec2 kView{960, 540};
constexpr float kSize = 32;
constexpr std::size_t kMaxChickens = 262144;
constexpr Rect kSheetCell{.x = 0, .y = 32, .w = 16, .h = 16};

struct Chicken {
  Vec2 position;
  Vec2 velocity;
};

std::vector<Chicken> make_chickens() {
  std::mt19937 rng{7};
  const auto random = [&](float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(rng);
  };
  std::vector<Chicken> chickens(kMaxChickens);
  for (Chicken& c : chickens) {
    c.position = {random(0, kView.x - kSize), random(0, kView.y - kSize)};
    c.velocity = {random(-120, 120), random(-120, 120)};
  }
  return chickens;
}

void move(float& position, float& velocity, float limit, float dt) {
  position += velocity * dt;
  if (position < 0 || position > limit) {
    position = std::clamp(position, 0.0f, limit);
    velocity = -velocity;
  }
}

double milliseconds(Uint64 nanoseconds) {
  return static_cast<double>(nanoseconds) / 1e6;
}

bool run(SDL_GPUDevice* device, SDL_Window* window, int max_frames) {
  const auto batch = gpu::SpriteBatch::create(
      device, SDL_GetGPUSwapchainTextureFormat(device, window));
  if (!batch) return false;
  const auto sheet = batch->load_texture("assets/sprites.png");
  if (!sheet) return false;

  std::vector<Chicken> chickens = make_chickens();
  std::size_t count = 1024;
  auto mode = gpu::DrawMode::kBatched;

  Uint64 previous = SDL_GetTicksNS();
  Uint64 report_start = previous;
  Uint64 draw_time = 0;  // CPU time spent asking for sprites to be drawn.
  int report_frames = 0;

  for (int frame = 0; max_frames == 0 || frame < max_frames; ++frame) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT) return true;
      if (event.type != SDL_EVENT_KEY_DOWN) continue;
      if (event.key.key == SDLK_ESCAPE) return true;
      if (event.key.key == SDLK_UP) count = std::min(count * 2, kMaxChickens);
      if (event.key.key == SDLK_DOWN) count = std::max<std::size_t>(count / 2, 1);
      if (event.key.key == SDLK_SPACE && !event.key.repeat) {
        mode = mode == gpu::DrawMode::kBatched ? gpu::DrawMode::kOneByOne
                                               : gpu::DrawMode::kBatched;
      }
    }

    // Nothing here affects gameplay, so a simple variable timestep will do.
    const Uint64 now = SDL_GetTicksNS();
    const float dt = std::min(static_cast<float>(now - previous) / 1e9f, 0.1f);
    previous = now;
    for (std::size_t i = 0; i < count; ++i) {
      Chicken& c = chickens[i];
      move(c.position.x, c.velocity.x, kView.x - kSize, dt);
      move(c.position.y, c.velocity.y, kView.y - kSize, dt);
    }

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands) return false;
    SDL_GPUTexture* screen = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width,
                                          &height);
    const Uint64 draw_start = SDL_GetTicksNS();
    if (screen) {
      for (std::size_t i = 0; i < count; ++i) {
        const Chicken& c = chickens[i];
        batch->add(*sheet, kSheetCell,
                   {.x = c.position.x, .y = c.position.y, .w = kSize, .h = kSize},
                   c.velocity.x < 0);
      }
      batch->flush(commands, screen,
                   {static_cast<float>(width), static_cast<float>(height)},
                   kView, mode);
    }
    SDL_SubmitGPUCommandBuffer(commands);
    draw_time += SDL_GetTicksNS() - draw_start;

    ++report_frames;
    if (now - report_start > SDL_NS_PER_SECOND / 2) {
      const double fps = report_frames * 1000 / milliseconds(now - report_start);
      const std::string title =
          std::to_string(count) + " chickens, " +
          (mode == gpu::DrawMode::kBatched ? "1 draw call"
                                           : "1 draw call EACH") +
          ", " + std::to_string(static_cast<int>(fps + 0.5)) + " fps, " +
          std::to_string(milliseconds(draw_time) / report_frames).substr(0, 5) +
          " ms CPU to draw";
      SDL_SetWindowTitle(window, title.c_str());
      report_start = now;
      draw_time = 0;
      report_frames = 0;
    }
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
    SDL_Window* window =
        SDL_CreateWindow("Chickens", 960, 540,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    // Debug mode off: its checks add a cost to every call and would skew this.
    SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL,
                                                /*debug_mode=*/false, nullptr);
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
