#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "engine/geometry.h"

namespace engine {

// Turns one finger into a joystick. It appears wherever the finger lands, so
// there is nothing to aim for, and trails along when the finger strays too far.
//
// A quick touch that stays put is a tap instead. Positions are in view units.
class TouchStick {
 public:
  static constexpr float kRadius = 70;

  void down(std::uint64_t finger, Vec2 at, double seconds) {
    if (finger_) return;  // Extra fingers do nothing.
    finger_ = finger;
    center_ = at;
    knob_ = at;
    since_ = seconds;
    moved_ = false;
  }

  void move(std::uint64_t finger, Vec2 at) {
    if (finger != finger_) return;
    knob_ = at;
    const Vec2 offset{knob_.x - center_.x, knob_.y - center_.y};
    const float distance = std::hypot(offset.x, offset.y);
    if (distance > kDeadZone) moved_ = true;
    if (distance > kRadius) {
      const float excess = 1 - kRadius / distance;
      center_.x += offset.x * excess;
      center_.y += offset.y * excess;
    }
  }

  // Returns whether it was a tap.
  bool up(std::uint64_t finger, double seconds) {
    if (finger != finger_) return false;
    finger_.reset();
    return !moved_ && seconds - since_ < kTapSeconds;
  }

  // For when the system takes over, and we may never hear of the finger again.
  void cancel() { finger_.reset(); }

  bool active() const { return finger_.has_value(); }
  Vec2 center() const { return center_; }
  Vec2 knob() const { return knob_; }

  // Where the stick points. The length is 0 to 1: how far it is pushed.
  Vec2 direction() const {
    if (!finger_) return {};
    const Vec2 offset{knob_.x - center_.x, knob_.y - center_.y};
    const float distance = std::hypot(offset.x, offset.y);
    // Fingers are never perfectly still, so ignore the first bit.
    if (distance <= kDeadZone) return {};
    const float strength =
        std::min((distance - kDeadZone) / (kRadius * 0.8f - kDeadZone), 1.0f);
    return {offset.x / distance * strength, offset.y / distance * strength};
  }

 private:
  static constexpr float kDeadZone = 10;
  static constexpr double kTapSeconds = 0.3;

  std::optional<std::uint64_t> finger_;
  Vec2 center_;
  Vec2 knob_;
  double since_ = 0;
  bool moved_ = false;
};

}  // namespace engine
