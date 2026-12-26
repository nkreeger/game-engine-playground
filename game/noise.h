#pragma once

#include <cmath>
#include <cstdint>

namespace game {

// A random number from 0 to 1 that is always the same for the same input.
inline float random_at(int x, int y, int salt = 0) {
  auto h = static_cast<std::uint32_t>(x) * 374761393u +
           static_cast<std::uint32_t>(y) * 668265263u +
           static_cast<std::uint32_t>(salt) * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return static_cast<float>(h & 0xffffffu) / 16777215.0f;
}

// Random but smooth, from 0 to 1: random values at whole numbers, blended in
// between. Divide the input by the size you want the bumps to have.
inline float smooth_noise(float x, float y, int salt = 0) {
  const float cell_x = std::floor(x);
  const float cell_y = std::floor(y);
  const auto ease = [](float t) { return t * t * (3 - 2 * t); };
  const float tx = ease(x - cell_x);
  const float ty = ease(y - cell_y);
  const int ix = static_cast<int>(cell_x);
  const int iy = static_cast<int>(cell_y);
  return std::lerp(
      std::lerp(random_at(ix, iy, salt), random_at(ix + 1, iy, salt), tx),
      std::lerp(random_at(ix, iy + 1, salt), random_at(ix + 1, iy + 1, salt), tx),
      ty);
}

}  // namespace game
