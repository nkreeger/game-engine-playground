#pragma once

#include <cmath>

#include "engine/geometry.h"
#include "engine/input.h"

namespace game {

// The direction held on the arrow keys or WASD: a vector of length 1, or zero.
// Without keys, the touch stick, which can also be pushed only partway.
inline engine::Vec2 move_direction(const engine::Input& input) {
  using engine::Key;
  const auto axis = [&](Key less, Key less_alt, Key more, Key more_alt) {
    return static_cast<float>(input.held(more) || input.held(more_alt)) -
           static_cast<float>(input.held(less) || input.held(less_alt));
  };
  const float x = axis(Key::kLeft, Key::kA, Key::kRight, Key::kD);
  const float y = axis(Key::kUp, Key::kW, Key::kDown, Key::kS);

  // Right + down is (1, 1), whose length is 1.41. Scale it back to length 1, or
  // moving diagonally would be 41% faster.
  const float length = std::hypot(x, y);
  if (length == 0) return input.stick();
  return {x / length, y / length};
}

}  // namespace game
