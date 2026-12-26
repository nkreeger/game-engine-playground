#include <cstdlib>
#include <string_view>

#include "engine/app.h"
#include "game/meadow.h"
#include "game/pong.h"

// Usage: app [pong] [--frames N]
//   pong        plays Pong instead of the newest game
//   --frames N  exits after N frames, for quick automated checks
int main(int argc, char** argv) {
  bool play_pong = false;
  int max_frames = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "pong") {
      play_pong = true;
    } else if (arg == "--frames" && i + 1 < argc) {
      max_frames = std::atoi(argv[++i]);
    }
  }

  if (play_pong) {
    game::Pong pong;
    return engine::run({.title = "Step 3: Pong",
                        .width = static_cast<int>(game::Pong::kWidth),
                        .height = static_cast<int>(game::Pong::kHeight),
                        .max_frames = max_frames},
                       pong);
  }
  game::Meadow meadow;
  return engine::run({.title = "Pointer (Tab: 2D/3D, hold Space: speed up time)",
                      .width = static_cast<int>(game::Meadow::kViewWidth),
                      .height = static_cast<int>(game::Meadow::kViewHeight),
                      .max_width = static_cast<int>(game::Meadow::kMaxViewWidth),
                      .max_height = static_cast<int>(game::Meadow::kMaxViewHeight),
                      .max_frames = max_frames},
                     meadow);
}
