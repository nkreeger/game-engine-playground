#include "engine/geometry.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

constexpr Rect kBox{.x = 10, .y = 10, .w = 10, .h = 10};

TEST(OverlapsTest, NeedsOverlapOnBothAxes) {
  EXPECT_TRUE(overlaps(kBox, {.x = 15, .y = 15, .w = 10, .h = 10}));
  EXPECT_FALSE(overlaps(kBox, {.x = 15, .y = 30, .w = 10, .h = 10}));
  EXPECT_FALSE(overlaps(kBox, {.x = 30, .y = 15, .w = 10, .h = 10}));
}

TEST(OverlapsTest, ContainmentCountsButSharedEdgesDoNot) {
  EXPECT_TRUE(overlaps(kBox, {.x = 12, .y = 12, .w = 2, .h = 2}));
  EXPECT_FALSE(overlaps(kBox, {.x = 20, .y = 10, .w = 10, .h = 10}));
}

TEST(FitInsideTest, KeepsProportionsAndCenters) {
  const Rect wide = fit_inside({100, 50}, {400, 100});
  EXPECT_EQ(wide.x, 100);
  EXPECT_EQ(wide.y, 0);
  EXPECT_EQ(wide.w, 200);
  EXPECT_EQ(wide.h, 100);
  const Rect tall = fit_inside({100, 50}, {100, 100});
  EXPECT_EQ(tall.y, 25);
  EXPECT_EQ(tall.h, 50);
}

TEST(ExpandViewTest, ShowsMoreInsteadOfBlackBars) {
  constexpr Vec2 kBase{960, 540};
  constexpr Vec2 kMost{1300, 900};
  const Vec2 same = expand_view(kBase, kMost, {1920, 1080});
  EXPECT_FLOAT_EQ(same.x, 960);
  EXPECT_FLOAT_EQ(same.y, 540);
  const Vec2 wide = expand_view(kBase, kMost, {2160, 1080});
  EXPECT_FLOAT_EQ(wide.x, 1080);
  EXPECT_FLOAT_EQ(wide.y, 540);
  const Vec2 squarer = expand_view(kBase, kMost, {1600, 1200});
  EXPECT_FLOAT_EQ(squarer.x, 960);
  EXPECT_FLOAT_EQ(squarer.y, 720);
  EXPECT_FLOAT_EQ(expand_view(kBase, kMost, {5000, 1000}).x, 1300);
}

}  // namespace
}  // namespace engine
