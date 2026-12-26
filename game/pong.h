#pragma once

#include "engine/app.h"
#include "engine/geometry.h"

namespace game {

// You (left) against the computer (right). First to kWinningScore wins.
class Pong : public engine::Game {
 public:
  static constexpr float kWidth = 960;
  static constexpr float kHeight = 540;
  static constexpr float kPaddleWidth = 14;
  static constexpr float kPaddleHeight = 90;
  static constexpr float kPaddleMargin = 40;  // Gap between paddle and wall.
  static constexpr float kBallSize = 14;
  static constexpr float kMaxBallSpeed = 900;  // Units per second.
  static constexpr int kWinningScore = 5;

  // What the game is doing right now. Each phase has its own rules, and naming
  // them beats juggling flags like `is_playing && !is_over`.
  enum class Phase { kServing, kPlaying, kGameOver };

  // Everything that changes during a match, as one plain value. That makes
  // "remember the previous state" and "start over" simple assignments.
  struct State {
    Phase phase = Phase::kServing;
    float player_y = (kHeight - kPaddleHeight) / 2;  // Top edges.
    float computer_y = (kHeight - kPaddleHeight) / 2;
    engine::Vec2 ball{(kWidth - kBallSize) / 2, (kHeight - kBallSize) / 2};
    engine::Vec2 ball_velocity;
    int player_score = 0;
    int computer_score = 0;
    bool serve_to_player = true;
  };

  Pong() = default;
  explicit Pong(const State& state) : state_(state), previous_(state) {}

  void update(const engine::Input& input, double dt) override;
  void render(engine::Renderer& renderer, double alpha) override;

  const State& state() const { return state_; }

 private:
  void move_player(const engine::Input& input, float dt);
  void move_computer(float dt);
  void move_ball(float dt);
  void serve();
  void score_point(bool for_player);

  State state_;
  State previous_;  // One update ago, for blending in render().
};

}  // namespace game
