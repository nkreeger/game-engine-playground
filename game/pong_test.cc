#include "game/pong.h"

#include <gtest/gtest.h>

#include <cmath>

namespace game {
namespace {

using engine::Input;
using engine::Key;
using Phase = Pong::Phase;

constexpr double kDt = 1.0 / 60;
constexpr float kPlayerFace = Pong::kPaddleMargin + Pong::kPaddleWidth;

Input press(Key key) {
  Input input;
  input.on_key_down(key);
  return input;
}

// Mid-rally, with the ball about to reach the player's paddle.
Pong::State incoming_ball(float ball_y, float speed) {
  Pong::State state;
  state.phase = Phase::kPlaying;
  state.ball = {kPlayerFace + 2, ball_y};
  state.ball_velocity = {-speed, 0};
  return state;
}

TEST(PongTest, BallWaitsForServe) {
  Pong pong;
  const float x = pong.state().ball.x;
  pong.update({}, kDt);
  EXPECT_EQ(pong.state().ball.x, x);

  pong.update(press(Key::kSpace), kDt);
  EXPECT_EQ(pong.state().phase, Phase::kPlaying);
  pong.update({}, kDt);
  EXPECT_LT(pong.state().ball.x, x);
}

TEST(PongTest, HitPositionDecidesTheAngle) {
  const float center = (Pong::kHeight - Pong::kBallSize) / 2;
  Pong high(incoming_ball(center - 30, 500));
  Pong middle(incoming_ball(center, 500));
  Pong low(incoming_ball(center + 30, 500));
  for (Pong* pong : {&high, &middle, &low}) {
    pong->update({}, kDt);
    EXPECT_GT(pong->state().ball_velocity.x, 0);
  }
  EXPECT_LT(high.state().ball_velocity.y, 0);
  EXPECT_NEAR(middle.state().ball_velocity.y, 0, 0.01);
  EXPECT_GT(low.state().ball_velocity.y, 0);
}

// A fast ball can jump clean over a thin paddle between two updates, which is
// called tunneling. Check that our top speed can't, from any starting offset.
TEST(PongTest, FastestBallNeverTunnels) {
  for (float offset = 0; offset < 16; offset += 0.25f) {
    Pong::State state = incoming_ball(260, Pong::kMaxBallSpeed);
    state.ball.x = kPlayerFace + offset;
    Pong pong(state);
    for (int i = 0; i < 3; ++i) pong.update({}, kDt);
    EXPECT_GT(pong.state().ball_velocity.x, 0) << "offset " << offset;
  }
}

TEST(PongTest, MissGivesTheComputerAPoint) {
  Pong pong(incoming_ball(10, 500));  // Paddle is in the middle, ball at top.
  for (int i = 0; i < 60; ++i) pong.update({}, kDt);
  EXPECT_EQ(pong.state().computer_score, 1);
  EXPECT_EQ(pong.state().phase, Phase::kServing);
}

TEST(PongTest, LastPointEndsTheMatchAndSpaceRestarts) {
  Pong::State state = incoming_ball(10, 500);
  state.computer_score = Pong::kWinningScore - 1;
  Pong pong(state);
  for (int i = 0; i < 60; ++i) pong.update({}, kDt);
  EXPECT_EQ(pong.state().phase, Phase::kGameOver);

  pong.update(press(Key::kSpace), kDt);
  EXPECT_EQ(pong.state().phase, Phase::kServing);
  EXPECT_EQ(pong.state().computer_score, 0);
}

// Plays a whole match in milliseconds, as a player who aims away from the
// computer. Guards against tuning the opponent until it is unbeatable.
TEST(PongTest, ComputerCanBeBeaten) {
  Pong pong;
  for (int i = 0; i < 60 * 600 && pong.state().phase != Phase::kGameOver; ++i) {
    const Pong::State& s = pong.state();
    const bool computer_is_high =
        s.computer_y + Pong::kPaddleHeight / 2 < Pong::kHeight / 2;
    const float aim = computer_is_high ? -35.0f : 35.0f;
    const float target =
        s.ball.y + Pong::kBallSize / 2 - Pong::kPaddleHeight / 2 + aim;

    Input input;
    if (s.phase == Phase::kServing) input.on_key_down(Key::kSpace);
    if (target < s.player_y - 5) input.on_key_down(Key::kUp);
    if (target > s.player_y + 5) input.on_key_down(Key::kDown);
    pong.update(input, kDt);
  }
  EXPECT_EQ(pong.state().phase, Phase::kGameOver);
  EXPECT_EQ(pong.state().player_score, Pong::kWinningScore)
      << "computer scored " << pong.state().computer_score;
}

}  // namespace
}  // namespace game
