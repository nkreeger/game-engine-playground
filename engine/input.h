#pragma once

#include <bitset>
#include <cstddef>

#include "engine/geometry.h"

namespace engine {

// Physical key positions, so WASD is the same cluster on every keyboard layout.
enum class Key {
  kLeft,
  kRight,
  kUp,
  kDown,
  kW,
  kA,
  kS,
  kD,
  kSpace,
  kTab,
  kCount,  // Not a key; the number of keys above.
};

// The keyboard and touch screen as seen by one simulation update.
//
// There are two kinds of question. "Is it down?" is a state and suits movement.
// "Did it just go down?" is an event and suits jumping or toggling: it must be
// answered yes exactly once per physical press.
class Input {
 public:
  bool held(Key key) const { return held_[index(key)]; }
  bool pressed(Key key) const { return pressed_[index(key)]; }
  bool released(Key key) const { return released_[index(key)]; }

  // Touch screens have no keys. A drag works as a stick that points somewhere,
  // with a length from 0 (not pushed) to 1. Tapped is an event, like pressed.
  Vec2 stick() const { return stick_; }
  // A mouse click counts as a tap too.
  bool tapped() const { return tapped_; }
  Vec2 tapped_at() const { return tapped_at_; }  // In view units.
  // Whether the player is using touch, so that games can say "tap", not "press".
  bool is_touch() const { return is_touch_; }

  // The rest is called by the engine; games only get a const Input.

  void on_key_down(Key key) {
    // The OS repeats key-down while a key is held; only the first one counts.
    if (!held(key)) pressed_.set(index(key));
    held_.set(index(key));
  }

  void on_key_up(Key key) {
    if (held(key)) released_.set(index(key));
    held_.reset(index(key));
  }

  void set_stick(Vec2 stick) { stick_ = stick; }
  void on_tap(Vec2 at = {}) {
    tapped_ = true;
    tapped_at_ = at;
  }
  void set_touch(bool is_touch) { is_touch_ = is_touch; }

  // Forgets presses, releases and taps once an update has seen them. Call this after
  // each update, NOT each frame. A frame may run zero updates, and clearing then
  // would lose the press; it may run several, and not clearing between them
  // would deliver the same press repeatedly.
  void end_update() {
    pressed_.reset();
    released_.reset();
    tapped_ = false;
  }

 private:
  using Keys = std::bitset<static_cast<std::size_t>(Key::kCount)>;

  static constexpr std::size_t index(Key key) {
    return static_cast<std::size_t>(key);
  }

  Keys held_;
  Keys pressed_;
  Keys released_;
  Vec2 stick_;
  bool tapped_ = false;
  Vec2 tapped_at_;
  bool is_touch_ = false;
};

}  // namespace engine
