#include "engine/app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>

#include "engine/fixed_timestep.h"
#include "engine/touch.h"
#include "gpu/device.h"
#include "gpu/lighting.h"
#include "gpu/scene3d.h"
#include "gpu/sprite_batch.h"

namespace engine {
namespace {

// Ties SDL's C-style create/destroy pairs to C++ scopes, so every return path
// cleans up, in reverse order of creation.
struct SdlSession {
  bool ok = SDL_Init(SDL_INIT_VIDEO);
  ~SdlSession() { SDL_Quit(); }
};
struct WindowDeleter {
  void operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }
};
struct DeviceDeleter {
  void operator()(SDL_GPUDevice* device) const { SDL_DestroyGPUDevice(device); }
};

// Connects a window to the GPU, giving it a swapchain: the set of images that
// take turns being on screen.
class Swapchain {
 public:
  Swapchain(SDL_GPUDevice* device, SDL_Window* window)
      : device_(device),
        window_(window),
        ok_(SDL_ClaimWindowForGPUDevice(device, window)) {}
  ~Swapchain() {
    if (ok_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
  }
  Swapchain(const Swapchain&) = delete;
  Swapchain& operator=(const Swapchain&) = delete;

  bool ok() const { return ok_; }
  SDL_GPUTextureFormat format() const {
    return SDL_GetGPUSwapchainTextureFormat(device_, window_);
  }

 private:
  SDL_GPUDevice* device_;
  SDL_Window* window_;
  bool ok_;
};

int fail(const char* what) {
  SDL_Log("%s failed: %s", what, SDL_GetError());
  return 1;
}

// Translates SDL's keys to ours, so games never see SDL. A scancode names a
// physical position on the keyboard; a keycode names the letter printed there.
std::optional<Key> to_key(SDL_Scancode scancode) {
  switch (scancode) {
    case SDL_SCANCODE_LEFT: return Key::kLeft;
    case SDL_SCANCODE_RIGHT: return Key::kRight;
    case SDL_SCANCODE_UP: return Key::kUp;
    case SDL_SCANCODE_DOWN: return Key::kDown;
    case SDL_SCANCODE_W: return Key::kW;
    case SDL_SCANCODE_A: return Key::kA;
    case SDL_SCANCODE_S: return Key::kS;
    case SDL_SCANCODE_D: return Key::kD;
    case SDL_SCANCODE_SPACE: return Key::kSpace;
    case SDL_SCANCODE_TAB: return Key::kTab;
    default: return std::nullopt;
  }
}

// Sends the frame's batch to the GPU and shows the result.
bool present(SDL_GPUDevice* device, SDL_Window* window, gpu::SpriteBatch& batch,
             gpu::Lighting& lighting, gpu::Scene3D& scene, Vec2 view) {
  if (!gpu::has_surface(window)) {
    batch.discard();
    lighting.discard();
    scene.discard();
    SDL_Delay(10);
    return true;
  }
  SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
  if (!commands) return false;

  // Waits for the display (VSync), so the loop doesn't spin a CPU core.
  SDL_GPUTexture* screen = nullptr;
  Uint32 width = 0;
  Uint32 height = 0;
  if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width,
                                             &height)) {
    SDL_CancelGPUCommandBuffer(commands);
    return false;
  }
  if (!screen) {
    // Nothing to draw on, for instance because the window is minimized. Drop
    // this frame, and sleep a little since there was no display to wait for.
    batch.discard();
    lighting.discard();
    scene.discard();
    SDL_SubmitGPUCommandBuffer(commands);
    SDL_Delay(10);
    return true;
  }
  const Vec2 size{static_cast<float>(width), static_cast<float>(height)};
  const bool drawn = scene.active()
                         ? scene.flush(commands, batch, screen, size, view)
                         : lighting.flush(commands, batch, screen, size, view);
  return SDL_SubmitGPUCommandBuffer(commands) && drawn;
}

// The window, and how the game's view is fitted into it.
struct Screen {
  Vec2 view;
  Vec2 window;
  Rect fitted;  // In window units, as are SDL's events.

  Vec2 to_view(Vec2 at) const {
    return {(at.x - fitted.x) / fitted.w * view.x,
            (at.y - fitted.y) / fitted.h * view.y};
  }
};

Screen measure_screen(const AppConfig& config, SDL_Window* window) {
  int width = 0;
  int height = 0;
  SDL_GetWindowSize(window, &width, &height);
  Screen screen;
  screen.window = {static_cast<float>(std::max(width, 1)),
                   static_cast<float>(std::max(height, 1))};
  const Vec2 base{static_cast<float>(config.width),
                  static_cast<float>(config.height)};
  const Vec2 most{static_cast<float>(std::max(config.max_width, config.width)),
                  static_cast<float>(std::max(config.max_height, config.height))};
  screen.view = expand_view(base, most, screen.window);
  screen.fitted = fit_inside(screen.view, screen.window);
  return screen;
}

// The part of the view without camera holes and such.
Rect safe_area(const Screen& screen, SDL_Window* window) {
  const Rect all{.x = 0, .y = 0, .w = screen.view.x, .h = screen.view.y};
  SDL_Rect safe;
  if (!SDL_GetWindowSafeArea(window, &safe)) return all;
  const Vec2 from = screen.to_view(
      {static_cast<float>(safe.x), static_cast<float>(safe.y)});
  const Vec2 to = screen.to_view({static_cast<float>(safe.x + safe.w),
                                  static_cast<float>(safe.y + safe.h)});
  const Vec2 start{std::max(from.x, 0.0f), std::max(from.y, 0.0f)};
  const Vec2 end{std::min(to.x, all.w), std::min(to.y, all.h)};
  // A phone held sideways has its camera hole at the side. SDL also leaves room at
  // the top for the status bar, even though we hide it, so ignore that. On a
  // squarer, unfolded screen the hole can really be at the top.
  if (screen.window.x > screen.window.y * 1.5f) {
    return {.x = start.x, .y = 0, .w = end.x - start.x, .h = all.h};
  }
  return {.x = start.x, .y = start.y, .w = end.x - start.x, .h = end.y - start.y};
}

void on_finger(const SDL_TouchFingerEvent& finger, const Screen& screen,
               TouchStick& stick, Input& input) {
  // A laptop's trackpad reports fingers too, but those don't point at anything.
  const SDL_TouchDeviceType device = SDL_GetTouchDeviceType(finger.touchID);
  if (device == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE ||
      device == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE) {
    return;
  }
  input.set_touch(true);
  // SDL gives positions from 0 to 1 across the window.
  const Vec2 at = screen.to_view(
      {finger.x * screen.window.x, finger.y * screen.window.y});
  const double seconds = static_cast<double>(finger.timestamp) / 1e9;
  switch (finger.type) {
    case SDL_EVENT_FINGER_DOWN: stick.down(finger.fingerID, at, seconds); break;
    case SDL_EVENT_FINGER_MOTION: stick.move(finger.fingerID, at); break;
    case SDL_EVENT_FINGER_UP:
      if (stick.up(finger.fingerID, seconds)) input.on_tap(at);
      break;
    default: stick.cancel(); break;
  }
}

void draw_stick(const TouchStick& stick, Renderer& renderer) {
  if (!stick.active()) return;
  constexpr Color kWhite{255, 255, 255};
  renderer.fill_circle(stick.center(), TouchStick::kRadius, kWhite, 0.15f);
  renderer.fill_circle(stick.knob(), TouchStick::kRadius * 0.4f, kWhite, 0.4f);
}

// Logs how smoothly the game runs. On a phone there is no other easy way to tell.
class SpeedLog {
 public:
  void add(Uint64 frame_ns) {
    if (frame_ns > SDL_NS_PER_SECOND / 4) return;  // We were in the background.
    total_ += frame_ns;
    slowest_ = std::max(slowest_, frame_ns);
    ++frames_;
    if (total_ < 5 * SDL_NS_PER_SECOND) return;
    SDL_Log("Speed: %.1f frames per second, slowest frame %.1f ms",
            frames_ * 1e9 / static_cast<double>(total_),
            static_cast<double>(slowest_) / 1e6);
    *this = {};
  }

 private:
  Uint64 total_ = 0;
  Uint64 slowest_ = 0;
  int frames_ = 0;
};

// Holds back frames that come faster than the limit.
class FrameLimiter {
 public:
  explicit FrameLimiter(int frames_per_second) : limit_(frames_per_second) {}

  // Call before each frame. Waiting here, before reading input, means that the
  // frame shows what the player did a moment ago, not before the wait.
  void wait(SDL_Window* window) {
    if (limit_ <= 0) return;
    void* surface = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                           SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER,
                                           nullptr);
    if (surface != surface_) {
      surface_ = surface;
      gpu::request_frame_rate(window, limit_);
    }
    // The screen may keep refreshing faster than we asked. Wait a little less than
    // a whole frame; the next refresh then takes care of the rest, exactly.
    const Uint64 shortest = SDL_NS_PER_SECOND / static_cast<Uint64>(limit_) * 9 / 10;
    const Uint64 now = SDL_GetTicksNS();
    if (now - previous_ < shortest) SDL_DelayPrecise(shortest - (now - previous_));
    previous_ = SDL_GetTicksNS();
  }

 private:
  int limit_;
  Uint64 previous_ = 0;
  void* surface_ = nullptr;
};

#ifdef SDL_PLATFORM_ANDROID
constexpr bool kIsPhone = true;
#else
constexpr bool kIsPhone = false;
#endif

// Handles everything the OS has queued. Returns false once the user quits.
bool process_events(const Screen& screen, TouchStick& stick, Input& input) {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_EVENT_QUIT) return false;
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
      return false;
    }
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
      if (const auto key = to_key(event.key.scancode)) {
        event.key.down ? input.on_key_down(*key) : input.on_key_up(*key);
      }
    }
    if (event.type >= SDL_EVENT_FINGER_DOWN &&
        event.type <= SDL_EVENT_FINGER_CANCELED) {
      on_finger(event.tfinger, screen, stick, input);
    }
    // SDL also reports touches as clicks, which would count them twice.
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event.button.button == SDL_BUTTON_LEFT &&
        event.button.which != SDL_TOUCH_MOUSEID) {
      input.on_tap(screen.to_view({event.button.x, event.button.y}));
    }
    if (event.type == SDL_EVENT_DID_ENTER_FOREGROUND) stick.cancel();
  }
  input.set_stick(stick.direction());
  return true;
}

}  // namespace

int run(const AppConfig& config, Game& game) {
  // Which way up a phone may be held. Without this, it could also be upright.
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  SdlSession session;
  if (!session.ok) return fail("SDL_Init");

  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (!config.visible) flags |= SDL_WINDOW_HIDDEN;
  if (kIsPhone) flags |= SDL_WINDOW_FULLSCREEN;
  std::unique_ptr<SDL_Window, WindowDeleter> window(SDL_CreateWindow(
      config.title.c_str(), config.width, config.height, flags));
  if (!window) return fail("SDL_CreateWindow");

  // Extra checking of how we use the GPU, except in optimized (-c opt) builds.
#ifdef NDEBUG
  constexpr bool kDebug = false;
#else
  constexpr bool kDebug = true;
#endif
  std::unique_ptr<SDL_GPUDevice, DeviceDeleter> device(
      gpu::create_device(kDebug));
  if (!device) return fail("Opening the GPU");

  // C++ destroys these in reverse order, which is what the GPU needs: first our
  // textures and pipelines, then the swapchain, then the device.
  const Swapchain swapchain(device.get(), window.get());
  if (!swapchain.ok()) return fail("SDL_ClaimWindowForGPUDevice");
  const auto batch =
      gpu::SpriteBatch::create(device.get(), swapchain.format());
  if (!batch) return fail("SpriteBatch::create");
  const auto lighting = gpu::Lighting::create(device.get(), swapchain.format());
  if (!lighting) return fail("Lighting::create");
  const auto scene = gpu::Scene3D::create(device.get(), swapchain.format());
  if (!scene) return fail("Scene3D::create");
  scene->set_max_pixels(config.max_3d_pixels);

  // Games draw in their own units, whatever the real pixel size.
  Screen screen = measure_screen(config, window.get());
  Renderer renderer(*batch, *lighting, *scene, screen.view);
  game.load(renderer);

  FixedTimestep timestep(
      FixedTimestep::Duration(std::chrono::seconds(1)) /
      config.updates_per_second);

  // The game loop: input, then simulate, then draw.
  Input input;
  input.set_touch(kIsPhone);
  TouchStick stick;
  SpeedLog speed;
  FrameLimiter limiter(config.max_frames_per_second);
  limiter.wait(window.get());
  Uint64 previous = SDL_GetTicksNS();
  int frame = 0;
  while (process_events(screen, stick, input)) {
    const Uint64 now = SDL_GetTicksNS();
    if (kIsPhone) speed.add(now - previous);
    const int steps =
        timestep.advance(std::chrono::nanoseconds(now - previous));
    previous = now;

    for (int i = 0; i < steps; ++i) {
      game.update(input, timestep.step_seconds());
      input.end_update();
    }
    if (game.wants_to_quit()) break;

    screen = measure_screen(config, window.get());
    renderer.set_view(screen.view, safe_area(screen, window.get()));
    game.render(renderer, timestep.alpha());
    draw_stick(stick, renderer);
    if (!present(device.get(), window.get(), *batch, *lighting, *scene,
                 screen.view)) {
      return fail("Drawing a frame");
    }

    if (++frame == config.max_frames) break;
    limiter.wait(window.get());
  }
  return 0;
}

}  // namespace engine
