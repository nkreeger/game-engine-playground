#pragma once

#include <string>

#include "engine/input.h"
#include "engine/renderer.h"

namespace engine {

// What the engine needs from a game. The engine calls the game, not the other
// way around, so the engine never has to know which game it is running.
class Game {
 public:
  virtual ~Game() = default;

  // Called once, before the first update, to load images. Drawing needs a window,
  // so this can't happen in the game's constructor.
  virtual void load(Renderer& /*renderer*/) {}

  // Advances the simulation by exactly `dt` seconds. `dt` never varies.
  // `input` is the keyboard and touch screen as of this update.
  virtual void update(const Input& input, double dt) = 0;

  // Draws the current state. `alpha` in [0, 1) says how far real time has moved
  // past the last update; use it to blend from the previous state to the current.
  virtual void render(Renderer& renderer, double alpha) = 0;

  // The engine stops once this is true.
  virtual bool wants_to_quit() const { return false; }
};

struct AppConfig {
  std::string title = "Game";
  int width = 960;  // In game units; the engine scales these to the window.
  int height = 540;
  // If not 0, a window with other proportions than width x height shows more of
  // the world, up to these, instead of black bars. See Renderer::view().
  int max_width = 0;
  int max_height = 0;
  int updates_per_second = 60;
  // Both are for phones, where drawing more than you need costs heat and battery.
  // 0 means no limit.
  int max_frames_per_second = 0;
  int max_3d_pixels = 0;  // See Scene3D::set_max_pixels.
  bool visible = true;  // Tests turn this off.
  int max_frames = 0;  // Quit after this many frames; 0 means run until closed.
};

// Opens a window and runs `game` until it closes. Returns a process exit code.
int run(const AppConfig& config, Game& game);

}  // namespace engine
