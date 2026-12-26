// Spec-Mac, the dog game, on Android. The same as app/main.cc, but there is no command line.

#include <SDL3/SDL_main.h>  // Renames main(), so that SDL's Java code finds it.

#include "engine/app.h"
#include "game/meadow.h"

int main(int /*argc*/, char** /*argv*/) {
  using game::Meadow;
  Meadow meadow;
  return engine::run(
      {.title = "Spec-Mac",
       .width = static_cast<int>(Meadow::kViewWidth),
       .height = static_cast<int>(Meadow::kViewHeight),
       .max_width = static_cast<int>(Meadow::kMaxViewWidth),
       .max_height = static_cast<int>(Meadow::kMaxViewHeight),
       // Without these, a Galaxy S26 Ultra overheated within five minutes. All of
       // its 3120 x 1440 pixels would be sharper still, but take a lot more work.
       .max_frames_per_second = 60,
       .max_3d_pixels = 2800 * 1292},
      meadow);
}
