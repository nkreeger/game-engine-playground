#pragma once

#include <algorithm>

#include "engine/geometry.h"

namespace engine {

// A window onto a world that is bigger than the screen.
//
// World space is where things ARE; screen space is where they are DRAWN. Games
// simulate purely in world space, and only drawing converts between the two. So
// scrolling moves one camera, instead of moving everything else.
struct Camera {
  Vec2 view;      // How much of the world is visible.
  Vec2 position;  // World position of the screen's top-left corner.

  // Centers on `target`, but doesn't show anything beyond the world's edges. A
  // world smaller than the view goes in the middle.
  void center_on(Vec2 target, Vec2 world) {
    const auto place = [](float at, float visible, float size) {
      return visible > size ? (size - visible) / 2
                            : std::clamp(at - visible / 2, 0.0f, size - visible);
    };
    position.x = place(target.x, view.x, world.x);
    position.y = place(target.y, view.y, world.y);
  }

  Rect to_screen(const Rect& world_rect) const {
    return {.x = world_rect.x - position.x,
            .y = world_rect.y - position.y,
            .w = world_rect.w,
            .h = world_rect.h};
  }

  // Lets us skip drawing what is off screen, known as culling.
  bool sees(const Rect& world_rect) const {
    return overlaps(
        world_rect,
        {.x = position.x, .y = position.y, .w = view.x, .h = view.y});
  }
};

}  // namespace engine
