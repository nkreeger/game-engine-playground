#include "game/player_square.h"

#include <gtest/gtest.h>

#include <cmath>

namespace game {
namespace {

using engine::Input;
using engine::Key;

constexpr double kDt = 1.0 / 60;

TEST(PlayerSquareTest, DiagonalIsNoFasterThanStraight) {
  PlayerSquare straight(960, 540);
  PlayerSquare diagonal(960, 540);
  const float x = straight.x();
  const float y = straight.y();

  Input right;
  right.on_key_down(Key::kRight);
  straight.update(right, kDt);

  Input right_down;
  right_down.on_key_down(Key::kRight);
  right_down.on_key_down(Key::kDown);
  diagonal.update(right_down, kDt);

  EXPECT_NEAR(straight.x() - x, 7.5, 0.001);  // 450 units/s for 1/60 s
  EXPECT_NEAR(std::hypot(diagonal.x() - x, diagonal.y() - y), 7.5, 0.001);
}

TEST(PlayerSquareTest, OppositeKeysCancel) {
  PlayerSquare square(960, 540);
  const float x = square.x();
  Input input;
  input.on_key_down(Key::kLeft);
  input.on_key_down(Key::kD);
  square.update(input, kDt);
  EXPECT_EQ(square.x(), x);
}

TEST(PlayerSquareTest, StopsAtTheEdge) {
  PlayerSquare square(960, 540);
  Input input;
  input.on_key_down(Key::kLeft);
  for (int i = 0; i < 300; ++i) square.update(input, kDt);
  EXPECT_EQ(square.x(), 0);
}

TEST(PlayerSquareTest, HoldingSpaceChangesColorOnce) {
  PlayerSquare square(960, 540);
  Input input;
  input.on_key_down(Key::kSpace);
  for (int i = 0; i < 10; ++i) {
    square.update(input, kDt);
    input.end_update();
  }
  EXPECT_EQ(square.color_index(), 1);
}

}  // namespace
}  // namespace game
