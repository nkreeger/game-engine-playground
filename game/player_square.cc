#include "game/player_square.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/movement.h"

namespace game {
namespace {

using engine::Key;

constexpr std::array<engine::Color, 3> kColors{{
    {.r = 255, .g = 170, .b = 60},
    {.r = 90, .g = 200, .b = 250},
    {.r = 180, .g = 120, .b = 255},
}};

}  // namespace

void PlayerSquare::update(const engine::Input& input, double dt) {
  previous_ = position_;

  // Movement asks about state: is the key down right now?
  const engine::Vec2 direction = move_direction(input);
  const float distance = kSpeed * static_cast<float>(dt);
  position_.x = std::clamp(position_.x + direction.x * distance, 0.0f, limit_.x);
  position_.y = std::clamp(position_.y + direction.y * distance, 0.0f, limit_.y);

  // Changing color asks about an event: did the key just go down? Try `held`
  // here to see the difference.
  if (input.pressed(Key::kSpace)) {
    color_index_ = (color_index_ + 1) % static_cast<int>(kColors.size());
  }
}

void PlayerSquare::render(engine::Renderer& renderer, double alpha) {
  const float t = static_cast<float>(alpha);
  renderer.clear({.r = 24, .g = 26, .b = 38});
  renderer.fill_rect({.x = std::lerp(previous_.x, position_.x, t),
                      .y = std::lerp(previous_.y, position_.y, t),
                      .w = kSize,
                      .h = kSize},
                     kColors[static_cast<std::size_t>(color_index_)]);
}

}  // namespace game
