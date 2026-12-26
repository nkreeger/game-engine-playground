#include "engine/camera.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

constexpr Vec2 kWorld{1000, 800};

TEST(CameraTest, TargetAppearsAtTheCenterOfTheScreen) {
  Camera camera{.view = {200, 100}};
  camera.center_on({500, 400}, kWorld);
  const Rect screen = camera.to_screen({.x = 500, .y = 400, .w = 10, .h = 10});
  EXPECT_EQ(screen.x, 100);
  EXPECT_EQ(screen.y, 50);
  EXPECT_EQ(screen.w, 10);
}

TEST(CameraTest, StopsAtTheEdgesOfTheWorld) {
  Camera camera{.view = {200, 100}};
  camera.center_on({0, 0}, kWorld);
  EXPECT_EQ(camera.position.x, 0);
  EXPECT_EQ(camera.position.y, 0);
  camera.center_on({1000, 800}, kWorld);
  EXPECT_EQ(camera.position.x, 800);
  EXPECT_EQ(camera.position.y, 700);
}

TEST(CameraTest, SeesOnlyWhatIsInView) {
  Camera camera{.view = {200, 100}};
  camera.center_on({500, 400}, kWorld);  // Shows x 400-600, y 350-450.
  EXPECT_TRUE(camera.sees({.x = 390, .y = 400, .w = 20, .h = 20}));
  EXPECT_FALSE(camera.sees({.x = 300, .y = 400, .w = 20, .h = 20}));
}

}  // namespace
}  // namespace engine
