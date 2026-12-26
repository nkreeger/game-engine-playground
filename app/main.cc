#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string_view>

#include "engine/app.h"
#include "game/map.h"
#include "game/meadow.h"
#include "game/pong.h"

// Usage: app [pong] [--track N] [--frames N]
//   pong        plays Pong instead of the newest game
//   --track N   starts on a later track: 2 or 3
//   --frames N  exits after N frames, for quick automated checks
int main(int argc, char** argv) {
  bool play_pong = false;
  int max_frames = 0;
  int track = 1;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "pong") {
      play_pong = true;
    } else if (arg == "--frames" && i + 1 < argc) {
      max_frames = std::atoi(argv[++i]);
    } else if (arg == "--track" && i + 1 < argc) {
      track = std::clamp(std::atoi(argv[++i]), 1, static_cast<int>(game::kTracks.size()));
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
  game::Meadow meadow(static_cast<std::size_t>(track - 1));
  return engine::run({.title = "Spec-Mac (Tab: 2D/3D, hold Space: speed up time)",
                      .width = static_cast<int>(game::Meadow::kViewWidth),
                      .height = static_cast<int>(game::Meadow::kViewHeight),
                      .max_width = static_cast<int>(game::Meadow::kMaxViewWidth),
                      .max_height = static_cast<int>(game::Meadow::kMaxViewHeight),
                      .max_frames = max_frames},
                     meadow);
}
