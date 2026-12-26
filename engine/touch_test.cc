#include "engine/touch.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

TEST(TouchStickTest, PointsFromWhereTheFingerLanded) {
  TouchStick stick;
  stick.down(1, {300, 200}, 0);
  EXPECT_EQ(stick.direction().x, 0);
  stick.move(1, {300, 200 - TouchStick::kRadius});
  EXPECT_FLOAT_EQ(stick.direction().x, 0);
  EXPECT_FLOAT_EQ(stick.direction().y, -1);

  // Halfway is slower.
  stick.move(1, {330, 200});
  EXPECT_GT(stick.direction().x, 0.2f);
  EXPECT_LT(stick.direction().x, 0.8f);
}

TEST(TouchStickTest, TrailsAlongSoThatTurningBackIsQuick) {
  TouchStick stick;
  stick.down(1, {100, 100}, 0);
  stick.move(1, {500, 100});
  EXPECT_FLOAT_EQ(stick.center().x, 500 - TouchStick::kRadius);
  // Far to the right of where it landed, but left of the stick's center.
  stick.move(1, {380, 100});
  EXPECT_LT(stick.direction().x, 0);
}

TEST(TouchStickTest, OnlyQuickStillTouchesAreTaps) {
  TouchStick stick;
  stick.down(1, {100, 100}, 5);
  stick.move(1, {103, 101});
  EXPECT_TRUE(stick.up(1, 5.1));

  stick.down(1, {100, 100}, 6);
  EXPECT_FALSE(stick.up(1, 7)) << "too long";

  stick.down(1, {100, 100}, 8);
  stick.move(1, {160, 100});
  stick.move(1, {100, 100});
  EXPECT_FALSE(stick.up(1, 8.1)) << "moved, even though it came back";
}

TEST(TouchStickTest, OtherFingersDontDisturbIt) {
  TouchStick stick;
  stick.down(1, {100, 100}, 0);
  stick.move(1, {200, 100});
  stick.down(2, {700, 300}, 0);
  stick.move(2, {700, 100});
  EXPECT_FALSE(stick.up(2, 0.1));
  EXPECT_FLOAT_EQ(stick.direction().x, 1);
}

}  // namespace
}  // namespace engine
