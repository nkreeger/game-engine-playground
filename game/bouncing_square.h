#pragma once

#include "engine/app.h"

namespace game {

// A square that slides back and forth: the smallest thing worth simulating.
class BouncingSquare : public engine::Game {
 public:
  BouncingSquare(float world_width, float world_height)
      : world_width_(world_width), world_height_(world_height) {}

  void update(const engine::Input& input, double dt) override;
  void render(engine::Renderer& renderer, double alpha) override;

  float x() const { return x_; }

 private:
  static constexpr float kSize = 60;

  float world_width_;
  float world_height_;
  float x_ = 0;
  float previous_x_ = 0;  // Where we were one update ago, for blending.
  float velocity_ = 400;  // Units per second.
};

}  // namespace game
