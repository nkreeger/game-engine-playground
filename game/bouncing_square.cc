#include "game/bouncing_square.h"

#include <algorithm>
#include <cmath>

namespace game {

void BouncingSquare::update(const engine::Input&, double dt) {
  previous_x_ = x_;
  x_ += velocity_ * static_cast<float>(dt);

  const float right_limit = world_width_ - kSize;
  if (x_ < 0 || x_ > right_limit) {
    x_ = std::clamp(x_, 0.0f, right_limit);
    velocity_ = -velocity_;
  }
}

void BouncingSquare::render(engine::Renderer& renderer, double alpha) {
  // Draw between the last two states. Try replacing this with plain `x_` and
  // lowering updates_per_second to 10 in main.cc to see what blending buys us.
  const float x = std::lerp(previous_x_, x_, static_cast<float>(alpha));

  renderer.clear({.r = 24, .g = 26, .b = 38});
  renderer.fill_rect(
      {.x = x, .y = (world_height_ - kSize) / 2, .w = kSize, .h = kSize},
      {.r = 255, .g = 170, .b = 60});
}

}  // namespace game
