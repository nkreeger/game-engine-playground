#pragma once

#include "engine/app.h"

namespace game {

// A square you drive: arrows or WASD to move, space to change color.
class PlayerSquare : public engine::Game {
 public:
  PlayerSquare(float world_width, float world_height)
      : limit_{world_width - kSize, world_height - kSize},
        position_{limit_.x / 2, limit_.y / 2},
        previous_(position_) {}

  void update(const engine::Input& input, double dt) override;
  void render(engine::Renderer& renderer, double alpha) override;

  float x() const { return position_.x; }
  float y() const { return position_.y; }
  int color_index() const { return color_index_; }

 private:
  struct Point {
    float x;
    float y;
  };

  static constexpr float kSize = 60;
  static constexpr float kSpeed = 450;  // Units per second.

  Point limit_;  // Furthest the top-left corner may go.
  Point position_;
  Point previous_;
  int color_index_ = 0;
};

}  // namespace game
