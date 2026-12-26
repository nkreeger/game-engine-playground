#pragma once

#include <algorithm>
#include <chrono>

namespace engine {

// Converts irregular frame times into a whole number of equal simulation steps.
//
// Think of it as a bucket: each frame pours in the real time that passed, and
// each simulation step scoops out exactly `step`. The leftover stays in the
// bucket for next frame, so no time is lost.
class FixedTimestep {
 public:
  using Duration = std::chrono::nanoseconds;

  // `max_frame` caps how much time one frame may add. Without it, a long stall
  // (a breakpoint, a dragged window) demands a burst of catch-up steps, which
  // can take so long that the next frame needs even more: the "spiral of death".
  explicit FixedTimestep(Duration step,
                         Duration max_frame = std::chrono::milliseconds(250))
      : step_(step), max_frame_(max_frame) {}

  // Adds a frame's elapsed time; returns how many steps to simulate now.
  int advance(Duration frame_time) {
    accumulated_ += std::clamp(frame_time, Duration::zero(), max_frame_);
    const auto steps = accumulated_ / step_;
    accumulated_ %= step_;
    return static_cast<int>(steps);
  }

  // How far we are into the next, not yet simulated step, in [0, 1).
  // Rendering uses this to blend between the last two simulated states.
  double alpha() const {
    return static_cast<double>(accumulated_.count()) /
           static_cast<double>(step_.count());
  }

  double step_seconds() const {
    return std::chrono::duration<double>(step_).count();
  }

 private:
  Duration step_;
  Duration max_frame_;
  Duration accumulated_{0};
};

}  // namespace engine
