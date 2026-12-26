#pragma once

namespace engine {

struct Vec2 {
  float x = 0;
  float y = 0;
};

struct Rect {
  float x = 0;  // Left edge.
  float y = 0;  // Top edge; y grows downward.
  float w = 0;
  float h = 0;
};

// Two boxes overlap when they overlap on both axes. Put the other way: if there
// is a gap on either axis, they cannot be touching. This is known as an AABB
// (axis-aligned bounding box) test. Boxes that only share an edge don't count.
constexpr bool overlaps(const Rect& a, const Rect& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w &&  //
         a.y < b.y + b.h && b.y < a.y + a.h;
}

constexpr bool contains(const Rect& box, Vec2 point) {
  return point.x >= box.x && point.x < box.x + box.w &&  //
         point.y >= box.y && point.y < box.y + box.h;
}

// The largest rectangle with `content`'s proportions that fits in `space`,
// centered. The leftover becomes black bars, known as letterboxing.
constexpr Rect fit_inside(Vec2 content, Vec2 space) {
  const float scale_x = space.x / content.x;
  const float scale_y = space.y / content.y;
  const float scale = scale_x < scale_y ? scale_x : scale_y;
  const float w = content.x * scale;
  const float h = content.y * scale;
  return {.x = (space.x - w) / 2, .y = (space.y - h) / 2, .w = w, .h = h};
}

// How much of a world to show in a window. All of `base` always fits. A window
// with other proportions shows more, up to `most`, rather than black bars.
constexpr Vec2 expand_view(Vec2 base, Vec2 most, Vec2 window) {
  const float scale_x = window.x / base.x;
  const float scale_y = window.y / base.y;
  const float scale = scale_x < scale_y ? scale_x : scale_y;
  const Vec2 view{window.x / scale, window.y / scale};
  return {view.x < most.x ? view.x : most.x, view.y < most.y ? view.y : most.y};
}

}  // namespace engine
