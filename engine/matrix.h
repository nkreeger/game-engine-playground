#pragma once

#include <array>
#include <cstddef>
#include <cmath>

namespace engine {

// A point has w = 1. A direction has w = 0, so translation leaves it alone.
struct Vec4 {
  float x = 0, y = 0, z = 0, w = 0;
};

// A 4x4 matrix: any mix of moving, turning, scaling and perspective, packed into
// 16 numbers. Stored column by column, which is how Metal reads a float4x4.
//
// x points right, y up, and z away from the viewer.
struct Mat4 {
  std::array<Vec4, 4> columns;
};
static_assert(sizeof(Mat4) == 64);

inline Vec4 operator*(const Mat4& m, Vec4 v) {
  const auto& [a, b, c, d] = m.columns;
  return {a.x * v.x + b.x * v.y + c.x * v.z + d.x * v.w,
          a.y * v.x + b.y * v.y + c.y * v.z + d.y * v.w,
          a.z * v.x + b.z * v.y + c.z * v.z + d.z * v.w,
          a.w * v.x + b.w * v.y + c.w * v.z + d.w * v.w};
}

// Does `second` first, then `first`: read a product from right to left.
inline Mat4 operator*(const Mat4& first, const Mat4& second) {
  Mat4 result{};
  for (std::size_t i = 0; i < 4; ++i) {
    result.columns[i] = first * second.columns[i];
  }
  return result;
}

inline Mat4 translation(float x, float y, float z) {
  return {{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {x, y, z, 1}}}};
}

inline Mat4 scaling(float s) {
  return {{{{s, 0, 0, 0}, {0, s, 0, 0}, {0, 0, s, 0}, {0, 0, 0, 1}}}};
}

// Angles are in radians.
inline Mat4 rotation_x(float angle) {
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  return {{{{1, 0, 0, 0}, {0, c, s, 0}, {0, -s, c, 0}, {0, 0, 0, 1}}}};
}

inline Mat4 rotation_y(float angle) {
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  return {{{{c, 0, -s, 0}, {0, 1, 0, 0}, {s, 0, c, 0}, {0, 0, 0, 1}}}};
}

inline Mat4 rotation_z(float angle) {
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  return {{{{c, s, 0, 0}, {-s, c, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}};
}

// Makes distant things smaller. A matrix can't divide, so this one copies z into
// w, and the GPU then divides x, y and z by w: the "perspective divide".
//
// `aspect` is width / height. After the divide, z is 0 at distance `near` and 1
// at distance `far`; anything outside that range is cut off.
inline Mat4 perspective(float vertical_angle, float aspect, float near,
                        float far) {
  const float zoom = 1 / std::tan(vertical_angle / 2);
  const float depth = far / (far - near);
  return {{{{zoom / aspect, 0, 0, 0},
            {0, zoom, 0, 0},
            {0, 0, depth, 1},
            {0, 0, -near * depth, 0}}}};
}

}  // namespace engine
