#include "engine/input.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

TEST(InputTest, PressIsSeenByOneUpdateButHeldPersists) {
  Input input;
  input.on_key_down(Key::kSpace);
  EXPECT_TRUE(input.pressed(Key::kSpace));
  EXPECT_TRUE(input.held(Key::kSpace));

  input.end_update();
  EXPECT_FALSE(input.pressed(Key::kSpace));
  EXPECT_TRUE(input.held(Key::kSpace));
}

TEST(InputTest, OsKeyRepeatIsNotANewPress) {
  Input input;
  input.on_key_down(Key::kSpace);
  input.end_update();
  input.on_key_down(Key::kSpace);
  EXPECT_FALSE(input.pressed(Key::kSpace));
}

// Down and up can both arrive before the next update runs. `held` alone would
// miss the tap completely.
TEST(InputTest, QuickTapBetweenUpdatesIsNotLost) {
  Input input;
  input.on_key_down(Key::kSpace);
  input.on_key_up(Key::kSpace);
  EXPECT_FALSE(input.held(Key::kSpace));
  EXPECT_TRUE(input.pressed(Key::kSpace));
  EXPECT_TRUE(input.released(Key::kSpace));
}

TEST(InputTest, KeysAreIndependent) {
  Input input;
  input.on_key_down(Key::kLeft);
  EXPECT_FALSE(input.held(Key::kRight));
}

}  // namespace
}  // namespace engine
