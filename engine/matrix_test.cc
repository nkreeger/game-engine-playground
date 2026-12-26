#include "engine/matrix.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

constexpr float kQuarterTurn = 1.57079633f;

void expect_near(Vec4 actual, Vec4 expected) {
  EXPECT_NEAR(actual.x, expected.x, 1e-5);
  EXPECT_NEAR(actual.y, expected.y, 1e-5);
  EXPECT_NEAR(actual.z, expected.z, 1e-5);
  EXPECT_NEAR(actual.w, expected.w, 1e-5);
}

TEST(MatrixTest, TranslationMovesPointsButNotDirections) {
  expect_near(translation(1, 2, 3) * Vec4{10, 10, 10, 1}, {11, 12, 13, 1});
  expect_near(translation(1, 2, 3) * Vec4{10, 10, 10, 0}, {10, 10, 10, 0});
}

TEST(MatrixTest, Rotates) {
  expect_near(rotation_y(kQuarterTurn) * Vec4{1, 0, 0, 1}, {0, 0, -1, 1});
  expect_near(rotation_x(kQuarterTurn) * Vec4{0, 1, 0, 1}, {0, 0, 1, 1});
  expect_near(rotation_z(kQuarterTurn) * Vec4{1, 0, 0, 1}, {0, 1, 0, 1});
}

TEST(MatrixTest, ProductsApplyRightToLeft) {
  const Mat4 move = translation(5, 0, 0);
  const Mat4 grow = scaling(2);
  expect_near(move * grow * Vec4{1, 0, 0, 1}, {7, 0, 0, 1});
  expect_near(grow * move * Vec4{1, 0, 0, 1}, {12, 0, 0, 1});
}

TEST(MatrixTest, PerspectiveShrinksWithDistance) {
  const Mat4 lens = perspective(kQuarterTurn, 2, 1, 20);
  const Vec4 close = lens * Vec4{1, 1, 4, 1};
  const Vec4 distant = lens * Vec4{1, 1, 8, 1};
  EXPECT_NEAR(close.y / close.w, 0.25f, 1e-5);
  EXPECT_NEAR(distant.y / distant.w, 0.125f, 1e-5);  // Twice as far, half size.
  EXPECT_NEAR(close.x / close.w, 0.125f, 1e-5);      // The screen is wide.

  const Vec4 nearest = lens * Vec4{0, 0, 1, 1};
  const Vec4 furthest = lens * Vec4{0, 0, 20, 1};
  EXPECT_NEAR(nearest.z / nearest.w, 0, 1e-5);
  EXPECT_NEAR(furthest.z / furthest.w, 1, 1e-5);
}

}  // namespace
}  // namespace engine
