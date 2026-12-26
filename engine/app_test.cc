#include "engine/app.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

namespace engine {
namespace {

void push_key(SDL_EventType type, bool repeat = false) {
  SDL_Event event{};
  event.type = type;
  event.key.scancode = SDL_SCANCODE_SPACE;
  event.key.down = type == SDL_EVENT_KEY_DOWN;
  event.key.repeat = repeat;
  SDL_PushEvent(&event);
}

// Presses space, holds it for a few updates, lets go, then quits.
class KeyScript : public Game {
 public:
  void update(const Input& input, double) override {
    if (++updates_ == 1) push_key(SDL_EVENT_KEY_DOWN);
    if (input.pressed(Key::kSpace)) ++presses;
    if (input.held(Key::kSpace)) {
      ++held_updates;
      push_key(held_updates < 5 ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP, true);
    }
    if (input.released(Key::kSpace)) {
      ++releases;
      SDL_Event quit{};
      quit.type = SDL_EVENT_QUIT;
      SDL_PushEvent(&quit);
    }
  }
  void render(Renderer&, double) override {}

  int presses = 0;
  int releases = 0;
  int held_updates = 0;

 private:
  int updates_ = 0;
};

// Runs the real loop, GPU included, in a window that stays hidden.
TEST(AppTest, DeliversSdlKeyEventsToTheGame) {
  KeyScript game;
  ASSERT_EQ(run({.title = "test", .visible = false}, game), 0);
  EXPECT_EQ(game.presses, 1);
  EXPECT_EQ(game.releases, 1);
  EXPECT_GE(game.held_updates, 5);
}

// Puts a finger in the middle, drags it right, lets go, taps, then quits.
class TouchScript : public Game {
 public:
  void update(const Input& input, double) override {
    switch (++updates_) {
      case 1: push(SDL_EVENT_FINGER_DOWN, 0.5f, 100); break;
      case 5: push(SDL_EVENT_FINGER_MOTION, 0.7f, 200); break;
      case 10: strongest = input.stick().x; break;
      case 11: push(SDL_EVENT_FINGER_UP, 0.7f, 300); break;
      case 15:
        after = input.stick().x;
        push(SDL_EVENT_FINGER_DOWN, 0.5f, 400);
        push(SDL_EVENT_FINGER_UP, 0.5f, 450);
        break;
      case 25: {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        break;
      }
      default: break;
    }
    if (input.tapped()) ++taps;
    touch = input.is_touch();
  }
  void render(Renderer&, double) override {}

  float strongest = 0;
  float after = 1;
  int taps = 0;
  bool touch = false;

 private:
  static void push(SDL_EventType type, float x, Uint64 milliseconds) {
    SDL_Event event{};
    event.type = type;
    event.tfinger.timestamp = SDL_MS_TO_NS(milliseconds);
    event.tfinger.fingerID = 1;
    event.tfinger.x = x;
    event.tfinger.y = 0.5f;
    SDL_PushEvent(&event);
  }

  int updates_ = 0;
};

TEST(AppTest, TurnsFingersIntoAStickAndTaps) {
  TouchScript game;
  ASSERT_EQ(run({.title = "test", .visible = false}, game), 0);
  EXPECT_FLOAT_EQ(game.strongest, 1);
  EXPECT_EQ(game.after, 0);
  EXPECT_EQ(game.taps, 1);
  EXPECT_TRUE(game.touch);
}

}  // namespace
}  // namespace engine
