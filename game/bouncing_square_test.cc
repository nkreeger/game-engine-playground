#include "game/bouncing_square.h"

#include <gtest/gtest.h>

namespace game {
namespace {

// Because update() takes a fixed dt and never touches the clock or the screen,
// we can test game logic without opening a window.
TEST(BouncingSquareTest, MovesAtItsVelocity) {
  BouncingSquare square(960, 540);
  for (int i = 0; i < 60; ++i) square.update({}, 1.0 / 60);
  EXPECT_NEAR(square.x(), 400, 0.01);
}

TEST(BouncingSquareTest, StaysInsideTheWorldAndTurnsAround) {
  BouncingSquare square(960, 540);
  bool moved_left = false;
  for (int i = 0; i < 600; ++i) {
    const float before = square.x();
    square.update({}, 1.0 / 60);
    EXPECT_GE(square.x(), 0);
    EXPECT_LE(square.x(), 900);
    moved_left |= square.x() < before;
  }
  EXPECT_TRUE(moved_left);
}

}  // namespace
}  // namespace game
