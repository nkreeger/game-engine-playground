#include "engine/fixed_timestep.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

using namespace std::chrono_literals;

TEST(FixedTimestepTest, FastFramesAccumulateUntilAStepIsDue) {
  FixedTimestep timestep(10ms);
  EXPECT_EQ(timestep.advance(4ms), 0);
  EXPECT_EQ(timestep.advance(4ms), 0);
  EXPECT_EQ(timestep.advance(4ms), 1);
  EXPECT_DOUBLE_EQ(timestep.alpha(), 0.2);  // 2ms left over
}

TEST(FixedTimestepTest, SlowFrameRunsSeveralSteps) {
  FixedTimestep timestep(10ms);
  EXPECT_EQ(timestep.advance(35ms), 3);
  EXPECT_DOUBLE_EQ(timestep.alpha(), 0.5);
}

TEST(FixedTimestepTest, LongStallIsClamped) {
  FixedTimestep timestep(10ms, 100ms);
  EXPECT_EQ(timestep.advance(5s), 10);
}

// The property we care about: the display's frame rate does not change how much
// simulation happens.
TEST(FixedTimestepTest, StepCountIsIndependentOfFrameRate) {
  FixedTimestep fast(10ms);
  FixedTimestep slow(10ms);
  int fast_steps = 0;
  int slow_steps = 0;
  for (int i = 0; i < 500; ++i) fast_steps += fast.advance(2ms);
  for (int i = 0; i < 20; ++i) slow_steps += slow.advance(50ms);
  EXPECT_EQ(fast_steps, 100);
  EXPECT_EQ(slow_steps, 100);
}

}  // namespace
}  // namespace engine
