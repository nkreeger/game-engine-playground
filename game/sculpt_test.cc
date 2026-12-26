#include "game/sculpt.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>

namespace game {
namespace {

constexpr engine::Vec3 kRed{1, 0, 0};
constexpr engine::Vec3 kBlue{0, 0, 1};

TEST(SculptTest, OneLumpIsABall) {
  const std::array<Lump, 1> ball{{{{1, 2, 3}, {1, 2, 3}, 5, 5, kRed}}};
  const engine::Mesh mesh = sculpt(ball, 0.7f, 1);
  ASSERT_GT(mesh.vertices.size(), 100u);
  for (const engine::MeshVertex& v : mesh.vertices) {
    const float x = v.position.x - 1;
    const float y = v.position.y - 2;
    const float z = v.position.z - 3;
    EXPECT_NEAR(std::hypot(x, y, z), 5, 0.2);
    EXPECT_NEAR((x * v.normal.x + y * v.normal.y + z * v.normal.z) / 5, 1, 0.05);
    EXPECT_EQ(v.color.x, 1);
  }
}

TEST(SculptTest, TheSurfaceHasNoHoles) {
  const std::array<Lump, 2> bone{{{{0, 0, 0}, {10, 1, 0}, 3, 2, kRed},
                                  {{10, 1, 0}, {12, 6, 2}, 2, 3, kBlue}}};
  const engine::Mesh mesh = sculpt(bone, 0.8f, 1.5f);
  // Every side of a triangle must be shared with a neighbor.
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> sides;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    for (std::size_t j = 0; j < 3; ++j) {
      const auto a = mesh.indices[i + j];
      const auto b = mesh.indices[i + (j + 1) % 3];
      ++sides[std::minmax(a, b)];
    }
  }
  for (const auto& [side, count] : sides) ASSERT_EQ(count % 2, 0);
}

TEST(SculptTest, SoftLumpsMeltTogether) {
  // Two balls that almost touch.
  const auto thickness_in_between = [](float softness) {
    const std::array<Lump, 2> balls{{{{-4, 0, 0}, {-4, 0, 0}, 3.9f, 3.9f, kRed},
                                     {{4, 0, 0}, {4, 0, 0}, 3.9f, 3.9f, kBlue}}};
    float highest = 0;
    for (const engine::MeshVertex& v : sculpt(balls, 0.5f, softness).vertices) {
      if (std::abs(v.position.x) < 0.5f) {
        highest = std::max(highest, v.position.y);
      }
    }
    return highest;
  };
  EXPECT_GT(thickness_in_between(4), thickness_in_between(0.1f) + 0.5f);
}

}  // namespace
}  // namespace game
