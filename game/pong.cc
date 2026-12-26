#include "game/pong.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace game {
namespace {

using engine::Key;
using engine::Rect;
using engine::Vec2;

constexpr float kPlayerSpeed = 480;
constexpr float kComputerSpeed = 300;  // The difficulty knob.
constexpr float kServeSpeed = 420;
constexpr float kSpeedUpPerHit = 1.05f;
constexpr float kMaxBounceAngle = 0.96f;  // Radians, about 55 degrees.
constexpr float kPaddleTravel = Pong::kHeight - Pong::kPaddleHeight;

Rect player_rect(float y) {
  return {.x = Pong::kPaddleMargin,
          .y = y,
          .w = Pong::kPaddleWidth,
          .h = Pong::kPaddleHeight};
}

Rect computer_rect(float y) {
  return {.x = Pong::kWidth - Pong::kPaddleMargin - Pong::kPaddleWidth,
          .y = y,
          .w = Pong::kPaddleWidth,
          .h = Pong::kPaddleHeight};
}

Rect ball_rect(Vec2 position) {
  return {.x = position.x,
          .y = position.y,
          .w = Pong::kBallSize,
          .h = Pong::kBallSize};
}

Vec2 from_angle(float direction, float angle, float speed) {
  return {direction * speed * std::cos(angle), speed * std::sin(angle)};
}

// Real physics would mirror the ball's angle. Pong instead picks the angle from
// where the ball struck the paddle, which is what lets players aim.
Vec2 bounce(const Rect& ball, const Rect& paddle, Vec2 velocity,
            float direction) {
  const float ball_center = ball.y + ball.h / 2;
  const float paddle_center = paddle.y + paddle.h / 2;
  const float reach = (paddle.h + ball.h) / 2;
  const float offset = (ball_center - paddle_center) / reach;  // -1 to 1
  const float speed =
      std::min(std::hypot(velocity.x, velocity.y) * kSpeedUpPerHit,
               Pong::kMaxBallSpeed);
  return from_angle(direction, offset * kMaxBounceAngle, speed);
}

}  // namespace

void Pong::update(const engine::Input& input, double dt_seconds) {
  const float dt = static_cast<float>(dt_seconds);
  previous_ = state_;

  switch (state_.phase) {
    case Phase::kServing:
      move_player(input, dt);
      if (input.pressed(Key::kSpace)) serve();
      break;
    case Phase::kPlaying:
      move_player(input, dt);
      move_computer(dt);
      move_ball(dt);
      break;
    case Phase::kGameOver:
      if (input.pressed(Key::kSpace)) *this = Pong();
      break;
  }
}

void Pong::move_player(const engine::Input& input, float dt) {
  const bool up = input.held(Key::kUp) || input.held(Key::kW);
  const bool down = input.held(Key::kDown) || input.held(Key::kS);
  const float direction = static_cast<float>(down) - static_cast<float>(up);
  state_.player_y = std::clamp(state_.player_y + direction * kPlayerSpeed * dt,
                               0.0f, kPaddleTravel);
}

// Follow the ball as it approaches, otherwise drift back to the middle. It is
// beatable only because its speed is limited: a steep shot outruns it.
void Pong::move_computer(float dt) {
  const bool approaching = state_.ball_velocity.x > 0;
  const float target =
      approaching ? state_.ball.y + kBallSize / 2 - kPaddleHeight / 2
                  : kPaddleTravel / 2;
  // Clamping the step to the remaining distance avoids jittering around it.
  const float max_step = kComputerSpeed * dt;
  const float step =
      std::clamp(target - state_.computer_y, -max_step, max_step);
  state_.computer_y = std::clamp(state_.computer_y + step, 0.0f, kPaddleTravel);
}

void Pong::move_ball(float dt) {
  Vec2& ball = state_.ball;
  Vec2& velocity = state_.ball_velocity;
  ball.x += velocity.x * dt;
  ball.y += velocity.y * dt;

  // Top and bottom walls. Setting the sign, rather than flipping it, means the
  // ball can never get stuck flipping back and forth inside a wall.
  const float floor = kHeight - kBallSize;
  if (ball.y < 0) {
    ball.y = 0;
    velocity.y = std::abs(velocity.y);
  } else if (ball.y > floor) {
    ball.y = floor;
    velocity.y = -std::abs(velocity.y);
  }

  // Paddles. Detection says the shapes overlap; response moves the ball back
  // out to the paddle's face and changes its velocity. Each paddle only reacts
  // to a ball coming toward it, so one hit can't count twice.
  const Rect player = player_rect(state_.player_y);
  const Rect computer = computer_rect(state_.computer_y);
  if (velocity.x < 0 && overlaps(ball_rect(ball), player)) {
    velocity = bounce(ball_rect(ball), player, velocity, +1);
    ball.x = player.x + player.w;
  } else if (velocity.x > 0 && overlaps(ball_rect(ball), computer)) {
    velocity = bounce(ball_rect(ball), computer, velocity, -1);
    ball.x = computer.x - kBallSize;
  }

  if (ball.x + kBallSize < 0) {
    score_point(/*for_player=*/false);
  } else if (ball.x > kWidth) {
    score_point(/*for_player=*/true);
  }
}

void Pong::serve() {
  // Vary the angle by score instead of randomly, so a match is reproducible.
  const int points = state_.player_score + state_.computer_score;
  const float angle = static_cast<float>(points % 3 - 1) * 0.35f;
  const float direction = state_.serve_to_player ? -1.0f : 1.0f;
  state_.ball_velocity = from_angle(direction, angle, kServeSpeed);
  state_.phase = Phase::kPlaying;
}

void Pong::score_point(bool for_player) {
  int& score = for_player ? state_.player_score : state_.computer_score;
  ++score;
  state_.phase =
      score == kWinningScore ? Phase::kGameOver : Phase::kServing;
  state_.serve_to_player = !for_player;  // Whoever lost the point receives.

  const State fresh;
  state_.ball = fresh.ball;
  state_.ball_velocity = fresh.ball_velocity;
  state_.computer_y = fresh.computer_y;
  // These jumped rather than moved, so there is nothing to blend. Without this,
  // render() would draw them streaking across the screen.
  previous_.ball = state_.ball;
  previous_.computer_y = state_.computer_y;
}

void Pong::render(engine::Renderer& renderer, double alpha) {
  constexpr engine::Color kBackground{.r = 24, .g = 26, .b = 38};
  constexpr engine::Color kDim{.r = 70, .g = 75, .b = 100};
  constexpr engine::Color kWhite{.r = 235, .g = 235, .b = 245};
  constexpr engine::Color kPlayer{.r = 255, .g = 170, .b = 60};
  constexpr engine::Color kComputer{.r = 90, .g = 200, .b = 250};

  const float t = static_cast<float>(alpha);
  const auto blend = [t](float from, float to) { return std::lerp(from, to, t); };

  renderer.clear(kBackground);
  for (float y = 10; y < kHeight; y += 30) {
    renderer.fill_rect({.x = kWidth / 2 - 2, .y = y, .w = 4, .h = 15}, kDim);
  }
  renderer.draw_text(std::to_string(state_.player_score),
                     {kWidth / 2 - 90, 30}, 6, kPlayer);
  renderer.draw_text(std::to_string(state_.computer_score),
                     {kWidth / 2 + 90, 30}, 6, kComputer);

  renderer.fill_rect(player_rect(blend(previous_.player_y, state_.player_y)),
                     kPlayer);
  renderer.fill_rect(
      computer_rect(blend(previous_.computer_y, state_.computer_y)), kComputer);

  if (state_.phase == Phase::kGameOver) {
    const bool won = state_.player_score > state_.computer_score;
    renderer.draw_text(won ? "YOU WIN!" : "COMPUTER WINS", {kWidth / 2, 200}, 5,
                       won ? kPlayer : kComputer);
    renderer.draw_text("Space to play again", {kWidth / 2, 400}, 2, kWhite);
    return;
  }
  renderer.fill_rect(ball_rect({blend(previous_.ball.x, state_.ball.x),
                                blend(previous_.ball.y, state_.ball.y)}),
                     kWhite);
  if (state_.phase == Phase::kServing) {
    renderer.draw_text("Space to serve", {kWidth / 2, 400}, 2, kWhite);
  }
}

}  // namespace game
